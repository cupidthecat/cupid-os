import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.checkout import source_file
from tests.test_doom_input_handoff import function


ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <stdbool.h>
#include <stdint.h>

#define OPL2_LEGACY_PORT 0x388u
#define OPL2_PRIMARY_PORT 0x220u
#define OPL2_SECONDARY_PORT 0x240u

struct chip {
    bool installed, timer_active, timer_works;
    uint8_t selected, timer_value, last_value;
    unsigned int writes, started_us;
};

static struct chip chips[3];
static unsigned int elapsed_us;
static uint16_t s_opl2_primary_port;
static bool use_second;
static void (*write_register)(uint16_t, uint8_t);

static struct chip *chip_at(uint16_t port) {
    port &= 0xfffeu;
    if (port == OPL2_PRIMARY_PORT)
        return &chips[0];
    if (port == OPL2_SECONDARY_PORT)
        return &chips[1];
    if (chips[1].installed)
        return &chips[1]; /* The second device also maps the AdLib alias. */
    return &chips[2];
}

static void outb(uint16_t port, uint8_t value) {
    struct chip *chip = chip_at(port);
    ++chip->writes;
    if ((port & 1u) == 0u) {
        chip->selected = value;
    } else if (chip->selected == 2u) {
        chip->timer_value = value;
    } else if (chip->selected == 4u) {
        chip->timer_active = value == 0x21u;
        chip->started_us = elapsed_us;
    } else {
        chip->last_value = value;
    }
}

static uint8_t inb(uint16_t port) {
    struct chip *chip = chip_at(port);
    if (!chip->installed)
        return 0xffu;
    if (chip->timer_active && chip->timer_works && chip->timer_value == 0xffu &&
        elapsed_us - chip->started_us >= 80u)
        return 0xc6u;
    return 6u;
}

static void timer_delay_us(uint32_t us) { elapsed_us += us; }
static void serial_write_string(const char *str) { (void)str; }

static void midiopl_set_opl2(void (*callback)(uint16_t, uint8_t), bool second) {
    write_register = callback;
    use_second = second;
}

/* PROBE */

int main(void) {
    if (select_opl2() || write_register || chips[0].writes || chips[2].writes)
        return 1;
    chips[2].installed = true;
    if (select_opl2() || chips[2].timer_active || chips[2].writes != 12u)
        return 2;
    chips[2].timer_works = true;
    if (!select_opl2() || use_second || chips[2].timer_active || chips[2].writes != 24u)
        return 3;
    write_register(0xa0, 7);
    if (chips[2].last_value != 7)
        return 4;
    chips[0].installed = chips[0].timer_works = true;
    if (!select_opl2() || use_second || chips[1].writes)
        return 5;
    chips[1].installed = chips[1].timer_works = true;
    if (!select_opl2() || !use_second || chips[0].timer_active || chips[1].timer_active)
        return 6;
    write_register(0xa0, 9);
    write_register(0x1a0, 11);
    if (chips[0].last_value != 9 || chips[1].last_value != 11 || chips[2].last_value != 7)
        return 7;
    return 0;
}
"""


class DoomAdLibTests(unittest.TestCase):
    def test_probe_and_register_writes_for_zero_one_and_two_chips(self):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if compiler is None:
            self.skipTest("native C compiler unavailable")
        source = source_file(ROOT, "src/kernel/doom/i_sound_cupidos.cc").read_text(encoding="utf-8")
        probe = "\n".join(function(source, name) for name in
                          ("static void opl2_write_port(", "static void opl2_write(",
                           "static bool opl2_present(", "static bool select_opl2("))
        with tempfile.TemporaryDirectory(prefix="cupid-adlib-") as temporary:
            directory = Path(temporary)
            fixture = directory / "adlib.cc"
            fixture.write_text(HARNESS.replace("/* PROBE */", probe), encoding="utf-8")
            executable = directory / "adlib.exe"
            compiled = subprocess.run((compiler, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror",
                                       fixture, "-o", executable), capture_output=True, text=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            tested = subprocess.run((executable,), capture_output=True, text=True, timeout=5)
            self.assertEqual(tested.returncode, 0, tested.stderr)
