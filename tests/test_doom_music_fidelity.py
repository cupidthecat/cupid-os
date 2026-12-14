import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The production types header assumes a 32-bit size_t. */
#define TYPES_H
#include "midiopl.cc"

static uint8_t registers[512];
static unsigned int register_writes;
static uint8_t patches[8 + 175 * 36] = "#OPL_II#";

void serial_write_string(const char *str) { (void)str; }
void OPL3_Reset(opl3_chip *chip, uint32_t rate) { (void)chip; (void)rate; }
static void record_write(uint16_t reg, uint8_t value) {
    registers[reg] = value;
    register_writes++;
}
void OPL3_WriteRegBuffered(opl3_chip *chip, uint16_t reg, uint8_t value) {
    (void)chip;
    record_write(reg, value);
}
void OPL3_GenerateStream(opl3_chip *chip, int16_t *dst, uint32_t frames) {
    (void)chip;
    (void)dst;
    (void)frames;
}

static void send(uint8_t status, uint8_t first, uint8_t second) {
    uint8_t event[] = {status, first, second};
    midiopl_feed(event, status >> 4 == 0xcu ? 2 : 3);
}

static uint8_t *patch(unsigned int program) { return &patches[8 + 36 * program]; }

static unsigned int frequency(unsigned int voice) {
    unsigned int bank = voice >= 9 ? 256 : 0;
    unsigned int channel = voice % 9;
    return (registers[bank + 0xb0 + channel] & 0x1f) * 256 +
           registers[bank + 0xa0 + channel];
}

static int playing(unsigned int voice) {
    return registers[(voice >= 9 ? 256 : 0) + 0xb0 + voice % 9] & 0x20;
}

static int bent_note(void) {
    send(0xb0, 101, 0);
    send(0xb0, 100, 0);
    send(0xb0, 6, 12);
    send(0x90, 60, 100);
    if (frequency(0) != 0x12b1 || !playing(0))
        return 1;
    send(0xe0, 0, 96);
    if (frequency(0) != 0x13cf || !playing(0))
        return 2;
    send(0xb0, 101, 127);
    send(0xb0, 100, 127);
    send(0xb0, 6, 2);
    send(0xe0, 0, 0);
    if (frequency(0) != 0x0eb1 || !playing(0))
        return 3;
    send(0x80, 60, 0);
    if (frequency(0) != 0x0eb1 || playing(0))
        return 4;
    midiopl_reset();
    send(0xe0, 0, 96);
    send(0x90, 59, 100);
    return frequency(0) == 0x12b1 && playing(0) ? 0 : 5;
}

static int fixed_and_layered_notes(void) {
    send(0xc0, 29, 0);
    send(0x90, 60, 100);
    if (frequency(0) != 0x12b1 || frequency(1) != 0x1269)
        return 1;
    send(0x80, 60, 0);
    if (playing(0) || playing(1))
        return 2;
    send(0x99, 39, 100);
    if (frequency(0) != 0x0ada || !playing(0))
        return 3;
    send(0x89, 39, 0);
    send(0x99, 40, 100);
    if (frequency(0) != 0x12b1 || !playing(0))
        return 4;
    send(0x89, 40, 0);
    send(0xc0, 0, 0);
    send(0x90, 96, 100);
    return frequency(0) == 0x1ab1 && playing(0) ? 0 : 5;
}

static int live_levels(void) {
    send(0x90, 60, 115);
    uint8_t carrier = registers[0x43];
    uint8_t modulator = registers[0x40];
    if (modulator >= 63 || carrier >= 63)
        return 1;
    send(0xb0, 7, 0);
    if (registers[0x43] != 63 || registers[0x40] != 63)
        return 2;
    send(0xb0, 7, 100);
    send(0xb0, 10, 0);
    return registers[0x43] == carrier && registers[0x40] == modulator &&
           registers[0xc0] == 0x11 && playing(0) ? 0 : 3;
}

static int layered_bend(void) {
    send(0xc0, 80, 0);
    send(0x90, 60, 100);
    if (frequency(0) != 0x12b1 || frequency(1) != 0x12b6)
        return 1;
    send(0xb0, 101, 0);
    send(0xb0, 100, 0);
    send(0xb0, 6, 0);
    send(0xb0, 38, 50);
    send(0xe0, 0, 96);
    if (frequency(0) != 0x12bb || !playing(0) || !playing(1))
        return 2;
    send(0xb0, 121, 0);
    return frequency(0) == 0x12b1 && frequency(1) == 0x12b6 ? 0 : 3;
}

static int crowded_chord(void) {
    send(0xc0, 29, 0);
    send(0x90, 60, 100);
    for (uint8_t note = 61; note < 78; note++)
        send(0x91, note, 100);
    if (!playing(0) || !playing(9) || frequency(0) != 0x12b1)
        return 1;
    send(0x80, 60, 0);
    unsigned int active = 0;
    for (unsigned int i = 0; i < 18; i++)
        active += playing(i) != 0;
    return active == 17 ? 0 : 2;
}

static int single_chip(void) {
    for (uint8_t note = 60; note < 71; note++)
        send(0x90, note, 100);
    return playing(8) && !playing(9) && registers[0x101] == 0 ? 0 : 1;
}

static int repeated_note(void) {
    send(0x90, 60, 100);
    send(0x80, 60, 0);
    unsigned int writes_after_release = register_writes;
    send(0x90, 60, 100);
    if (register_writes != writes_after_release + 1 || !playing(0))
        return 1;
    send(0x80, 60, 0);
    writes_after_release = register_writes;
    midiopl_init(patches, sizeof(patches));
    send(0x90, 60, 100);
    return playing(0) && register_writes > writes_after_release + 3 ? 0 : 2;
}

int main(int argc, char **argv) {
    if (argc != 2)
        return 99;
    patch(0)[10] = 1;   /* Additive patch with both operators audible. */
    patch(0)[9] = 20;
    patch(29)[0] = 4;
    patch(29)[2] = 6;   /* E1M1's guitar detune byte. */
    patch(80)[0] = 4;
    patch(80)[2] = 136; /* E1M1's square lead detune byte. */
    patch(132)[0] = 1;
    patch(132)[3] = 37; /* E1M1's fixed clap pitch. */
    patch(132)[18] = 244;
    patch(132)[19] = 255;
    if (argv[1][0] == 'a' || argv[1][0] == 's' || argv[1][0] == 'r')
        midiopl_set_opl2(record_write, argv[1][0] == 'a');
    midiopl_init(patches, sizeof(patches));
    switch (argv[1][0]) {
        case 'b': return bent_note();
        case 'f': return fixed_and_layered_notes();
        case 'l': return live_levels();
        case 'd': return layered_bend();
        case 'c': return crowded_chord();
        case 'a': return registers[0x101] == 0x20 ? crowded_chord() : 1;
        case 's': return single_chip();
        case 'r': return repeated_note();
        default: return 99;
    }
}
"""


class DoomMusicFidelityTests(unittest.TestCase):
    def test_midi_registers(self):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if compiler is None:
            self.skipTest("native C compiler unavailable")
        with tempfile.TemporaryDirectory(prefix="cupid-music-") as temporary:
            directory = Path(temporary)
            fixture = directory / "midi.c"
            fixture.write_text(HARNESS, encoding="utf-8")
            executable = directory / "midi.exe"
            includes = ("kernel/audio", "kernel/core", "drivers")
            options = [f"-I{ROOT / include}" for include in includes]
            compiled = subprocess.run((compiler, "-std=c11", "-ffreestanding", *options,
                                       fixture, "-o", executable), capture_output=True, text=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            for case in ("bend", "fixed and layered notes", "live levels", "detuned layer bend",
                         "crowded chord", "adlib chord", "single adlib chip", "repeated note"):
                with self.subTest(case=case):
                    result = subprocess.run((executable, case), capture_output=True, text=True, timeout=5)
                    self.assertEqual(result.returncode, 0, f"{case} check {result.returncode}")
