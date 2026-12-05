# Freedoom runtime handoff

## Mouse input

Doom reads relative movement and buttons from USB and PS/2 mice. Movement
continues when the desktop pointer reaches an edge. Run `doom -nomouse`
to play with the keyboard. Doom releases mouse capture when the game exits.

The four-CPU test turned the view in E1M1 with both devices and returned
to the shell on Windows and WSL. A driver test also checked that motion
reports continue at the right edge of the screen. With `-nomouse`, the
guest still received four USB reports and the camera stayed fixed. Doom
keeps a quick press until the next game command, even when the player has
already released the button.

## Seeking through the IWAD

Freedoom's texture setup reads patches from across the IWAD. FAT16 used to
restart at the start of the file whenever a read went behind its last cached
cluster. The driver now keeps one checkpoint every 256 links per open file.
The next read starts at the closest known cluster, and reopening a file clears
the checkpoints.

A CupidC-built test ran the real FAT16 reader against a fragmented test chain
using the 1,045 distinct patch reads from the pinned IWAD. FAT reads dropped
from 7,203,885 to 99,256. Both versions made 20,713 data reads and returned
identical bytes. The tests also cover short chains, I/O errors and independent
read handles.

Windows and WSL built the same 200 MiB release with the checkpoints. Both
four-CPU guests ran Freedoom and returned to the shell with valid stereo
AC97 capture at 44.1 kHz. The source disk hashes matched before and after.

## Capture AC97 playback

Doom and the AC97 tone test use the clock calibrated at boot. Calibration
waits on the PIT output, which stays high after the interval ends.

Doom's sound converter preserves the last sample and scales the interpolated
value without overflowing. The Windows and WSL decoder checks matched every
sample in the 69 bundled sound effects against an independent reference.

Doom also processes every MIDI event due at a render boundary before it
synthesizes the next slice. The timing check covers events in separate
tracks, chords in one track, and a note due one slice later.
Tempo changes also apply to notes already queued in other tracks. The clock
keeps fractional ticks across slices. The event traces for Freedoom's
`D_E1M1`, `D_E1M2`, `D_E4M4`, and `D_E4M9` match an independent tempo calculation.

Build an image with the pinned Freedoom WAD and run the release check
with QEMU's WAV backend.

```sh
make -j2 all WAD_SRCS=third_party/freedoom/0.13.0/freedoom1.wad
python3 bootstrap/guest/check_guest_release_runtime.py cupidos.img \
  --doom-only --capture-ac97 build/freedoom-ac97.wav --timeout 4800
```

For a shorter interactive check on the same release, use:

```sh
python3 bootstrap/guest/check_guest_release_runtime.py cupidos.img \
  --doom-interactive --capture-ac97 build/freedoom-playback.wav --key-pause 1.2
```

The interactive check starts the first level, waits for graphics, sends
movement and quit keys, and checks the return to Terminal. Both modes
run `ls` before Doom to verify the shell compiler in the same boot.

The timedemo requires all 7,117 game ticks and a return to Terminal. The
runner publishes the WAV after QEMU closes it and the PCM check finds
nonzero audio.
Some QEMU builds leave the WAV length fields empty. The checker fills
them in before publishing the recording. A failed run preserves an
earlier recording at the same path.

To check the guest mixer on its own, run `audiotest sine`. The QEMU
smoke runner takes the same `--capture-ac97` option with that command.
Add `--private-image` to keep the source disk unchanged.
Windows and WSL captured the same stereo PCM at 44,100 Hz. After trimming
leading and trailing silent frames, each recording contained 88,065 frames
with SHA-256
`f623278aa6a8fd629d4ac19d92a391b9a083f696b57101c897a92f4cbd1520f1`.
The backends can capture different amounts of silence before and after the tone.

## OPL3 envelope cost

On WSL QEMU 10.2.1, 79 of 90 CPU samples during `demo1` were in OPL3
synthesis. The envelope update accounted for 35 samples. Cupid OS now
skips rate calculation once a key-off envelope has reached the release
floor. It still updates attenuation for the current sample, settles the
envelope at `0x1ff`, and clears the phase reset flag. A new key press
takes the normal attack path.

In five alternating runs of ten seconds of CupidC-built synthesis,
median host time fell from 4.37 to 3.37 seconds. Both versions produced
the same checksum across 441,000 stereo frames. The contract checks the
release floor, the value below it, and an instant attack after a key
press. Windows and WSL passed `python -m unittest tests.test_doom_opl3`.
Allowing the shortcut on key press made the attack check fail.

Windows and WSL built the same 200 MiB test disk. Both four-CPU guests
ran `ls` through CupidC, opened the first Freedoom level, and returned to
Terminal. Windows captured 2,935,933 AC97 frames and WSL captured
3,149,963. Both recordings contain stereo audio at 44.1 kHz. The disk had
SHA-256 `f5485a44b8a286f733d201ba06eee023e56813b5087ba7e7ec5cb6667ae0c7dd`.

The WSL source build with the new `doom -timedemo demo1` help line also
passed the four-CPU check. Its disk had SHA-256
`5e34285b51c779b8fe525cf8dec40195c2c1b54933703a3577a8f945c26058a3`
and captured 3,410,327 stereo AC97 frames.

For the legacy comparison, GCC 15.2.0 built `0333208e` with the original
Makefile. The four-CPU legacy guest stopped with an invalid opcode, so
the comparison uses one CPU on WSL QEMU 10.2.1 with the WAV backend.
Both 200 MiB disks contain the pinned Freedoom 1 IWAD. The legacy run
reached graphics in 20.26 seconds, finished 7,117 game ticks in 99.31
host seconds, and returned to Terminal. The guest reported 3,476 real
ticks, which gives 71.66 fps at 35 ticks per second.

## Play from a source work disk

If you prepared the source work disk with the checked ISO and the pinned
Freedoom WAD, the disk stores the WAD at `/disk/release/a1`. Copy it to
HomeFS with a `.wad` extension before starting Doom.

```text
mkdir /home/doom
cp /disk/release/a1 /home/doom/freedoom1.wad
doom
```

## Check saves across boots

Run this on an image with the pinned Freedoom WAD.

```sh
python3 bootstrap/guest/check_guest_release_runtime.py cupidos.img \
  --doom-save --key-pause 3 --timeout 1200
```

Add `--nic rtl8139` to use RTL8139 for both boots. The default is e1000.

The check boots a private disk copy, saves E1M1 through the game menu and
reads the slot back from HomeFS. The second boot starts on E1M2, loads
the saved slot through the menu and saves again in a different slot.
The first slot must keep its exact bytes and the new slot must contain
E1M1. The checker waits for the Save and Load menu titles and each slot
redraw. It waits for HomeFS to flush the save before sending the quit keys.

Windows and WSL exercised the save and reload on four CPUs with e1000.
Both wrote 61,342 bytes per slot and kept the first slot byte-identical
through the second boot. Each slot also matched across hosts. All 93
release and terminal-smoke tests passed on each host. The source disk had SHA-256
`496a93c790c598ddc062779d3f6dc39e53fbc5db1cd5f07bbd31ec40fa676467`.

The RTL8139 check also passed on Windows and WSL. It used the mouse-enabled
200 MiB disk and saved 61,342 bytes to each slot. After reboot, the first slot
still matched its original bytes and the new slot recorded E1M1. The source
disk kept SHA-256
`7c715dc34ff2a9bb28304b01c41c4167328fe176bff4e8232fefed813e39bfae`.

The first scripted run sent save keys while the display was still black.
Frame captures showed a partly entered name and no saved slot on disk.
Waiting for the rendered menu and the HomeFS flush made the save visible
to the host readback. The checker retries once if the shell rejects a
command with an undefined-variable error before Doom opens the WAD.

## Live speaker check, 2026-12-04

WSL and native Windows booted private copies of the same 200 MiB release
with four emulated CPUs. Both guests compiled and ran `ls` with CupidC,
opened the pinned Freedoom WAD, initialized sound and reached E1M1. The
source disk kept SHA-256
`a24fa9780a2b1195b48a95f649d1b18078bb29234c323e6a14b27f3222827611`.

Native Windows playback was audible through QEMU's SDL/WASAPI backend.
DirectSound had failed before boot because its capture device could not
initialize. WSL playback was inaudible. A separate `pactl info` query to
the WSLg PulseAudio socket timed out. Headless AC97 captures from this
same image had nonzero stereo PCM at 44.1 kHz on both hosts. The live
WSLg playback path and smooth playback still need qualification.

## Desktop and Doom responsiveness

The same 200 MiB release took about 20 seconds on Windows and 97 seconds on
WSL to initialize E1M1 graphics in a paired QEMU run. Both produced sound
at the Windows output device. QEMU's Windows AC97 recording reproduced
the gaps with either the host audio driver or the silent backend. The
`audiotest sine` recording matched the known-good PCM in both cases.

An isolated Windows run advanced Doom at 0.4 game ticks per second. Stopping
the music producer in guest memory raised that to 33.7. Restoring music
dropped it to 0.7. Most samples found fewer than 512 frames ready for the
AC97 callback. The WSL desktop profile also spent time waiting for USB
interrupt transfers from the mouse and keyboard.

USB polling now runs on a kernel thread. The desktop presents its animated
wallpaper on an 80 ms timer and can redraw the cursor between animation
frames. Doom shows a loading message while the WAD opens. On SMP, a second
kernel thread renders Doom's music into the same PCM ring used by AC97.
The game thread renders at most one 64-frame slice per call if the worker
is unavailable. Song startup fills one 512-frame block before playback.

The rebuilt disk reached E1M1 graphics in 17 seconds on Windows and
92 seconds on WSL. Over the first 25 seconds of play, Windows ran at
35 game ticks per second and WSL ran at 34. The render counters averaged
11 and 13 frames per second, respectively. Both AC97 recordings still
contained music dropouts. The Windows playback session registered sound
in all 100 output meter samples. All 68 focused Doom and USB tests passed
on both hosts.

Doom now packs each palette color once and reuses it for all four pixels
in the default 2× draw. Texture column lookups are built when a level
precaches them or when the renderer first requests them. E1M1 names 114 of
Freedoom's 963 wall textures and references 163 of the 1,045 patches.

OPL3 caches phase increments between register writes. Outside rhythm mode
it advances the noise generator in four groups of nine steps. A quiet
operator keeps its phase, feedback and waveform sign. Hosted CupidC PCM
checks match the original checksum over 441,000 stereo frames. Two
alternating benchmarks measured 3.12 to 2.42 seconds after the first
changes, and 2.77 to 2.32 seconds after combining the quiet-operator work.

Private copies of the next disk reached E1M1 graphics in 7.9 seconds on
Windows and 8.6 seconds on WSL. The render counters averaged 39 and 37
frames per second. The music worker produced 7,773 and 7,188 frames per
second. AC97 playback needs 22,050, so the software music still drops out.
The WSL tests used a buffered relay. Its blocking predecessor delayed
game startup to 77 seconds even on a scratch disk with flushes bypassed.
With the buffered route and normal disk writes, the same disk took
20 seconds. The later WSL test read a local QEMU WAV output file and sent
the PCM to Windows on a separate thread.

## Power-on to desktop

Before the startup change, QEMU reached the desktop in about 45 seconds
on both hosts. About 36 seconds went to the crypto checks. The boot
processor now starts the ECDSA, P-256, and other crypto tests as
independent jobs on available secondary CPUs. Network startup still
waits for all 62 checks. The boot CPU runs any job it cannot delegate.

The four-CPU Windows guest reached the desktop in 18.2 seconds, and the
WSL guest took 21.8 seconds. The single-CPU WSL fallback took 41.3 seconds.
Each run reported all 62 checks before networking registered the interface.

## AdLib music in QEMU

Graphical QEMU launches start four virtual CPUs and attach AdLib chips
at I/O ports `0x220` and `0x240`. Cupid OS tests each chip's timer.
A single AdLib chip can still use the standard `0x388` address. QEMU
synthesizes the music, and Doom sends sound effects through AC97.
Set `QEMU_MUSIC_DEVICE=` to boot with software OPL3, or set
`QEMU_CPUS=1` to test single-CPU startup.

E1M1 uses 955 pitch-bend events and sets a 12-semitone bend range.
The synth applies that range to held notes and both layers of a patch.
It also uses each fixed-pitch drum's GENMIDI note and applies live
channel volume to both audible operators in additive patches. The
register tests check these cases, note release, and the one- and
two-chip paths.

A replay of the pinned E1M1 score tracked the 5,259 note-ons supported
by the GENMIDI bank. With one chip and the previous allocation, 2,549
main voices were interrupted. With two chips and priority for primary
voices, every main voice held until note-off. When voices ran out,
511 secondary layers were skipped at note-on. The extra percussion
keys beyond the bank's 35–81 range still have no GENMIDI patch.
AdLib uses mono OPL2 waveforms. Recordings made with a SoundFont can
sound different.

The same Cupid-built image detected both chips on Windows and WSL
QEMU. Interactive E1M1 reached graphics in 7.3 seconds on Windows and
8.0 seconds on WSL. Both ran at 35 game ticks per second and rendered
about 40 frames per second. The 29-second recordings had no clipping
or digital-silence gaps of 20 ms or longer. Live listening confirmed
that the music sounded better on both hosts.

## Freedoom timedemo with four CPUs

WSL QEMU 10.2.1 ran `doom -timedemo demo1` with the pinned IWAD,
`-cpu max`, two AdLib devices, and the WAV backend. The four-CPU
legacy GCC image at `0333208e` repeated its invalid-opcode failure
before the desktop. It completed the same demo at 86.19 fps on one CPU
in this test session. The earlier one-CPU run measured 71.66 fps.

The current one-CPU guest reached the desktop and stopped handling
input after scheduling the USB worker. The worker waited for timers
without yielding back to the desktop. A private copy that skipped
starting the worker restored input and reached the timedemo. The
kernel now uses its cooperative USB path on one CPU and keeps the
worker on SMP.

The first candidate expanded each scanline once and used the SIMD
copy for the second row. Checked CupidC test programs produced the
same pixels. The median time for 1,200 frames fell from 1.62 to 1.12
seconds over five alternating runs. The AdLib driver skips repeated
register values and still writes each key-on and key-off edge. In
the E1M6 score used by `demo1`, a full replay cut register writes
from 81,259 to 47,135 and preserved all 11,386 key edges. A private
test that removed the AdLib port waits still sampled about 28 game
ticks per second on one CPU, close to the build with the waits.

In the four-CPU comparison, both Cupid-built images completed all
7,117 game ticks and returned to Terminal. The prior image took 144.00
seconds after graphics appeared and reported 49.41 fps. The candidate
took 127.08 seconds and reported 55.99 fps. This is 13% faster. The one-CPU
candidate also finished and returned to Terminal at 31.34 fps.

The final renderer uses checked CupidASM for column and span drawing,
the 2× palette expansion, and 16.16 multiply and divide. The C routines
still set up textures and clipping. The assembly contract compares the
complete output against C, checks empty draws, and exercises signed
fixed-point inputs and division saturation. The object is included in
the strict disassembly manifest and the in-guest kernel build plan.

Visible single-player games can render while waiting for the next
35 Hz simulation tick. Startup and network games still wait for tics,
and the timedemo still uses one simulation tick per rendered frame.

The first raster build completed the four-CPU demo at 118.39 fps.
In live E1M6, both hosts dipped below 60 fps during the first shot's
sample window. The final build copies only the Doom viewport, updates
positional audio on game tics, and advances the SFX resampler with an
exact fractional remainder. The decoder tests compare the resulting
samples to the division-based calculation.

Both four-CPU guests ran E1M6 with visible QEMU windows and the same
movement and firing sequence. Windows averaged 90.09 rendered fps
and WSL averaged 96.82. Across 25 roughly one-second windows on each
host, the lows were 71.03 and 68.60 fps respectively. Simulation stayed
at 35 ticks per second. The WAV captures contained no clipping or
digital-silence gaps of 20 ms or longer.

The final WSL timedemo completed all 7,117 game ticks in 59.30 seconds
after graphics appeared, reported 119.99 fps, and returned to Terminal.
The disk used for live play and timedemo matched the CupidBuild release
image byte for byte.

Windows and WSL also saved E1M1, booted again into E1M2, loaded the
first slot, and saved the restored E1M1 in a second slot. The first
slot stayed byte-identical through the reload, and both 61,342-byte
slots matched across hosts.

## Matched release audio, 2026-12-03

Windows QEMU 10.2.50 and WSL QEMU 10.2.1 used four emulated CPUs and
private copies of the 200 MiB disk with SHA-256
`a0fc89698af3ee06423aae21db360c20238ab0ac431f1c68c0e7cca35a312995`.
Both ran `--doom-interactive --capture-ac97` with a 1.2-second key pause.
They loaded the pinned WAD, reached 320-by-200 game graphics and returned
to Terminal after the quit keys.

Both captures had two channels at 44,100 Hz and a peak sample of 8,192.
Windows recorded 12,525,854 frames and WSL recorded 15,116,294. Each had
nonzero samples in 105 windows of 100 ms. The longest silence between
nonzero windows was 25.8 seconds on Windows and 27.4 seconds on WSL.
Smooth playback still needs a check.

## Interactive audio, 2026-12-02

WSL ran `doom -warp 1 1` with one emulated CPU on a private copy of
the rebuilt `bb64c4c0` release. The game reached graphics, accepted
keyboard input and returned to Terminal. QEMU captured 17,050,905
stereo frames at 44,100 Hz. The peak PCM sample was 8,192.

Windows reached the same shell return on four CPUs with the same
image. The survival check then caught an EHCI driver panic while
it was waiting for DMA ownership to clear. The checker withheld
the WAV. Earlier capture attempts on both hosts timed out.

With controller-owned EHCI storage, Windows QEMU 10.2.50 ran the
same interactive command on four CPUs from a 64 MiB test disk.
The game returned to Terminal and the guest stayed running. AC97
captured 68,992,734 stereo frames at 44,100 Hz with a peak of 8,192.
The 200 MiB image with the same kernel also booted and recorded
the `audiotest sine` tone. Audio quality, save and load, and reboot
persistence still need separate checks.

## Full installed-tree release, 2026-12-02

On four CPUs, `doom -timedemo demo1` opened `/disk/wads/freedo~1.wad`,
finished 7,117 game ticks and returned to the shell on Windows and WSL.
Windows reported 384,627 real ticks (0.647627 fps). WSL reported 94,860
real ticks (2.625922 fps). Both checkers exited zero.

The original export from the guest build was gone. Windows and WSL each
reconstructed the 200 MiB image from its bootloader, kernel, ISO and
Freedoom WAD. Both images matched the SHA-256 recorded by the guest
release check, `bb64c4c072be3c7887b24b43c8bc97f89452de27f3fdaa64d924839ef66708e2`.
Both runs used private copies. Each source disk still had that digest
after the run. [Build and program checks](FREESTANDING-COMPILER-ENGINE.md#full-installed-tree-release)

## Freedoom 1 timedemo, 2026-11-25

The streaming-kernel 64 MiB disk finished all 7,117 game ticks on native
Windows and WSL, then returned to the shell. Windows reported 48,970 real
ticks, and WSL reported 41,596. Both used image SHA-256
`59e89ef8d10565f5e2dccfe6a76d5c892f68c753a3dcbe32ea9b833d6c5e8193`.

The first WSL replay reported an undefined variable after the command
with the full WAD path. The retry ran `doom -timedemo demo1` and found
`/disk/wads/freedo~1.wad`.
The release checker now uses that shorter command and checks the exact
WAD path, game tick count, and shell return. Ninety host fixture tests
pass on Windows and WSL, including rejection of a wrong WAD, partial
demo, and missing shell return.

## Streaming-kernel release

A later 200 MiB release used disk SHA-256
`3225e46719d673c691039764d3e41cad3510a7ffea943f37f0ca12e52c87f824`.
Its WSL run opened the staged WAD and finished 7,117 game ticks in 24,473
real ticks at 10.18 frames per second. The Windows serial trace records
the same game tick count in 199,855 real ticks at 1.25 frames per second.
Doom returned to the shell on both hosts. The source image kept its
original digest. The private shell, ISO, and Notepad checks passed on
Windows and WSL with the same disk.

## Complete 200 MiB image, 2026-11-24

The 200 MiB image with the checked ISO and Freedoom 1 WAD matched the
guest disk job byte for byte. Its SHA-256 was
`abdba24f148cdbb528a25c240314806dd3c326e2f9430a67b9398d0e7cb39f8a`.
The four-CPU WSL replay mounted the WAD, initialized music, and reached
640-by-400 graphics. The 1,800-second command deadline expired before
Doom reported a completed timedemo. The earlier 64 MiB image completed
the same timedemo in 7,117 game ticks.

The shell and ISO fixture checks on copies of the 200 MiB image passed
on Windows and WSL. The [release replay](FREESTANDING-COMPILER-ENGINE.md#prepare-kernel-requests-in-cupidbuild)
describes the staged-image and Doom checks. The first Windows run typed
`/disk/was/` and returned with an IWAD-open error. The checker now reports
that error immediately and accepts a longer delay between key reports.
With a 1.2-second gap, Windows opened the checked IWAD and started
the demo. Interactive play and audio still need qualification.

## Four-CPU initialization sampling, 2026-10-05

The exact accepted image and matching kernel ELF are copied into a private
fixture and staged with the pinned 28,795,076-byte Phase 1 IWAD, SHA-256
`7323bcc168c5a45ff10749b339960e98314740a734c30d4b9f3337001f9e703d`.
The debugger enumerates every thread-info page and samples all four CPUs at
30-second intervals for 180 seconds after the Doom command. This differs from
the older probe's deadline phase and is retained as a separate observation.

All six samples show game tics and renderer frame count at zero; the screen
buffer is allocated. One CPU repeatedly reaches `DG_Init` through `vfs_mkdir`,
HomeFS flush, reserved FAT replacement and cluster allocation. Other samples
include timer writeback waiting for the big kernel lock and AP idle paths.
Allocation advances between samples. The absent initialization completion
marker does not mean that `DG_Init` was never entered.

The run exits one after 267.090 seconds including startup. It proves neither
a returned draw call nor a rendered gameplay frame. Source image, staged
fixture and matching ELF remain unchanged. The initial probe enumerated only
the first thread-info page; the separate paged retry retains complete CPU
coverage. Both runs and their debugger transcripts remain in
`cupid-doom-initialization-probe-20261005/`.

A controlled extraction of the active allocator measures 2,284,936 reads for
a 317-cluster replacement. Sector scanning reduces this to 9,708 reads with
identical cluster order and both FAT copies. Thirteen native and thirteen
Cupid-built methods pass per host. This supports the isolated FAT improvement
in ADR 0425; it does not yet establish that the full initialization timeout is
fixed. Fresh image, unchanged frame criteria and the existing 1,200-second
timedemo remain required. Input, audio, save/load and reboot persistence stay
open.

The changed FAT source compiles through normal Make on both hosts to identical
65,672-byte objects. Its freshly linked image passes independent source,
artifact, FAT-preservation and strict four-CPU boot checks. Repeating the same
paged 180-second observation reaches graphics setup. The first five samples
remain at zero game tics and frames; the sixth reads five tics and renderer
frame count one, with an active stack in `OPL3_Generate4Ch`. The run still exits
one after 226.224 seconds because no draw-entry/return pair completes within
the window. The source image, staged fixture and exact ELF remain unchanged.
`cupid-fat-doom-initialization-20261005/initialization-independent.json` records
that progress and failed frame boundary without converting it to gameplay
acceptance. The base image is
`3353849bd88f6015a0750498a21e017dc276e9238f306d20c3e63bda58befbaa`;
the private IWAD fixture is
`c6d45d2d49ab583a826c9cdec3a74edb018d975d0b918289a6638975faee11fc`.

The separate full-audio `doom -iwad /disk/wads/freedo~1.wad -timedemo demo1`
replay fails the existing 1,200-second command-completion deadline. It returns
one after 1,290.333 seconds including startup. The serial log reaches graphics
setup and later reports `ehci: could not quiesce async schedule before submit`.
This is a retained error observation, not a diagnosis of the timeout. Source
image, staged fixture and exact kernel remain unchanged. Evidence is
`cupid-fat-doom-initialization-20261005/timedemo/independent.json`, with the real
command, declared 64 MiB TCG cache and complete serial log. It proves no
completed demo, input/audio quality, save/load or reboot-persistence acceptance.

## Absolute Windows staging correction, 2026-10-04

The original drive-colon failure is reproduced by the minimal `C:/a:/b`
parser test. It returns host source `C` instead of `C:/a`, before any FAT
operation. The parser now skips a leading ASCII drive colon when a second
separator follows. With only one separator, existing one-letter source syntax
retains its meaning. A colon later in a guest destination remains guest text;
the FAT writer still owns its filename validation.

Eight regression methods cover forward and backward slashes, drive-relative
and UNC sources, spaces and Unicode, both image/stage CLI entries, legacy
relative and POSIX paths, missing separators and relative guest destinations.
A real Unicode host source passes the public CLI and stages into a compact FAT
image. An independent directory and cluster-chain reader verifies its bytes.
A relative destination is rejected before writing, preserving both image and
source. The complete existing host-build module plus these methods passes all
98 methods on Windows and Linux in 17.608 and 25.589 seconds.

The original absolute Windows IWAD command succeeds against a fresh private
copy of the accepted image in 17.079 seconds. Its entire 209,715,200-byte result
matches the earlier relative-path staged image, SHA-256
`da0e46d6d6ce446728699de7f1e8e85c47768d5a52ff9f0e4fb0bf19c05384cd`.
Source image and IWAD bytes remain unchanged through the replay. Evidence is
`stage-parser-fix-1-independent.json` and both `hostbuild-stage-suite-retry-1-*-closed.json`
records in the private diagnostic directory below. This proves staging behavior;
it does not turn the frame timeout into runtime acceptance.

## Private frame-return diagnostic, 2026-10-04

The accepted `9e566013` source image, with the older installed seed pair, is
copied into a private fixture and staged with the pinned Phase 1 IWAD. A second
copy is the writable guest disk. The source image and staged fixture remain
unchanged through the probe. This is separate from candidate-seed runtime
acceptance.

The probe verifies the linked `DG_DrawFrame` entry bytes against guest memory
and arms a debugger breakpoint there. Its intended frame evidence requires
`GS_LEVEL`, positive game tics and renderer frame count, a non-null
`DG_ScreenBuffer`, the actual call's stack return address, return from the draw
function, and a colored 640-by-400 viewport. `DG_Init` alone cannot pass it.
The debugger uses the [GDB remote protocol](https://sourceware.org/gdb/current/onlinedocs/gdb.html/Packets.html).

The executed retry reaches neither the draw-entry breakpoint nor `DG_Init`
within its explicit 180-second frame observation. It exits one after 247.374
seconds including startup, with no panic. The log records a 1,295,697-byte
`HOMEFS.SYS` rewrite requiring 317 clusters. Allocation advances through
cluster index 200 before the observation ends; no rendered frame is proven.
This locates the last observed progress boundary, not a performance cause.
The existing 1,200-second timedemo requirement is unchanged.

The first staging helper fails before writing because the optional stage CLI
splits an absolute Windows source path at its drive colon. A fresh retry uses
the repository-relative path used by Make and succeeds. The first guest helper
then fails before typing Doom because its XML parser rejects QEMU's undeclared
`xi:include` prefix. A separate namespace-aware retry passes that handshake
and reaches the frame observation above. All original failures remain retained.

Private evidence is under `cupid-doom-frame-return-probe-20261004/`:
`prepared-frame-probe-retry-1.json`, `frame-return-result-retry-1.json`,
`serial-retry-1.log`, `rsp-transcript-retry-1.json`, and the original helper
failures. The linked symbols, verified entry bytes, debugger packets, kernel,
ELF, IWAD and image identities are retained with the exact command. Gameplay
frame acceptance, input, audio quality, save/load and reboot persistence remain
open.

## Current exact-image runtime replay, 2026-09-30

The accepted `ea2f135a` image repeats the pinned Freedoom diagnostic with four
CPUs, `max`, e1000 and the unchanged 1,200-second command deadline. The command
still fails: exit 1 after 1,281.107 seconds including startup. No completion
message or panic is recorded. The original image and private staged source
image remain unchanged. Four active samples record game tics 34, 88, 142 and
197 after the initial startup sample. Some sampled stacks reach OPL generation
through `cup_music_pump`; another reaches frame conversion. These sequential
reads are neither a statistical profile nor proof of a performance cause.

An ignored sustained-note harness links the actual fresh Linux OPL production
object against the verified Cupid-built hosted startup and runtime. Swapping
only that object for GCC i386 `-O0` and `-O2` oracle objects produces identical
176,400-byte PCM output for 44,100 frames. Three alternating measurements have
median native elapsed times of 0.398, 0.068 and 0.026 seconds respectively.
Zero, malformed and excessive frame requests are rejected by each program.
This supports a compiler code-generation investigation. It does not measure
QEMU throughput, Doom's MIDI workload, audible quality or whole-game runtime.
Other bootstrap work runs concurrently, so these figures are diagnostic values.

Evidence is under `build/bootstrap/native-profile-validation-258bb5f3/`:
`doom-runtime-ea2f135a-v1/fixed-summary-v1.json`, its exact-image symbols and
five sample records, and `opl-cost-v2/result.json` with compiler commands,
source/object identities, PCM digests and individual times. The first harness
attempt used an unsupported compiler CLI switch; the corrected invocation uses
`-c`. No production source or vendored OPL implementation is changed by this
measurement. Timedemo completion, interactive gameplay, audio quality,
save/load, reboot persistence and the earlier EHCI ownership failure remain open.

Cupid OS pins the official Freedoom v0.13.0 Phase 1 IWAD and its complete
upstream release archive under `third_party/freedoom/0.13.0/`. The fixture is
opt-in. The normal asset-free image and its recorded hashes do not change.

## Build and inspect the first image

From the repository root:

```sh
python -m unittest tests.test_freedoom_fixture
make WAD_SRCS=third_party/freedoom/0.13.0/freedoom1.wad all
make WAD_SRCS=third_party/freedoom/0.13.0/freedoom1.wad run
```

At the Cupid OS terminal, start Phase 1 explicitly:

```text
doom -iwad /disk/wads/freedo~1.wad
```

The host image writer stages Phase 1 under that FAT16 short name. Running
`doom` without an explicit path also discovers it.

Record the image hash, kernel hash, QEMU version, CPU count, CPU model, NIC,
and serial-log hash. Use a private image copy for tests that write saves or
configuration.

## Startup diagnostic checkpoint

Private pre-correction `16a86f5b` images found the staged IWAD and entered
fullscreen mode, but the `doom -warp 1 1` probe did not observe graphics
initialization within its 180-second observation window. The last setup
progress was HomeFS save-directory creation and the start of its file rewrite;
no gameplay frame was proven.

A fresh, prelaunch-hash-verified image reproduced the delay with only
`mkdir /home/doom`, without entering Doom. The existing GUI smoke helper used
four `max` vCPUs, E1000, and `--timeout 180`. The log showed JIT compilation
of `/bin/mkdir.cc`. HomeFS then started a 1,295,697-byte, 317-cluster rewrite of
`HOMEFS.SYS`; neither durable publication nor JIT completion was observed.
The harness returned `command did not complete (1/1)`, with no
panic or early-QEMU-exit diagnostic. It cleaned up QEMU normally and retained
the private image and logs.

The same `mkdir /home/doom` command passed on September 20 with a private copy
of the asset-free final-manual image, four `max` vCPUs, E1000, and the unchanged
180-second timeout. HomeFS flushed all 1,295,697 bytes and the JIT returned.
The smoke also passed its SMP and post-command survival checks. This retry
followed recovery of host allocation headroom; it does not prove why the
earlier run timed out. Directory creation no longer reproduces the immediate
startup blocker under these conditions. An IWAD-backed gameplay gate remains
open. The [bootstrap log](LOG.md) preserves both failed observations and the
successful retry. Normal images and OS source are unchanged.

A separate final-manual image with the pinned IWAD still fails before proven
gameplay. The command
`doom -iwad /disk/wads/freedo~1.wad -timedemo demo1` reached the 1,295,697-byte
HomeFS rewrite, then panicked with
`ehci: DMA ownership could not be revoked after transfer`. No completed
timedemo or `DG_Init` marker was observed. The root cause remains open; the
asset-free directory-creation pass does not clear this IWAD-backed failure.

The panic is in `ehci_submit_sync` after `ehci_quiesce_async` fails. That
helper can try to stop the asynchronous schedule, then attempts to halt
the controller before releasing DMA-owned storage. The current serial log
does not record the command/status registers at either failure boundary, so
it cannot distinguish a halt-acknowledgement timeout from a remaining
asynchronous-schedule state. Capture those observations in the next focused
diagnostic. Keep the ownership check: returning from this failure could let
a caller release a buffer still owned by the controller.

[ADR 0257](../adr/0257-descend-private-multidimensional-simd-arrays.md)
records an earlier four-CPU failure in the unchanged EHCI cleanup path.
That history predates this publication handoff; it does not establish a
shared root cause with the current IWAD probe.

The first attempt also exposed a host-test input gap: the GUI harness could
not type `~`. It now sends QEMU's shifted grave-accent key and validates a
complete command before sending any key. The full 138-case helper suite
passes, including FAT short-name input and rejection without partial typing.
This repairs the harness, not the guest's EHCI failure.

## Later reproduction and music-producer checkpoint

Three subsequent private probes against the same pinned IWAD image completed
the HomeFS write without reproducing the EHCI panic, but missed their unchanged
300-second timedemo deadline. A separate 1,200-second diagnostic also timed out.
Its log reached `ST_Init`; that marker records entry, not completion. Advancing
lock counters rule out one continuously held lock across the sampled interval,
not every possible stall. The EHCI failure remains unexplained.

A later stack-and-state probe found a separate progress failure. Four samples
over 180 seconds placed the Doom task in `cup_music_pump`, called by the initial
`G_DoPlayDemo` clock query. Music counters advanced while `gametic` stayed zero
and the demo pointer remained thirteen bytes into the lump. The producer
recomputed ring space after each rendered chunk, allowing an active consumer
to keep the call running.

An isolated candidate limits each pump call to the complete chunks that fit
when it starts. Nine actual-producer tests distinguish the change: the original
exceeds the watchdog in two draining-consumer cases; the candidate passes all
nine with host compilers and checked Cupid-built Windows and Linux executables.
The patch preserves prefill, sample order, ring capacity, and the consumer path.
That candidate is now applied to active source. The final integration results
are recorded below.

The candidate's private guest image shows sustained demo progress: four samples
over 180.113 seconds record game tics 37, 90, 143, and 197, with demo offsets
matching thirteen header bytes plus four bytes per tic. The initial clock query
returned. Full timedemo completion still fails at the explicit 1,200-second
deadline; no panic is reported and the source image remains unchanged. This
image is newer than the unfixed reference, so the guest observations are not a
one-change image comparison. The producer regressions provide the controlled
red/green evidence.

The retained patch, nine-case regression, exact-image symbols, samples, logs,
and hashes are under `build/bootstrap/20260920-ehci-doom-diagnosis/`.
`music-pump-fix.patch` and `fixed-summary.json` identify the candidate and guest
evidence; `remaining-performance.md` records the next measurement boundary.
Before changing synthesis or scheduling, measure guest elapsed time, synthesis
work, and underruns separately. These findings do not establish rendered-frame,
input, audio-quality, save/load, or reboot-persistence acceptance.

## Runtime work still open

The release checker opens the pinned IWAD, waits for game graphics and
returns to the shell. It checks keyboard-driven saves and loads through
`/home/doom` across two boots with e1000 and RTL8139. Relative USB and PS/2
input also turns the camera. Smooth AC97 playback and PC-speaker output
during an IWAD-backed session still need checks.


## Current producer integration

The active producer now uses the entry-capacity budget. Its ten-case regression
adds a write-counter publication that crosses UINT32_MAX. The original source
fails the two draining-consumer cases; the fixed source passes all ten.
Promoted-seed PE32 and ELF replays also pass. ADR 0405 records the synchronous
producer decision and preserves the earlier guest evidence and limitations.
Paired kernel, image and user-program builds pass with the current embedded
manual and measured artifact policy. Both four-CPU E1000 disassembly/shell
smokes pass. Independent verification confirms matching images and user
programs and unchanged source images through those private smokes.
The fresh exact-image IWAD timedemo fails the same 1,200-second command deadline.
It exits 1 after 1,268.995 seconds including startup, preserves its staged source
image and reports no panic. Active samples record game tics 48, 114, 182 and
249. The pinned demo has 7,117 commands; these samples prove partial progress
only. `fixed-summary.json` retains the terminal result and evidence identities
under `build/bootstrap/music-integration-d8e2931e/`. Timedemo completion,
interactive gameplay, audio quality and the earlier EHCI failure remain open.
