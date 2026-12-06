from pathlib import Path
import tempfile
import unittest

from tools.bootstrap_toolchain import ToolRunner
from tools.cupidc_toolchain_contracts import _run_clean


ROOT = Path(__file__).resolve().parents[1]
SEED = ROOT / "bootstrap/seeds/i386-linux"

START = """bits 32
section .text
global _start
extern main
_start:
    and esp, -16
    call main
    mov ebx, eax
    mov eax, 1
    int 0x80
"""

CONTRACT = """#include <nuked_opl3.cc>

static opl3_chip chip;

void *memset(void *destination, int value, size_t size) {
    unsigned char *out = destination;
    for (size_t index = 0; index < size; index++) {
        out[index] = (unsigned char)value;
    }
    return destination;
}

static int check_envelope(void) {
    opl3_slot *slot = &chip.slot[0];
    OPL3_Reset(&chip, 44100u);
    slot->eg_rout = 504u;
    slot->pg_reset = 1u;
    slot->reg_tl = 7u;
    OPL3_EnvelopeCalc(slot);
    if (slot->eg_rout != 511u || slot->eg_out != 532u || slot->pg_reset != 0u) {
        return 1;
    }
    slot->eg_rout = 503u;
    OPL3_EnvelopeCalc(slot);
    if (slot->eg_rout != 503u) {
        return 2;
    }
    slot->eg_rout = 511u;
    slot->key = egk_norm;
    slot->reg_ar = 15u;
    OPL3_EnvelopeCalc(slot);
    if (slot->eg_gen != envelope_gen_num_attack || slot->eg_rout != 0u || slot->pg_reset != 1u) {
        return 3;
    }
    return 0;
}

static int check_pcm(void) {
    uint32_t digest = 2166136261u;
    unsigned nonzero = 0;
    int16_t pcm[2];

    OPL3_Reset(&chip, 44100u);
    OPL3_WriteReg(&chip, 0x105u, 1u);
    for (unsigned channel = 0; channel < 3; channel++) {
        OPL3_WriteReg(&chip, 0x20u + channel, 0x21u);
        OPL3_WriteReg(&chip, 0x23u + channel, 0x01u);
        OPL3_WriteReg(&chip, 0x40u + channel, 0x11u);
        OPL3_WriteReg(&chip, 0x43u + channel, 0x04u);
        OPL3_WriteReg(&chip, 0x60u + channel, 0xf3u);
        OPL3_WriteReg(&chip, 0x63u + channel, 0xe4u);
        OPL3_WriteReg(&chip, 0x80u + channel, 0x4au);
        OPL3_WriteReg(&chip, 0x83u + channel, 0x38u);
        OPL3_WriteReg(&chip, 0xc0u + channel, 0x30u | channel);
    }
    for (unsigned frame = 0; frame < 441000u; frame++) {
        if (frame % 11025u == 0) {
            for (unsigned channel = 0; channel < 3; channel++) {
                OPL3_WriteRegBuffered(&chip, 0xa0u + channel, 89u + channel * 22u + frame / 11025u);
                OPL3_WriteRegBuffered(&chip, 0xb0u + channel, 0x32u);
            }
        }
        if (frame % 11025u == 6615u) {
            for (unsigned channel = 0; channel < 3; channel++) {
                OPL3_WriteRegBuffered(&chip, 0xb0u + channel, 0x12u);
            }
        }
        OPL3_GenerateResampled(&chip, pcm);
        digest = (digest ^ (uint16_t)pcm[0]) * 16777619u;
        digest = (digest ^ (uint16_t)pcm[1]) * 16777619u;
        nonzero += pcm[0] || pcm[1];
    }
    return digest == 0xf7757c4au && nonzero == 440325u ? 0 : 4;
}

static int check_phase_step(void) {
    OPL3_Reset(&chip, 44100u);
    OPL3_WriteReg(&chip, 0x105u, 1u);
    OPL3_WriteReg(&chip, 0x104u, 1u);
    OPL3_WriteReg(&chip, 0xa0u, 245u);
    OPL3_WriteReg(&chip, 0xb0u, 9u);
    OPL3_WriteReg(&chip, 0x2bu, 7u);
    opl3_slot *paired = chip.channel[3].slotz[1];
    uint32_t expected = ((((245u | 256u) << 2) >> 1) * mt[7]) >> 1;
    OPL3_PhaseGenerate(paired);
    return paired->pg_phase == expected ? 0 : 5;
}

static int check_noise_and_quiet_waves(void) {
    OPL3_Reset(&chip, 44100u);
    opl3_slot *slot = &chip.slot[0];
    for (unsigned bit = 0; bit < 23u; bit++) {
        uint32_t noise = 1u << bit;
        uint32_t expected = noise;
        for (unsigned step = 0; step < 9u; step++) {
            expected = (expected >> 1) | (((expected ^ (expected >> 14)) & 1u) << 22);
        }
        if (OPL3_NoiseStep9(noise) != expected) {
            return 6;
        }
    }
    for (unsigned wave = 0; wave < 8u; wave++) {
        slot->reg_wf = wave;
        for (unsigned phase = 0; phase < 1024u; phase++) {
            slot->pg_phase_out = phase;
            for (unsigned attenuation = 383u; attenuation < 386u; attenuation++) {
                slot->eg_out = attenuation;
                OPL3_SlotGenerate(slot);
                if (slot->out != envelope_sin[wave](phase, attenuation)) {
                    return 7;
                }
            }
        }
    }
    return 0;
}

int main(void) {
    int status = check_envelope();
    if (status == 0) status = check_phase_step();
    if (status == 0) status = check_noise_and_quiet_waves();
    if (status == 0) status = check_pcm();
    return status;
}
"""


class DoomOpl3Tests(unittest.TestCase):
    def test_release_floor_preserves_envelopes_and_pcm(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="opl3-contract-", dir=build) as path:
            fixture = Path(path)
            logical = "/" + fixture.relative_to(ROOT).as_posix()
            (fixture / "start.asm").write_text(START, encoding="ascii")
            (fixture / "opl3.cc").write_text(CONTRACT, encoding="ascii")
            runner = ToolRunner(ROOT)
            _run_clean(runner, SEED / "cupidc.elf",
                       ("--root", ROOT, "-c", logical + "/opl3.cc", "--include-angle", "/kernel/audio",
                        "-I", "/kernel/core", "-o", logical + "/opl3.o"),
                       "compile the OPL3 contract", 120)
            _run_clean(runner, SEED / "cupidasm.elf",
                       ("-f", "elf32", fixture / "start.asm", "-o", fixture / "start.o"),
                       "assemble the OPL3 contract entry point", 120)
            program = fixture / "opl3.elf"
            _run_clean(runner, SEED / "cupidld.elf",
                       ("-m", "elf_i386", "--text-address", "0x08048000", "--entry", "_start",
                        "-o", program, fixture / "start.o", fixture / "opl3.o"),
                       "link the OPL3 contract", 120)
            _run_clean(runner, program, (), "check the envelope state and PCM", 120)
