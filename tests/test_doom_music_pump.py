import os
import re
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.checkout import source_file


ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

/* CONSTANTS */
static int s_music_inited = 1;
static volatile uint32_t s_music_streaming = 1u;
static volatile uint32_t s_music_rendering;
static uint32_t s_music_worker;
static bool s_music_opl2;
static volatile uint32_t s_mus_w;
static volatile uint32_t s_mus_r;
static int16_t s_mus_ring[MUS_RING_FRAMES * 2u];
static unsigned int calls;
static unsigned int hardware_calls;
static int draining;

static void process_yield(void) {
    abort();
}

static void advance_opl2_music(void) {
    hardware_calls++;
}

static void require(int condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "%s\n", message);
        exit(91);
    }
}

static int16_t sample_value(uint32_t frame) {
    return (int16_t)(frame & 0x7fffu);
}

static void check_frames(uint32_t first, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t frame = first + i;
        uint32_t index = (frame % MUS_RING_FRAMES) * 2u;
        int16_t value = sample_value(frame);
        require(s_mus_ring[index] == value, "left sample order changed");
        require(s_mus_ring[index + 1u] == (int16_t)-value,
                "right sample order changed");
    }
}

static void render_music_slice(int16_t *destination, bool end_of_block) {
    if (++calls > 128u) {
        fprintf(stderr, "pump did not return while the consumer drained: "
                "w=%u r=%u\n", s_mus_w, s_mus_r);
        exit(90);
    }
    uint32_t write = s_mus_w;
    require(destination == &s_mus_ring[(write % MUS_RING_FRAMES) * 2u],
            "producer selected the wrong ring slot");
    require(write - s_mus_r + MUSIC_SUBCHUNK <= MUS_RING_FRAMES,
            "producer overwrote unread audio");
    require(end_of_block == ((write + MUSIC_SUBCHUNK) % MUS_BUF_FRAMES == 0),
            "music loop boundary changed");

    /* Model the observed IRQ consumer running while synthesis is busy. */
    if (draining && write - s_mus_r >= MUS_BUF_FRAMES) {
        check_frames(s_mus_r, MUS_BUF_FRAMES);
        s_mus_r += MUS_BUF_FRAMES;
    }
    for (uint32_t i = 0; i < MUSIC_SUBCHUNK; ++i) {
        int16_t value = sample_value(write + i);
        destination[i * 2u] = value;
        destination[i * 2u + 1u] = (int16_t)-value;
    }
}

/* PRODUCER */

int main(int argc, char **argv) {
    require(argc == 2, "one case number is required");
    unsigned int mode = (unsigned int)strtoul(argv[1], NULL, 10);
    uint32_t expected_calls = 0;
    uint32_t prefill_slices = 0;
    switch (mode) {
        case 0: s_music_inited = 0; break;
        case 1: s_mus_w = MUS_RING_FRAMES; break;
        case 2: expected_calls = 1u; break;
        case 3:
            s_mus_w = MUS_BUF_FRAMES * 3u;
            expected_calls = 1u;
            break;
        case 4:
            s_mus_r = UINT32_MAX - (MUS_BUF_FRAMES * 2u - 1u);
            s_mus_w = s_mus_r + MUS_RING_FRAMES - MUS_BUF_FRAMES * 2u;
            expected_calls = 1u;
            break;
        case 5: draining = 1; expected_calls = 1u; break;
        case 6:
            draining = 1;
            s_mus_w = MUS_RING_FRAMES - MUSIC_SUBCHUNK;
            prefill_slices = MUS_BUF_FRAMES / MUSIC_SUBCHUNK;
            expected_calls = 1u;
            break;
        case 7: s_mus_w = MUS_RING_FRAMES - MUSIC_SUBCHUNK + 1u; break;
        case 8: s_mus_w = MUS_RING_FRAMES + 1u; break;
        case 9:
            s_mus_r = UINT32_MAX - (MUS_BUF_FRAMES - 1u);
            s_mus_w = UINT32_MAX - (MUSIC_SUBCHUNK - 1u);
            expected_calls = 1u;
            break;
        case 10: break;
        case 11:
            prefill_slices = MUS_BUF_FRAMES / MUSIC_SUBCHUNK;
            expected_calls = prefill_slices;
            break;
        case 12: s_music_worker = 42u; break;
        case 13: s_music_opl2 = true; break;
        default: require(0, "unknown case");
    }
    uint32_t initial_write = s_mus_w;
    uint32_t initial_read = s_mus_r;
    uint32_t initial_used = initial_write - initial_read;
    if (initial_used <= MUS_RING_FRAMES) {
        for (uint32_t i = 0; i < initial_used; ++i) {
            uint32_t frame = initial_read + i;
            uint32_t index = (frame % MUS_RING_FRAMES) * 2u;
            int16_t value = sample_value(frame);
            s_mus_ring[index] = value;
            s_mus_ring[index + 1u] = (int16_t)-value;
        }
    }
    if (mode == 10u)
        stop_music_producer();
    if (prefill_slices != 0u)
        fill_music_slices(prefill_slices);
    else
        cup_music_pump();
    require(calls == expected_calls, "entry-space work budget changed");
    require(hardware_calls == (mode == 13u), "wrong music synthesis backend");
    require(s_mus_w == initial_write + expected_calls * MUSIC_SUBCHUNK,
            "producer publication count changed");
    if (initial_used <= MUS_RING_FRAMES) {
        uint32_t remaining = s_mus_w - s_mus_r;
        require(remaining <= MUS_RING_FRAMES, "ring capacity exceeded");
        check_frames(s_mus_r, remaining);
        require((s_mus_r - initial_read) + remaining ==
                    initial_used + expected_calls * MUSIC_SUBCHUNK,
                "audio frames were lost or duplicated");
    }
    puts("PASS: producer returned with ordered audio");
    return 0;
}
"""


class DoomMusicPumpTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source = source_file(ROOT, "src/kernel/doom/i_sound_cupidos.cc").read_text(
            encoding="utf-8"
        )
        start = source.index("static bool fill_music_slices(")
        worker = source.index("static void music_worker_main(", start)
        pump = source.index("void cup_music_pump(void)", worker)
        end = source.index("\n}", pump) + 2
        producer = source[start:worker] + source[pump:end]
        constants = "\n".join(
            re.findall(r"^#define (?:MUS_(?:BUF_FRAMES|RING_BUFS|RING_FRAMES)|MUSIC_SUBCHUNK)\s+.*$",
                       source, re.MULTILINE)
        )
        cls.temporary = tempfile.TemporaryDirectory(prefix="cupid-music-pump-")
        cls.addClassCleanup(cls.temporary.cleanup)
        directory = Path(cls.temporary.name)
        fixture = directory / "music_pump_contract.cc"
        fixture.write_text(
            HARNESS.replace("/* CONSTANTS */", constants).replace(
                "/* PRODUCER */", producer
            ), encoding="utf-8"
        )
        cls.executable = directory / ("pump.exe" if os.name == "nt" else "pump")
        compiler = shlex.split(os.environ.get("CC", "gcc" if os.name == "nt" else "cc"))
        built = subprocess.run(
            compiler + ["-x", "c", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
                        str(fixture), "-o", str(cls.executable)],
            capture_output=True, text=True, timeout=30,
        )
        if built.returncode:
            raise AssertionError(built.stdout + built.stderr)

    def run_case(self, case):
        result = subprocess.run([str(self.executable), str(case)],
                                capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_uninitialized_music_returns(self):
        self.run_case(0)

    def test_full_ring_returns(self):
        self.run_case(1)

    def test_empty_ring_limits_a_game_call_to_one_slice(self):
        self.run_case(2)

    def test_partial_ring_limits_a_game_call_to_one_slice(self):
        self.run_case(3)

    def test_monotonic_counters_wrap(self):
        self.run_case(4)

    def test_draining_consumer_cannot_hold_caller(self):
        self.run_case(5)

    def test_draining_consumer_does_not_expand_entry_budget(self):
        self.run_case(6)

    def test_fractional_buffer_space_is_not_overwritten(self):
        self.run_case(7)

    def test_producer_publication_wraps_uint32(self):
        self.run_case(9)

    def test_invalid_occupancy_does_not_write(self):
        self.run_case(8)

    def test_stopped_stream_does_not_synthesize(self):
        self.run_case(10)

    def test_song_start_prefills_one_dma_block(self):
        self.run_case(11)

    def test_game_clock_leaves_synthesis_to_live_worker(self):
        self.run_case(12)

    def test_adlib_advances_music_without_rendering_pcm(self):
        self.run_case(13)


if __name__ == "__main__":
    unittest.main()
