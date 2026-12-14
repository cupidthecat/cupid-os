import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.checkout import source_file
from tests.test_doom_input_handoff import ROOT, function


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define PIT_FREQUENCY 1193180
#define MODEL_PIT_HZ 1193182u
#define TEST_FREQUENCY 2800000000ull

static uint64_t tsc_freq;
static uint64_t port_cycles;
static uint32_t pit_ticks_per_ms;
static unsigned int sample, elapsed, next_byte, selected, divisor, interrupts;
static unsigned int port61 = 0x0fu;
static int missed_zero;

static void require(int ok, const char *message) {
    if (!ok) {
        fprintf(stderr, "%s\n", message);
        exit(3);
    }
}

static void sample_pit(void) {
    const int offsets[] = {-8192, -1, 0, 65536};
    require(sample < sizeof(offsets) / sizeof(offsets[0]), "PIT calibration did not complete");
    elapsed = divisor + offsets[sample] + (sample == 2 && missed_zero ? 2 : 0);
    sample++;
}

static void outb(uint16_t port, uint8_t data) {
    if (port != 0x43 || data != 0) {
        port_cycles += TEST_FREQUENCY / 1000u;
    }
    switch (port) {
    case 0x43:
        if (data == 0) {
            sample_pit();
        } else {
            require(data == 0x30 || data == 0xb0, "unexpected PIT control word");
            selected = data >> 6;
        }
        next_byte = 0;
        break;
    case 0x40:
    case 0x42:
        require((unsigned int)(port - 0x40) == selected, "wrong PIT counter written");
        if (next_byte++ == 0) divisor = data;
        else divisor |= (unsigned int)data << 8;
        break;
    case 0x61:
        require((data & 0x0cu) == 0x0cu, "speaker register control bits changed");
        if (selected == 2 && (data & 1)) {
            require((port61 & 1) == 0, "speaker gate must start low");
            require((data & 2) == 0, "speaker must be muted during calibration");
        }
        port61 = data;
        break;
    default:
        require(0, "unexpected hardware port write");
    }
}

static uint8_t inb(uint16_t port) {
    if (port == 0x61) {
        if (selected == 2 && (port61 & 1)) {
            sample_pit();
            return (uint8_t)(port61 | (elapsed >= divisor ? 0x20u : 0));
        }
        return (uint8_t)port61;
    }
    require(port == 0x40 && selected == 0, "wrong PIT counter read");
    uint16_t value = (uint16_t)(divisor - elapsed);
    return (uint8_t)(next_byte++ == 0 ? value : value >> 8);
}

static uint64_t rdtsc(void) {
    return port_cycles + TEST_FREQUENCY * elapsed / MODEL_PIT_HZ;
}

static void timer_callback_channel0(void) {}

static void timer_init(uint32_t hz) {
    require(hz == 100, "system timer rate changed");
    interrupts++;
}

static void timer_configure_channel(uint32_t channel, uint32_t hz, void (*callback)(void)) {
    require(channel == 0 && hz == 100 && callback == timer_callback_channel0,
            "system timer callback changed");
    interrupts++;
}
"""

CHECK = r"""
int main(int argc, char **argv) {
    require(argc == 2, "supply one PIT sample case");
    missed_zero = argv[1][0] == '1';
    calibrate_timer();
    if (tsc_freq < TEST_FREQUENCY * 99 / 100 || tsc_freq > TEST_FREQUENCY * 101 / 100) {
        fprintf(stderr, "calibrated %llu Hz after %u PIT samples\n",
                (unsigned long long)tsc_freq, sample);
        return 1;
    }
    require(interrupts == 2 && pit_ticks_per_ms == 1193, "system timer was not initialized");
    if (selected == 2) require(port61 == 0x0e, "speaker gate was not released");
    return 0;
}
"""


class PitCalibrationRuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if compiler is None:
            raise unittest.SkipTest("native C compiler unavailable")
        kernel = source_file(ROOT, "src/kernel/core/kernel.cc").read_text(encoding="utf-8")
        pit = source_file(ROOT, "src/drivers/pit/pit.cc").read_text(encoding="utf-8")
        pit_measure = function(pit, "uint64_t pit_measure_tsc(")
        header = source_file(ROOT, "src/drivers/pit/pit.h").read_text(encoding="utf-8")
        definitions = "\n".join(line for line in header.splitlines() if line.startswith("#define PIT_"))
        temp = tempfile.TemporaryDirectory(prefix="cupid-pit-calibration-")
        cls.addClassCleanup(temp.cleanup)
        source = Path(temp.name) / "calibration.cc"
        source.write_text("\n".join((definitions, HARNESS, pit_measure,
                                    function(kernel, "void calibrate_timer("), CHECK)), encoding="utf-8")
        cls.program = Path(temp.name) / ("calibration.exe" if os.name == "nt" else "calibration")
        result = subprocess.run((compiler, "-x", "c", "-std=c11", "-O2", "-Wall", "-Werror",
                                 source, "-o", cls.program), capture_output=True, text=True, timeout=30)
        if result.returncode:
            raise AssertionError(result.stdout + result.stderr)

    def test_terminal_count_sampled(self):
        self.check_clock("0")

    def test_terminal_count_missed(self):
        self.check_clock("1")

    def check_clock(self, case):
        result = subprocess.run((self.program, case), capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
