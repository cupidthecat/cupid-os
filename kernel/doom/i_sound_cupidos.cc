/* i_sound_cupidos.cc: SFX path for DOOM through the Cupid OS mixer.
 * The music path remains separate.
 *
 * Compiled through the checked Doom source-tree CupidC profile. Kernel
 * symbols are included explicitly.
 */

#include "doomgeneric_cupidos.h"
#include "memory.h"
#include "mixer.h"
#include "ports.h"
#include "process.h"
#include "serial.h"
#include "smp.h"
#include "src/i_sound.h"
#include "src/w_wad.h"
#include "string.h"
#include "timer.h"
#include "types.h"

/* Per-lump cache: u8/11025Hz mono -> s16/22050Hz mono, allocated lazily.
 * Indexed by WAD lump number.  WADs rarely exceed 4096 lumps so 4096
 * slots keeps memory use reasonable (4096 * 12 bytes = 48 KB for the
 * table itself; PCM buffers are heap-allocated on demand).
 */
#define MAX_CACHED_SFX 4096

typedef struct {
    int16_t *pcm;
    uint32_t frames;
    uint8_t cached;
} sfx_cache_entry_t;

static sfx_cache_entry_t s_cache[MAX_CACHED_SFX];

/* Resample a DOOM SFX lump into the cache */

static int cache_sfx(sfxinfo_t *sfx) {
    int lumpnum = sfx->lumpnum;
    if (lumpnum < 0 || lumpnum >= MAX_CACHED_SFX) {
        return -1;
    }

    sfx_cache_entry_t *e = &s_cache[lumpnum];
    if (e->cached) {
        return 0;
    }

    int len = W_LumpLength((unsigned int)lumpnum);
    uint8_t *raw = (uint8_t *)W_CacheLumpNum(lumpnum, 1); /* PU_STATIC = 1 */
    if (!raw || len < 8 || raw[0] != 3u || raw[1] != 0u) {
        return -1;
    }

    /* DOOM DMX SFX header layout:
     *   bytes 0-1: format word (3 for PCM)
     *   bytes 2-3: sample rate (little-endian u16)
     *   bytes 4-7: sample count (little-endian u32)
     *   bytes 8..: raw u8 PCM samples (0=min, 255=max, 128=silence)
     */
    uint32_t rate = (uint32_t)raw[2] | ((uint32_t)raw[3] << 8);
    if (rate == 0) {
        rate = 11025u;
    }

    uint32_t samples = (uint32_t)raw[4] | ((uint32_t)raw[5] << 8) | ((uint32_t)raw[6] << 16) |
                       ((uint32_t)raw[7] << 24);

    /* DMX SFX lumps include 16 bytes of padding both before and after
     * the audible samples (typically replicating the first / last
     * sample to mask DAC clicks on real DOOM hardware). Skip them so
     * SFX start cleanly without a flat 16-byte step that resamples to
     * a faint pop. Chocolate-doom does the same.*/
    uint32_t pcm_off = 8u;
    if (samples > (uint32_t)len - 8u) {
        samples = (uint32_t)len - 8u;
    }
    if (samples >= 32u) {
        pcm_off = 8u + 16u; /* skip leading pad */
        samples -= 32u;     /* drop both pads from the sample count */
    }
    if (samples == 0) {
        return -1;
    }

    /* Linear resample to mixer rate (22050 Hz) */
    uint64_t frames = ((uint64_t)samples * 22050u) / rate;
    if (frames > 0xffffffffu / sizeof(int16_t)) {
        return -1;
    }
    uint32_t out_frames = frames ? (uint32_t)frames : 1u;

    int16_t *out = (int16_t *)kmalloc(out_frames * sizeof(int16_t));
    if (!out) {
        return -1;
    }

    /* Carry the fractional remainder to reproduce floor(i * rate * 65536
     * / 22050) without dividing for every decoded sample. */
    uint32_t scaled_rate = rate << 16;
    uint32_t step = scaled_rate / 22050u;
    uint32_t step_remainder = scaled_rate % 22050u;
    uint32_t remainder = 0;
    uint64_t src_q16 = 0;
    for (uint32_t i = 0; i < out_frames; i++) {
        uint32_t si = (uint32_t)(src_q16 >> 16);
        uint32_t fr = (uint32_t)(src_q16 & 0xFFFFu);

        /* Keep the final sample in range and interpolate before scaling. */
        uint32_t next = si + 1u < samples ? si + 1u : si;
        int32_t s0 = (int32_t)raw[pcm_off + si] - 128;
        int32_t s1 = (int32_t)raw[pcm_off + next] - 128;
        out[i] = (int16_t)(s0 * 256 + (((s1 - s0) * (int32_t)fr) >> 8));

        src_q16 += step;
        remainder += step_remainder;
        if (remainder >= 22050u) {
            remainder -= 22050u;
            src_q16++;
        }
    }

    e->pcm = out;
    e->frames = out_frames;
    e->cached = 1;
    return 0;
}

/* sound_module_t implementations */

static boolean cup_init(boolean use_sfx_prefix) {
    (void)use_sfx_prefix;
    uint32_t i;
    for (i = 0; i < MAX_CACHED_SFX; i++) {
        s_cache[i].pcm = (int16_t *)0;
        s_cache[i].frames = 0;
        s_cache[i].cached = 0;
    }
    serial_write_string("[i_sound] init\n");
    return true;
}

static void cup_shutdown(void) {
    /* Leave cache in place; memory released at process end. */
}

static int cup_get_sfx_lumpnum(sfxinfo_t *sfx) {
    /* DOOM convention: prefix "DS" + uppercase sfx name */
    char n[16];
    int i;
    n[0] = 'D';
    n[1] = 'S';
    for (i = 0; i < 13 && sfx->name[i] != '\0'; i++) {
        char c = sfx->name[i];
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - ('a' - 'A'));
        }
        n[i + 2] = c;
    }
    n[i + 2] = '\0';
    return W_GetNumForName(n);
}

static void cup_update(void) {
}

static void cup_update_sound_params(int channel, int vol, int sep) {
    int slot = channel & 7;
    /* sep: 1..254 (127 = centre); left weight ∝ (254 - sep) */
    if (sep < 1) {
        sep = 1;
    }
    if (sep > 254) {
        sep = 254;
    }
    uint32_t l = ((uint32_t)vol * (uint32_t)(254 - sep)) / 254u;
    uint32_t r = ((uint32_t)vol * (uint32_t)sep) / 254u;
    /* Clamp to 0-255 */
    if (l > 255u) {
        l = 255u;
    }
    if (r > 255u) {
        r = 255u;
    }
    mixer_set_volume(slot, (uint8_t)l, (uint8_t)r);
}

/* StartSound: 4 parameters per the actual i_sound.h (no pitch arg) */
static int cup_start_sound(sfxinfo_t *sfx, int channel, int vol, int sep) {
    if (cache_sfx(sfx) != 0) {
        return -1;
    }

    sfx_cache_entry_t *e = &s_cache[sfx->lumpnum];
    int slot = channel & 7;

    if (sep < 1) {
        sep = 1;
    }
    if (sep > 254) {
        sep = 254;
    }
    uint32_t l = ((uint32_t)vol * (uint32_t)(254 - sep)) / 254u;
    uint32_t r = ((uint32_t)vol * (uint32_t)sep) / 254u;
    if (l > 255u) {
        l = 255u;
    }
    if (r > 255u) {
        r = 255u;
    }

    mixer_play(slot, e->pcm, e->frames,
               /* channels= */ 1, /* loop= */ 0, (uint8_t)l, (uint8_t)r);
    return slot;
}

static void cup_stop_sound(int channel) {
    mixer_stop(channel & 7);
}

static boolean cup_sound_is_playing(int channel) {
    return mixer_active(channel & 7) ? true : false;
}

static void cup_precache_sounds(sfxinfo_t *sounds, int num_sounds) {
    int i;
    for (i = 0; i < num_sounds; i++) {
        cache_sfx(&sounds[i]);
    }
}

/* Module descriptor */

/* sound_devices must be non-const snddevice_t* per the struct def */
static snddevice_t cup_devices[] = {SNDDEVICE_SB};

sound_module_t cupidos_sound_module = {
    .sound_devices = cup_devices,
    .num_sound_devices = 1,
    .Init = cup_init,
    .Shutdown = cup_shutdown,
    .GetSfxLumpNum = cup_get_sfx_lumpnum,
    .Update = cup_update,
    .UpdateSoundParams = cup_update_sound_params,
    .StartSound = cup_start_sound,
    .StopSound = cup_stop_sound,
    .SoundIsPlaying = cup_sound_is_playing,
    .CacheSounds = cup_precache_sounds,
};

/* Top-level I_ wrappers: these are what the DOOM source calls */

void I_InitSound(boolean use_sfx_prefix) {
    cup_init(use_sfx_prefix);
}

void I_ShutdownSound(void) {
    cup_shutdown();
}

int I_GetSfxLumpNum(sfxinfo_t *sfxinfo) {
    return cup_get_sfx_lumpnum(sfxinfo);
}

void I_UpdateSound(void) {
    cup_update();
}

void I_UpdateSoundParams(int channel, int vol, int sep) {
    cup_update_sound_params(channel, vol, sep);
}

/* Match the 4-parameter signature in i_sound.h */
int I_StartSound(sfxinfo_t *sfxinfo, int channel, int vol, int sep) {
    return cup_start_sound(sfxinfo, channel, vol, sep);
}

void I_StopSound(int channel) {
    cup_stop_sound(channel);
}

boolean I_SoundIsPlaying(int channel) {
    return cup_sound_is_playing(channel);
}

void I_PrecacheSounds(sfxinfo_t *sounds, int num_sounds) {
    cup_precache_sounds(sounds, num_sounds);
}

/* Music path: MUS -> MIDI -> OPL3 -> mixer slot 8
 *
 * Merge the SMF tracks by time and send channel events to midiopl.
 * QEMU can synthesize the music through AdLib. The PCM mixer still
 * handles sound effects and the software OPL fallback.
 */
#include "midiopl.h"
/* Forward-declare mus2midi_convert directly to avoid the boolean typedef
 * conflict between mus2midi.h (boolean=int) and doomtype.h (boolean=uint).*/
int mus2midi_convert(const uint8_t *mus, uint32_t mus_len, uint8_t **out_midi, uint32_t *out_len);

static int s_music_inited = 0;
static uint8_t *s_midi_buf = 0;
static uint32_t s_midi_len = 0;
static int s_music_loop = 0;

/* Standard MIDI File (SMF) player
 *
 * The original code streamed raw bytes from s_midi_buf through
 * midiopl_feed at audio-buffer cadence. That works only for a paced
 * raw MIDI stream. Both the mus2midi output and the lumps
 * Freedoom ships are full SMF files: MThd + (one per track) MTrk
 * chunks, delta-time VLQs, and meta events. midiopl_feed silently
 * discards orphan data bytes, so SMF input either plays nothing or
 * plays garbled events with no tempo control.
 *
 * Freedoom in particular uses SMF format 1: a "conductor" track
 * (track 0) carrying tempo/meta events and N parallel music tracks
 * that all play simultaneously. D_E1M1 has 18 such tracks. A single-
 * track parser only sees the conductor, which is the symptom we hit:
 * lots of meta events, zero notes.
 *
 * This player handles SMF format 0 and 1 by maintaining a per-track
 * cursor with its own wait in MIDI ticks. Tempo is global. Before each
 * audio slice we fire events through the end of its time window.*/
#define SMF_MAX_TRACKS 32

typedef struct {
    uint32_t pos;     /* offset into s_midi_buf of next byte */
    uint32_t end;     /* exclusive end of this MTrk */
    uint32_t wait_ticks;
    uint8_t running_status;
    uint8_t ended;
} smf_track_t;

typedef struct {
    smf_track_t tracks[SMF_MAX_TRACKS];
    uint16_t n_tracks;
    uint16_t division; /* ticks per quarter note */
    uint32_t tempo_us; /* microseconds per quarter note */
    uint64_t elapsed_since_event; /* microseconds times division */
    uint8_t all_ended;
} smf_player_t;

static smf_player_t s_smf;

/* Read a 32-bit big-endian value at off, return it; advance off by 4. */
static uint32_t smf_be32(const uint8_t *buf, uint32_t off) {
    return ((uint32_t)buf[off] << 24) | ((uint32_t)buf[off + 1] << 16) |
           ((uint32_t)buf[off + 2] << 8) | (uint32_t)buf[off + 3];
}

static uint16_t smf_be16(const uint8_t *buf, uint32_t off) {
    return (uint16_t)(((uint16_t)buf[off] << 8) | buf[off + 1]);
}

/* Decode a SMF variable-length quantity. Returns the value; *off is
 * advanced past the consumed bytes. Stops after 4 bytes max.*/
static uint32_t smf_vlq(const uint8_t *buf, uint32_t *off, uint32_t end) {
    uint32_t v = 0;
    int i;
    for (i = 0; i < 4; i++) {
        if (*off >= end)
            return v;
        uint8_t b = buf[(*off)++];
        v = (v << 7) | (uint32_t)(b & 0x7Fu);
        if ((b & 0x80u) == 0)
            break;
    }
    return v;
}

/* Parse MThd + every MTrk inside s_midi_buf. Returns 0 on success and
 * fills s_smf with division + per-track cursors.*/
static int smf_init(void) {
    s_smf.all_ended = 1;
    s_smf.n_tracks = 0;
    if (s_midi_len < 14)
        return -1;
    if (s_midi_buf[0] != 'M' || s_midi_buf[1] != 'T' || s_midi_buf[2] != 'h' ||
        s_midi_buf[3] != 'd')
        return -1;

    uint32_t mthd_len = smf_be32(s_midi_buf, 4);
    if (mthd_len < 6 || 8 + mthd_len > s_midi_len)
        return -1;
    s_smf.division = smf_be16(s_midi_buf, 12);
    if (s_smf.division == 0 || (s_smf.division & 0x8000u)) {
        /* SMPTE divisions: not used by DOOM music; fall back to 96. */
        s_smf.division = 96;
    }
    s_smf.tempo_us = 500000u; /* default 120 BPM */
    s_smf.elapsed_since_event = 0u;

    /* Walk every MTrk chunk, install a cursor per track. */
    uint32_t off = 8 + mthd_len;
    while (off + 8 <= s_midi_len && s_smf.n_tracks < SMF_MAX_TRACKS) {
        uint32_t chunk_len = smf_be32(s_midi_buf, off + 4);
        uint32_t after = off + 8 + chunk_len;
        if (after > s_midi_len)
            break;
        if (s_midi_buf[off] == 'M' && s_midi_buf[off + 1] == 'T' && s_midi_buf[off + 2] == 'r' &&
            s_midi_buf[off + 3] == 'k') {
            smf_track_t *t = &s_smf.tracks[s_smf.n_tracks++];
            t->pos = off + 8;
            t->end = after;
            t->running_status = 0;
            t->ended = 0;
            t->wait_ticks = smf_vlq(s_midi_buf, &t->pos, t->end);
        }
        off = after;
    }
    s_smf.all_ended = (s_smf.n_tracks == 0);
    return s_smf.all_ended ? -1 : 0;
}

static void smf_reset(void) {
    midiopl_reset();
    smf_init();
}

/* Fire one event from the given track. Returns 0 on success, 1 on
 * end-of-track. Does not read the next delta-time (caller handles it).*/
static int smf_track_fire(smf_track_t *t) {
    if (t->pos >= t->end) {
        t->ended = 1;
        return 1;
    }
    uint8_t b = s_midi_buf[t->pos];

    /* Meta event: 0xFF NN LL data... */
    if (b == 0xFFu) {
        if (t->pos + 2 > t->end) {
            t->ended = 1;
            return 1;
        }
        uint8_t meta_type = s_midi_buf[t->pos + 1];
        uint32_t p = t->pos + 2;
        uint32_t mlen = smf_vlq(s_midi_buf, &p, t->end);
        if (p + mlen > t->end) {
            t->ended = 1;
            return 1;
        }
        if (meta_type == 0x2Fu) {
            t->ended = 1;
            return 1;
        }
        if (meta_type == 0x51u && mlen == 3) {
            uint32_t tempo = ((uint32_t)s_midi_buf[p] << 16) | ((uint32_t)s_midi_buf[p + 1] << 8) |
                             (uint32_t)s_midi_buf[p + 2];
            if (tempo > 0) {
                s_smf.tempo_us = tempo;
            }
        }
        t->pos = p + mlen;
        return 0;
    }

    /* SysEx (0xF0 / 0xF7): SMF stores wrapped length, skip. */
    if (b == 0xF0u || b == 0xF7u) {
        uint32_t p = t->pos + 1;
        uint32_t slen = smf_vlq(s_midi_buf, &p, t->end);
        if (p + slen > t->end) {
            t->ended = 1;
            return 1;
        }
        t->pos = p + slen;
        return 0;
    }

    /* Channel voice / mode message; running status applies. */
    uint8_t status;
    uint32_t p;
    if (b & 0x80u) {
        status = b;
        p = t->pos + 1;
        t->running_status = status;
    } else {
        status = t->running_status;
        p = t->pos;
    }

    if (status == 0) {
        t->pos = p + 1;
        return 0;
    }

    uint8_t kind = (uint8_t)(status & 0xF0u);
    uint8_t needs_two = (kind != 0xC0u && kind != 0xD0u);
    uint32_t need = needs_two ? 2 : 1;
    if (p + need > t->end) {
        t->ended = 1;
        return 1;
    }

    uint8_t msg[3];
    msg[0] = status;
    msg[1] = s_midi_buf[p];
    if (needs_two)
        msg[2] = s_midi_buf[p + 1];
    midiopl_feed(msg, 1u + need);
    (void)kind;
    t->pos = p + need;
    return 0;
}

/* Advance through complete event intervals. Scale the time budget by the
 * MIDI division so a tick costs exactly tempo_us without rounding. */
static void smf_advance(uint32_t pull_us) {
    uint64_t budget = (uint64_t)pull_us * s_smf.division + s_smf.elapsed_since_event;
    s_smf.elapsed_since_event = 0u;
    for (;;) {
        uint32_t min_ticks = 0xFFFFFFFFu;
        int min_idx = -1;
        for (int i = 0; i < s_smf.n_tracks; i++) {
            smf_track_t *t = &s_smf.tracks[i];
            if (t->ended)
                continue;
            if (t->wait_ticks < min_ticks) {
                min_ticks = t->wait_ticks;
                min_idx = i;
            }
        }
        if (min_idx < 0) {
            s_smf.all_ended = 1;
            return;
        }
        uint64_t interval = (uint64_t)min_ticks * s_smf.tempo_us;
        if (interval > budget) {
            s_smf.elapsed_since_event = budget;
            return;
        }
        for (int i = 0; i < s_smf.n_tracks; i++) {
            if (!s_smf.tracks[i].ended)
                s_smf.tracks[i].wait_ticks -= min_ticks;
        }
        budget -= interval;
        smf_track_t *t = &s_smf.tracks[min_idx];
        if (smf_track_fire(t) == 0) {
            t->wait_ticks = smf_vlq(s_midi_buf, &t->pos, t->end);
        }
    }
}

/* Music producer/consumer ring buffer
 *
 * The OPL3 emulator (cycle-accurate Nuked) burns real CPU per output
 * sample. Running it in the AC97 IRQ used to mean each interrupt
 * blocked while we synthesised 23 ms of stereo. Any spike on the main
 * thread (a fat DG_DrawFrame, a USB poll, a heap kmalloc walk) that
 * delayed the IRQ ate into that 23 ms budget and we underran. Heard
 * as music chopping under load. SFX was unaffected because SFX is just
 * a memcpy.
 *
 * Producer: a kernel thread renders one MIDI slice at a time on SMP.
 * Without a worker, the game thread makes the same bounded calls.
 * Only song startup fills one complete DMA block before enabling playback.
 *
 * Consumer: music_pull (the AC97 stream callback) runs in IRQ context
 * and just memcpy's the next chunk out of the ring. No OPL render in
 * IRQ. If the ring is empty (cold start, or producer fell behind) we
 * emit silence for that chunk: a much better failure mode than
 * stalling the AC97 DMA and chopping ALL audio.
 *
 * Ring sizing: 8 buffers x 512 frames = 4096 frames = ~186 ms of
 * headroom. That comfortably absorbs a frame's worth of CPU spike on
 * QEMU + emulated host. Memory cost: 4096 x 4 = 16 KB.
 *
 * The producer also uses a 64-frame sub-chunk inside each buffer so
 * MIDI events fire at the right sample position instead of all
 * collapsing to t=0 of a 23 ms buffer; that's what makes short notes
 * (drum hits, hi-hat, staccato) crisp.*/
#define MUS_BUF_FRAMES 512u
#define MUS_RING_BUFS 8u
#define MUS_RING_FRAMES (MUS_RING_BUFS * MUS_BUF_FRAMES)
#define MUSIC_SUBCHUNK 64u

static int16_t s_mus_ring[MUS_RING_FRAMES * 2u];
static volatile uint32_t s_mus_w; /* monotonic frame write counter */
static volatile uint32_t s_mus_r; /* monotonic frame read  counter */
static bool s_music_loop_pending;
static uint32_t s_music_worker;
static volatile uint32_t s_music_streaming;
static volatile uint32_t s_music_rendering;
static volatile uint32_t s_music_reading;
static bool s_music_opl2;
static uint8_t s_music_volume = 127u;
static uint32_t s_opl2_last_ms;

#define OPL2_LEGACY_PORT 0x388u
#define OPL2_PRIMARY_PORT 0x220u
#define OPL2_SECONDARY_PORT 0x240u
static uint16_t s_opl2_primary_port;

static void opl2_write_port(uint16_t port, uint8_t reg, uint8_t value) {
    outb(port, reg);
    timer_delay_us(4u);
    outb((uint16_t)(port + 1u), value);
    timer_delay_us(24u);
}

static void opl2_write(uint16_t reg, uint8_t value) {
    uint16_t port = reg < 0x100u ? s_opl2_primary_port : OPL2_SECONDARY_PORT;
    opl2_write_port(port, (uint8_t)reg, value);
}

static bool opl2_present(uint16_t port) {
    if (inb(port) == 0xffu)
        return false;
    opl2_write_port(port, 4u, 0x60u);
    opl2_write_port(port, 4u, 0x80u);
    uint8_t initial = inb(port) & 0xe0u;
    opl2_write_port(port, 2u, 0xffu);
    opl2_write_port(port, 4u, 0x21u);
    timer_delay_us(100u);
    uint8_t expired = inb(port) & 0xe0u;
    opl2_write_port(port, 4u, 0x60u);
    opl2_write_port(port, 4u, 0x80u);
    return initial == 0u && expired == 0xc0u;
}

static bool select_opl2(void) {
    /* Each QEMU AdLib chip also responds at 0x388. Use its configured
     * base address to distinguish two chips from one aliased chip. */
    if (opl2_present(OPL2_PRIMARY_PORT)) {
        s_opl2_primary_port = OPL2_PRIMARY_PORT;
    } else if (opl2_present(OPL2_LEGACY_PORT)) {
        s_opl2_primary_port = OPL2_LEGACY_PORT;
    } else {
        midiopl_set_opl2(0, false);
        return false;
    }
    bool second_chip = s_opl2_primary_port == OPL2_PRIMARY_PORT && opl2_present(OPL2_SECONDARY_PORT);
    midiopl_set_opl2(opl2_write, second_chip);
    serial_write_string(second_chip ? "[i_music] using AdLib OPL2 (two chips)\n"
                                    : "[i_music] using AdLib OPL2 (one chip)\n");
    return true;
}

static void advance_opl2_music(void) {
    uint32_t now = cup_doom_ticks_ms();
    uint32_t elapsed = now - s_opl2_last_ms;
    s_opl2_last_ms = now;
    if (!s_midi_buf || s_smf.all_ended)
        return;
    smf_advance(elapsed * 1000u);
    if (s_smf.all_ended && s_music_loop)
        smf_reset();
}

/* Keep MIDI events at their existing slice boundaries and loop songs after
 * the same 512-frame block as before. */
static void render_music_slice(int16_t *dst, bool end_of_block) {
    if (s_midi_buf && !s_smf.all_ended) {
        smf_advance((MUSIC_SUBCHUNK * 1000000u) / 22050u);
        s_music_loop_pending = s_smf.all_ended && s_music_loop;
    }
    midiopl_render(dst, MUSIC_SUBCHUNK);
    if (end_of_block && s_music_loop_pending) {
        s_music_loop_pending = false;
        smf_reset();
    }
}

static bool fill_music_slices(uint32_t limit) {
    if (!s_music_inited)
        return false;
    uint32_t r = __atomic_load_n(&s_mus_r, __ATOMIC_ACQUIRE);
    uint32_t w = __atomic_load_n(&s_mus_w, __ATOMIC_RELAXED);
    uint32_t used = w - r;
    if (used >= MUS_RING_FRAMES)
        return false;
    uint32_t slices = (MUS_RING_FRAMES - used) / MUSIC_SUBCHUNK;
    if (slices > limit)
        slices = limit;
    bool produced = slices != 0u;
    while (slices != 0u) {
        uint32_t base = (w % MUS_RING_FRAMES) * 2u;
        w += MUSIC_SUBCHUNK;
        render_music_slice(&s_mus_ring[base], w % MUS_BUF_FRAMES == 0u);
        __atomic_store_n(&s_mus_w, w, __ATOMIC_RELEASE);
        slices--;
    }
    return produced;
}

static void lock_music_producer(void) {
    while (__atomic_exchange_n(&s_music_rendering, 1u, __ATOMIC_ACQUIRE) != 0u)
        process_yield();
}

static void unlock_music_producer(void) {
    __atomic_store_n(&s_music_rendering, 0u, __ATOMIC_RELEASE);
}

static void stop_music_producer(void) {
    __atomic_store_n(&s_music_streaming, 0u, __ATOMIC_RELEASE);
    lock_music_producer();
    unlock_music_producer();
}

static bool pump_music_slice(void) {
    if (!__atomic_load_n(&s_music_streaming, __ATOMIC_ACQUIRE))
        return false;
    lock_music_producer();
    bool produced = false;
    if (__atomic_load_n(&s_music_streaming, __ATOMIC_ACQUIRE)) {
        if (s_music_opl2)
            advance_opl2_music();
        else
            produced = fill_music_slices(1u);
    }
    unlock_music_producer();
    return produced;
}

static void music_worker_main(void) {
    for (;;) {
        if (!pump_music_slice()) {
            __asm__ volatile("sti");
            timer_sleep_ms(10u);
        }
    }
}

void cup_music_pump(void) {
    if (s_music_worker == 0u)
        pump_music_slice();
}

/* Consumer: runs in AC97 IRQ context. Pure memcpy from ring; no
 * synthesis, no allocation, bounded fast path. If the producer fell
 * behind, output silence for this chunk; the consumer never blocks
 * the DMA engine waiting for samples.*/
static void music_pull(int16_t *out, uint32_t frames, void *ctx) {
    (void)ctx;
    if (__atomic_exchange_n(&s_music_reading, 1u, __ATOMIC_ACQUIRE) != 0u) {
        memset(out, 0, frames * 2u * sizeof(*out));
        return;
    }
    uint32_t r = __atomic_load_n(&s_mus_r, __ATOMIC_RELAXED);
    uint32_t w = __atomic_load_n(&s_mus_w, __ATOMIC_ACQUIRE);
    uint32_t avail = w - r;
    if (avail < frames) {
        /* Underrun: emit silence and wait for producer to catch up. */
        for (uint32_t i = 0; i < frames * 2u; i++)
            out[i] = 0;
        __atomic_store_n(&s_music_reading, 0u, __ATOMIC_RELEASE);
        return;
    }
    /* Two-segment copy in case the read window straddles ring wrap. */
    uint32_t r_idx = r % MUS_RING_FRAMES;
    uint32_t first = MUS_RING_FRAMES - r_idx;
    if (first > frames)
        first = frames;
    for (uint32_t f = 0; f < first; f++) {
        out[f * 2u + 0u] = s_mus_ring[(r_idx + f) * 2u + 0u];
        out[f * 2u + 1u] = s_mus_ring[(r_idx + f) * 2u + 1u];
    }
    for (uint32_t f = first; f < frames; f++) {
        uint32_t k = f - first;
        out[f * 2u + 0u] = s_mus_ring[k * 2u + 0u];
        out[f * 2u + 1u] = s_mus_ring[k * 2u + 1u];
    }
    __atomic_store_n(&s_mus_r, r + frames, __ATOMIC_RELEASE);
    __atomic_store_n(&s_music_reading, 0u, __ATOMIC_RELEASE);
}

static void mus_ring_reset(void) {
    /* The stream is stopped, but the last IRQ may still be in this callback. */
    while (__atomic_exchange_n(&s_music_reading, 1u, __ATOMIC_ACQUIRE) != 0u)
        process_yield();
    __atomic_store_n(&s_mus_w, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&s_mus_r, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&s_music_reading, 0u, __ATOMIC_RELEASE);
}

/* Lazy GENMIDI loader: called on first I_InitMusic */
static int load_genmidi_from_wad(void) {
    int gn = W_GetNumForName("GENMIDI");
    if (gn < 0) {
        serial_write_string("[i_sound] no GENMIDI in WAD\n");
        return -1;
    }
    int len = W_LumpLength((unsigned int)gn);
    uint8_t *gm = (uint8_t *)W_CacheLumpNum(gn, 1); /* PU_STATIC = 1 */
    if (!gm || len <= 0) {
        return -1;
    }
    s_music_opl2 = select_opl2();
    midiopl_init(gm, (uint32_t)len);
    return 0;
}

/* music_module_t implementations */
static boolean cup_music_init(void) {
    if (load_genmidi_from_wad() == 0) {
        s_music_inited = 1;
        if (s_music_worker == 0u && smp_cpu_count() > 1)
            s_music_worker = process_create(music_worker_main, "doom-music", DEFAULT_STACK_SIZE);
        serial_write_string("[i_music] init: GENMIDI loaded\n");
        return true;
    }
    serial_write_string("[i_music] init: NO GENMIDI; music disabled\n");
    return false;
}

static void cup_music_shutdown(void) {
    stop_music_producer();
    mixer_stop(8);
    if (s_music_opl2) {
        midiopl_set_volume(0u);
        midiopl_reset();
    }
}

static void cup_music_set_volume(int volume) {
    /* DOOM passes 0..127 per music_module_t comment; clamp defensively */
    if (volume < 0) {
        volume = 0;
    }
    if (volume > 127) {
        volume = 127;
    }
    lock_music_producer();
    s_music_volume = (uint8_t)volume;
    if (!s_music_opl2 || __atomic_load_n(&s_music_streaming, __ATOMIC_ACQUIRE))
        midiopl_set_volume(s_music_volume);
    unlock_music_producer();
}

static void cup_music_pause(void) {
    stop_music_producer();
    mixer_stop(8);
    if (s_music_opl2)
        midiopl_set_volume(0u);
}

static void cup_music_resume(void) {
    if (s_music_opl2) {
        s_opl2_last_ms = cup_doom_ticks_ms();
        midiopl_set_volume(s_music_volume);
    } else {
        mixer_play_stream(8, music_pull, 0, 100, 100);
    }
    __atomic_store_n(&s_music_streaming, 1u, __ATOMIC_RELEASE);
}

static void *cup_music_register(void *data, int len) {
    if (!s_music_inited) {
        if (load_genmidi_from_wad() != 0) {
            return 0;
        }
        s_music_inited = 1;
    }
    if (s_midi_buf) {
        kfree(s_midi_buf);
        s_midi_buf = 0;
        s_midi_len = 0;
    }
    {
        const uint8_t *bytes = (const uint8_t *)data;
        /* Freedoom ships MIDI lumps directly (MThd...). Vanilla DOOM ships
         * MUS lumps (MUS\x1A...). Detect format by magic and only run
         * mus2midi on real MUS data; for MIDI, pass the lump straight
         * through to the OPL synth.*/
        int is_mus =
            (len >= 4 && bytes[0] == 'M' && bytes[1] == 'U' && bytes[2] == 'S' && bytes[3] == 0x1A);
        int is_midi =
            (len >= 4 && bytes[0] == 'M' && bytes[1] == 'T' && bytes[2] == 'h' && bytes[3] == 'd');

        if (is_midi) {
            s_midi_buf = (uint8_t *)kmalloc((uint32_t)len);
            if (!s_midi_buf) {
                return 0;
            }
            memcpy(s_midi_buf, bytes, (size_t)len);
            s_midi_len = (uint32_t)len;
            (void)smf_init();
            return s_midi_buf;
        }
        if (!is_mus) {
            serial_write_string("[i_music] unknown song format; skipping\n");
            return 0;
        }
    }
    int rc = mus2midi_convert((const uint8_t *)data, (uint32_t)len, &s_midi_buf, &s_midi_len);
    if (rc != 0) {
        serial_write_string("[i_music] mus2midi failed\n");
        return 0;
    }
    (void)smf_init();
    return s_midi_buf;
}

static void cup_music_unregister(void *handle) {
    (void)handle;
    cup_music_shutdown();
    if (s_midi_buf) {
        kfree(s_midi_buf);
        s_midi_buf = 0;
        s_midi_len = 0;
    }
}

static void cup_music_play(void *handle, boolean looping) {
    (void)handle;
    s_music_loop = looping ? 1 : 0;
    s_music_loop_pending = false;
    smf_reset();
    if (!s_music_opl2) {
        /* One complete block lets the mixer start while the game loop fills
         * the rest of the ring in bounded slices. */
        mus_ring_reset();
        fill_music_slices(MUS_BUF_FRAMES / MUSIC_SUBCHUNK);
    }
    cup_music_resume();
}

static void cup_music_stop(void) {
    cup_music_shutdown();
}

static boolean cup_music_is_playing(void) {
    if (s_music_opl2)
        return __atomic_load_n(&s_music_streaming, __ATOMIC_ACQUIRE) != 0u;
    return mixer_active(8) ? true : false;
}

static void cup_music_poll(void) {
}

music_module_t cupidos_music_module = {
    .sound_devices = cup_devices,
    .num_sound_devices = 1,
    .Init = cup_music_init,
    .Shutdown = cup_music_shutdown,
    .SetMusicVolume = cup_music_set_volume,
    .PauseMusic = cup_music_pause,
    .ResumeMusic = cup_music_resume,
    .RegisterSong = cup_music_register,
    .UnRegisterSong = cup_music_unregister,
    .PlaySong = cup_music_play,
    .StopSong = cup_music_stop,
    .MusicIsPlaying = cup_music_is_playing,
    .Poll = cup_music_poll,
};

/* Top-level I_*Music: DOOM calls these directly. */
void I_InitMusic(void) {
    cupidos_music_module.Init();
}

void I_ShutdownMusic(void) {
    cupidos_music_module.Shutdown();
}

void I_SetMusicVolume(int volume) {
    cup_music_set_volume(volume);
}

void I_PauseSong(void) {
    cup_music_pause();
}

void I_ResumeSong(void) {
    cup_music_resume();
}

void *I_RegisterSong(void *data, int len) {
    return cup_music_register(data, len);
}

void I_UnRegisterSong(void *handle) {
    cup_music_unregister(handle);
}

void I_PlaySong(void *handle, boolean looping) {
    cup_music_play(handle, looping);
}

void I_StopSong(void) {
    cup_music_stop();
}

boolean I_MusicIsPlaying(void) {
    return cup_music_is_playing();
}

void I_UpdateMusic(void) {
    cup_music_poll();
}
