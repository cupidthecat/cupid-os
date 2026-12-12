import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.checkout import source_file
from tests.test_doom_input_handoff import function


ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r"""
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

#define MAX_CACHED_SFX 1

typedef struct { int lumpnum; } sfxinfo_t;
typedef struct {
    int16_t *pcm;
    uint32_t frames;
    uint8_t cached;
} sfx_cache_entry_t;

static sfx_cache_entry_t s_cache[MAX_CACHED_SFX];
static uint8_t wave[136] = {3, 0, 17, 43, 2, 0, 0, 0};
static unsigned int wave_length = 10;
static int16_t output[144];
static unsigned int alloc_calls;

static int W_LumpLength(unsigned int lump) {
    assert(lump == 0u);
    return (int)wave_length;
}

static void *W_CacheLumpNum(int lump, int tag) {
    assert(lump == 0 && tag == 1);
    return wave;
}

static void *kmalloc(size_t bytes) {
    assert(bytes <= sizeof(output));
    alloc_calls++;
    return output;
}
"""

CASES = r"""
int main(int argc, char **argv) {
    sfxinfo_t sound = {0};

    assert(argc == 2);
    switch (atoi(argv[1])) {
    case 1:
        wave[4] = 1;
        wave_length = 9;
        wave[9] = 255;
        assert(cache_sfx(&sound) == 0);
        assert(s_cache[0].frames == 2);
        assert(output[0] == -32768 && output[1] == -32768);
        break;
    case 2:
        wave[2] = 153;
        wave[3] = 64;
        wave[9] = 255;
        assert(cache_sfx(&sound) == 0);
        assert(s_cache[0].frames == 2);
        assert(output[0] == -32768 && output[1] == 16190);
        break;
    case 3:
        wave[2] = 153;
        wave[3] = 64;
        wave[8] = 255;
        assert(cache_sfx(&sound) == 0);
        assert(s_cache[0].frames == 2);
        assert(output[0] == 32512 && output[1] == -16447);
        break;
    case 4:
        wave[8] = 128;
        wave[9] = 255;
        assert(cache_sfx(&sound) == 0);
        assert(s_cache[0].frames == 4);
        assert(output[0] == 0 && output[1] == 16256);
        assert(output[2] == 32512 && output[3] == 32512);
        assert(cache_sfx(&sound) == 0 && alloc_calls == 1);
        break;
    case 5:
        wave[4] = 34;
        wave_length = 42;
        wave[24] = 128;
        wave[25] = 255;
        assert(cache_sfx(&sound) == 0);
        assert(s_cache[0].frames == 4);
        assert(output[0] == 0 && output[3] == 32512);
        break;
    case 6:
        wave[4] = 20;
        wave[8] = 128;
        wave[9] = 255;
        assert(cache_sfx(&sound) == 0);
        assert(s_cache[0].frames == 4 && output[3] == 32512);
        break;
    case 7:
        wave[0] = 0;
        assert(cache_sfx(&sound) != 0);
        wave[0] = 3;
        wave[4] = 0;
        assert(cache_sfx(&sound) != 0);
        assert(!s_cache[0].cached && !alloc_calls);
        break;
    case 8: {
        const uint32_t rates[] = {16000u, 65535u};
        wave[4] = 128;
        wave_length = sizeof(wave);
        for (unsigned i = 0; i < 96; ++i)
            wave[24 + i] = (uint8_t)(i * 37u + 15u);
        for (unsigned i = 0; i < 2; ++i) {
            uint32_t rate = rates[i];
            s_cache[0].cached = 0;
            wave[2] = (uint8_t)rate;
            wave[3] = (uint8_t)(rate >> 8);
            assert(cache_sfx(&sound) == 0);
            assert(s_cache[0].frames == 96u * 22050u / rate);
            for (uint32_t frame = 0; frame < s_cache[0].frames; ++frame) {
                uint64_t q16 = ((uint64_t)frame * rate * 65536u) / 22050u;
                uint32_t first = (uint32_t)(q16 >> 16);
                uint32_t next = first < 95u ? first + 1u : first;
                int32_t s0 = (int32_t)wave[24 + first] - 128;
                int32_t s1 = (int32_t)wave[24 + next] - 128;
                int32_t frac = (int32_t)(q16 & 0xffffu);
                assert(output[frame] == s0 * 256 + (((s1 - s0) * frac) >> 8));
            }
        }
        break;
    }
    default:
        return 2;
    }
    return 0;
}
"""


class DoomPcmTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if compiler is None:
            raise unittest.SkipTest("native C compiler unavailable")
        temporary = tempfile.TemporaryDirectory(prefix="cupid-doom-pcm-")
        cls.addClassCleanup(temporary.cleanup)
        workspace = Path(temporary.name)
        source = source_file(ROOT, "src/kernel/doom/i_sound_cupidos.cc").read_text(encoding="utf-8")
        harness = workspace / "sound.c"
        harness.write_text(FIXTURE + function(source, "static int cache_sfx(") + CASES,
                           encoding="utf-8")
        cls.program = workspace / ("sound.exe" if os.name == "nt" else "sound")
        subprocess.run((compiler, "-std=c11", "-O2", "-Wall", "-Werror", harness,
                        "-o", cls.program), check=True, capture_output=True, text=True, timeout=30)

    def test_dmx_sample_conversion(self):
        for case, name in enumerate((
            "one sample", "large upward slope", "large downward slope", "last sample and cache",
            "padding", "short payload", "unsupported or empty sound", "fractional phase carries",
        ), 1):
            with self.subTest(case=name):
                result = subprocess.run((self.program, str(case)), capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
