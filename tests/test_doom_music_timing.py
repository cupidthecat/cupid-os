import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.checkout import source_file
from tests.test_doom_input_handoff import function


ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

static uint8_t *s_midi_buf;
static uint32_t s_midi_len;
static int s_music_loop;
static bool s_music_loop_pending;
static unsigned int slices, notes, notes_at_render[4];

static void midiopl_reset(void) {}

static void midiopl_feed(const uint8_t *message, uint32_t size) {
    if (size == 3 && (message[0] & 0xf0) == 0x90) {
        notes++;
    }
}

static void midiopl_render(int16_t *out, uint32_t frames) {
    (void)out;
    (void)frames;
    if (slices < sizeof(notes_at_render) / sizeof(notes_at_render[0])) {
        notes_at_render[slices] = notes;
    }
    slices++;
}
"""

CASES = r"""
int main(int argc, char **argv) {
    static const struct {
        unsigned int count;
        unsigned int notes[4];
    } expected[] = {
        {2, {2, 2}}, {2, {1, 2}}, {2, {2, 2}},
        {2, {0, 1}}, {4, {0, 0, 0, 1}}, {2, {0, 1}},
    };
    if (argc != 2 || argv[1][0] < '0' || argv[1][0] > '5') {
        return 2;
    }
    unsigned int test = (unsigned int)(argv[1][0] - '0');
    int16_t out[MUS_BUF_FRAMES * 2];
    unsigned int count = expected[test].count;
    s_midi_buf = scores[test].bytes;
    s_midi_len = scores[test].size;
    if (smf_init() != 0) {
        return 2;
    }
    for (unsigned int offset = 0; offset < MUS_BUF_FRAMES; offset += MUSIC_SUBCHUNK) {
        render_music_slice(out + offset * 2, offset + MUSIC_SUBCHUNK == MUS_BUF_FRAMES);
    }
    if (slices < count) {
        return 2;
    }
    for (unsigned int slice = 0; slice < count; slice++) {
        if (notes_at_render[slice] != expected[test].notes[slice]) {
            fprintf(stderr, "slice %u saw %u notes; expected %u\n",
                    slice + 1, notes_at_render[slice], expected[test].notes[slice]);
            return 1;
        }
    }
    return 0;
}
"""


def score(*tracks, division=1):
    header = b"MThd" + struct.pack(">IHHH", 6, 1 if len(tracks) > 1 else 0, len(tracks), division)
    chunks = (b"MTrk" + struct.pack(">I", len(track)) + track for track in tracks)
    return header + b"".join(chunks)


class DoomMusicTimingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if compiler is None:
            raise unittest.SkipTest("native C compiler unavailable")
        # Set one tick to the duration of the production 64-frame render slice.
        tempo = bytes((0, 0xff, 0x51, 3, 0x00, 0x0b, 0x56))
        note = bytes((1, 0x90, 60, 100))
        end = bytes((1, 0xff, 0x2f, 0))
        second_track = bytes((0, 0xc1, 0))
        # The note track has a pending event when the conductor changes tempo.
        faster = bytes((1, 0xff, 0x51, 3, 0x00, 0x03, 0xe8))
        slower = bytes((1, 0xff, 0x51, 3, 0x00, 0x17, 0x70))
        fractional = bytes((0, 0xff, 0x51, 3, 0x00, 0x22, 0x04))
        inputs = (
            score(tempo + note + end, second_track + bytes((1, 0x91, 64, 100)) + end),
            score(tempo + note + end, second_track + bytes((2, 0x91, 64, 100)) + end),
            score(tempo + note + bytes((0, 0x90, 64, 100)) + end),
            score(tempo + faster + end, second_track + bytes((3, 0x91, 64, 100)) + end),
            score(tempo + slower + end, second_track + bytes((2, 0x91, 64, 100)) + end),
            score(fractional + note + end, division=3),
        )
        records = [f"static uint8_t score_{index}[] = {{{', '.join(map(str, data))}}};"
                   for index, data in enumerate(inputs)]
        table = "\n".join(records) + "\nstatic struct { uint8_t *bytes; uint32_t size; } scores[] = {\n"
        table += "".join(f"    {{score_{index}, sizeof(score_{index})}},\n" for index in range(len(inputs)))
        table += "};\n"

        source = source_file(ROOT, "src/kernel/doom/i_sound_cupidos.cc").read_text(encoding="utf-8")
        midi = source[source.index("#define SMF_MAX_TRACKS"):source.index("/* Music producer/consumer ring buffer")]
        constants = "\n".join(line for line in source.splitlines()
                              if line.startswith(("#define MUS_BUF_FRAMES ", "#define MUSIC_SUBCHUNK ")))
        temporary = tempfile.TemporaryDirectory(prefix="cupid-doom-music-timing-")
        cls.addClassCleanup(temporary.cleanup)
        work = Path(temporary.name)
        fixture = work / "music_timing.cc"
        fixture.write_text("\n".join((HARNESS, midi, constants,
                                     function(source, "static void render_music_slice("), table, CASES)),
                           encoding="utf-8")
        cls.program = work / ("music_timing.exe" if os.name == "nt" else "music_timing")
        built = subprocess.run((compiler, "-x", "c", "-std=c11", "-O2", "-Wall", "-Werror", fixture,
                                "-o", cls.program), capture_output=True, text=True, timeout=30)
        if built.returncode:
            raise AssertionError(built.stdout + built.stderr)

    def test_events_at_the_render_boundary(self):
        cases = ("events in two tracks", "event due in the next slice", "same-track chord",
                 "faster tempo advances a queued note", "slower tempo delays a queued note",
                 "fractional tick keeps the note in the next slice")
        for index, name in enumerate(cases):
            with self.subTest(case=name):
                result = subprocess.run((self.program, str(index)), capture_output=True, text=True, timeout=5)
                self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
