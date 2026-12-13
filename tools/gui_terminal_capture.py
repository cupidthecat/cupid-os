## @file gui_terminal_capture.py
#  @brief Check QEMU framebuffer changes and recorded PCM audio.
"""Read P6 screendumps and finalize stopped QEMU WAV recordings."""
from __future__ import annotations

import os
import sys
import wave
from array import array
from dataclasses import dataclass
from pathlib import Path
from typing import BinaryIO

if __package__:
    from .gui_terminal_contracts import FrontierRuntimeContractError
else:
    from gui_terminal_contracts import FrontierRuntimeContractError


MIN_CHANGED_PIXELS = 16


@dataclass(frozen=True)
class FramebufferEvidence:
    """The dimensions and changed-pixel count from two QEMU screendumps."""

    width: int
    height: int
    changed_pixels: int


@dataclass(frozen=True)
class AudioEvidence:
    """The useful PCM facts retained from QEMU's WAV capture."""

    channels: int
    sample_rate: int
    frames: int
    peak: int


def _ppm_token(data: bytes, offset: int) -> tuple[bytes, int]:
    while offset < len(data):
        if data[offset] in b" \t\r\n":
            offset += 1
            continue
        if data[offset] == ord("#"):
            newline = data.find(b"\n", offset)
            if newline < 0:
                raise ValueError("unterminated PPM comment")
            offset = newline + 1
            continue
        break
    start = offset
    while offset < len(data) and data[offset] not in b" \t\r\n#":
        offset += 1
    if start == offset:
        raise ValueError("missing PPM header token")
    return data[start:offset], offset


def read_ppm(path: Path, label: str) -> tuple[int, int, bytes]:
    try:
        data = path.read_bytes()
    except OSError as error:
        raise FrontierRuntimeContractError(
            f"{label} framebuffer could not be read: {error}"
        ) from error

    try:
        magic, offset = _ppm_token(data, 0)
        width_token, offset = _ppm_token(data, offset)
        height_token, offset = _ppm_token(data, offset)
        maximum_token, offset = _ppm_token(data, offset)
        if magic != b"P6":
            raise ValueError("expected binary P6 PPM")
        width = int(width_token)
        height = int(height_token)
        maximum = int(maximum_token)
        if width < 1 or height < 1:
            raise ValueError("PPM dimensions must be positive")
        if maximum != 255:
            raise ValueError("PPM maximum channel value must be 255")
        if offset >= len(data) or data[offset] not in b" \t\r\n":
            raise ValueError("PPM header is not separated from pixels")
        if data[offset:offset + 2] == b"\r\n":
            offset += 2
        else:
            offset += 1
        pixels = data[offset:]
        expected = width * height * 3
        if len(pixels) != expected:
            raise ValueError(
                f"PPM has {len(pixels)} pixel bytes; expected {expected}"
            )
    except (ValueError, OverflowError) as error:
        raise FrontierRuntimeContractError(
            f"{label} framebuffer is not a valid P6 screendump: {error}"
        ) from error
    return width, height, pixels


def _validate_framebuffer_pixels(label: str, pixels: bytes) -> None:
    first = pixels[:3]
    for offset in range(3, len(pixels), 3):
        if pixels[offset:offset + 3] != first:
            return
    reason = "uniform" if any(first) else "black"
    raise FrontierRuntimeContractError(f"{label} framebuffer is {reason}")


def validate_framebuffer_change(
    before_path: Path,
    after_path: Path,
) -> FramebufferEvidence:
    """Require two visible, nonuniform frames with meaningful pixel changes."""
    before_width, before_height, before = read_ppm(
        before_path,
        "before",
    )
    after_width, after_height, after = read_ppm(after_path, "after")
    if (before_width, before_height) != (after_width, after_height):
        raise FrontierRuntimeContractError(
            "framebuffer dimensions changed from "
            f"{before_width}x{before_height} to "
            f"{after_width}x{after_height}"
        )
    _validate_framebuffer_pixels("before", before)
    _validate_framebuffer_pixels("after", after)
    # Mouse motion usually affects only a few scanlines.
    stride = before_width * 3
    changed_pixels = 0
    for row in range(0, len(before), stride):
        end = row + stride
        if before[row:end] == after[row:end]:
            continue
        changed_pixels += sum(
            before[offset:offset + 3] != after[offset:offset + 3]
            for offset in range(row, end, 3)
        )
    if changed_pixels < MIN_CHANGED_PIXELS:
        raise FrontierRuntimeContractError(
            "framebuffer changed by only "
            f"{changed_pixels} pixel(s) after mouse input; "
            f"expected at least {MIN_CHANGED_PIXELS}"
        )
    return FramebufferEvidence(
        width=before_width,
        height=before_height,
        changed_pixels=changed_pixels,
    )


def _pcm_peak(samples: bytes, sample_width: int) -> int:
    if sample_width == 1:
        return max((abs(sample - 128) for sample in samples), default=0)
    if sample_width in (2, 4):
        signed = array("h" if sample_width == 2 else "i", samples)
        if sys.byteorder != "little":
            signed.byteswap()
        return max(max(signed), -min(signed))
    if sample_width != 3:
        raise ValueError(f"unsupported PCM sample width: {sample_width}")
    peak = 0
    for offset in range(0, len(samples), sample_width):
        sample = int.from_bytes(
            samples[offset:offset + sample_width],
            "little",
            signed=True,
        )
        peak = max(peak, abs(sample))
    return peak


def _finalize_qemu_wav_header(recording: BinaryIO) -> None:
    # QEMU can leave both lengths at zero after monitor quit. Repair only
    # its canonical PCM header, using the private file's final length.
    header = bytearray(recording.read(44))
    if (
        len(header) != 44
        or header[:22] != b"RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0"
        or header[36:] != b"data\0\0\0\0"
    ):
        return

    file_size = recording.seek(0, os.SEEK_END)
    data_length = file_size - len(header)
    channels = int.from_bytes(header[22:24], "little")
    sample_bits = int.from_bytes(header[34:36], "little")
    block_align = int.from_bytes(header[32:34], "little")
    if (
        not block_align
        or block_align != channels * ((sample_bits + 7) // 8)
        or data_length % block_align
    ):
        raise ValueError("QEMU placeholder capture has misaligned PCM data")
    if file_size - 8 > 0xFFFFFFFF:
        raise ValueError("QEMU placeholder capture exceeds RIFF limits")
    header[4:8] = (file_size - 8).to_bytes(4, "little")
    header[40:44] = data_length.to_bytes(4, "little")
    recording.seek(0)
    recording.write(header)


def finalize_wav_audio(path: Path) -> AudioEvidence:
    """Finalize a stopped QEMU's private recording and check for audible PCM."""
    try:
        with path.open("r+b") as recording:
            _finalize_qemu_wav_header(recording)
            recording.seek(0)
            with wave.open(recording, "rb") as capture:
                channels = capture.getnchannels()
                sample_rate = capture.getframerate()
                frames = capture.getnframes()
                sample_width = capture.getsampwidth()
                if sample_rate < 1:
                    raise ValueError("sample rate must be positive")
                if frames < 1:
                    raise ValueError("capture has no frames")
                peak = 0
                frame_size = channels * sample_width
                for start in range(0, frames, 16384):
                    count = min(16384, frames - start)
                    samples = capture.readframes(count)
                    if len(samples) != count * frame_size:
                        raise ValueError("capture ended before all declared PCM frames")
                    peak = max(peak, _pcm_peak(samples, sample_width))
    except (EOFError, OSError, ValueError, wave.Error) as error:
        raise FrontierRuntimeContractError(
            f"audio capture is not a readable PCM WAV: {error}"
        ) from error
    if peak == 0:
        raise FrontierRuntimeContractError("audio capture is silent")
    return AudioEvidence(
        channels=channels,
        sample_rate=sample_rate,
        frames=frames,
        peak=peak,
    )
