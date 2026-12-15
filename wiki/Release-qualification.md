# December 2026 bootstrap qualification

The build inputs come from [47094c9a](https://github.com/cupidthecat/cupid-os/commit/47094c9a1d2ba3d05889c11692cc093efafb1f16).
The [native Ubuntu run](https://github.com/cupidthecat/cupid-os/actions/runs/49421416396)
adds the workflow to that checkout. The release build inputs are the same.
These results apply to the bootstrap branch at that revision.

## Hosts

| Host | Environment |
| --- | --- |
| Native Windows | Windows 10 build 19045, GNU Make 4.4.1, Python 3.14.3, QEMU 10.2.50 |
| WSL | Ubuntu 26.04.1, WSL2 kernel 6.18.58.1, GNU Make 4.4.1, Python 3.14.4, QEMU 10.2.1 |
| Native Linux | Ubuntu 24.04.5 on GitHub Actions, kernel 7.0.0-1018-aws, GNU Make 4.3, Python 3.12.3, QEMU 8.2.2 |

Run the commands in [Release checks](Release-checks). All three builds
stage the checked Freedoom 0.13.0 WAD and use the 200 MiB release disk
for runtime checks. The checks that change files use private copies.
The 384 MiB work disk contains the project sources and build worker.

## Results

| Check | Native Windows | WSL | Native Ubuntu |
| --- | --- | --- | --- |
| Hosted stages three and four | 116 objects and six tools matched | 106 objects and six tools matched | 106 objects and six tools matched |
| Release and work disk | Both published | Both published | Both published |
| Artifact sizes, build audit and project layout | 16 exact sizes, 154 graph tests, audit and layout passed | 16 exact sizes, 154 graph tests, audit and layout passed | Artifact sizes, audit and layout passed |
| Terminal, installed commands and ISO | Passed on retry | All 65 installed commands and 22 fixture bytes checked | Passed |
| Notepad | Saved and read all 13 bytes on retry | Saved and read all 13 bytes | Passed |
| Linked user programs | All three ran | All three ran | All three ran |
| Interactive Freedoom and AC97 | Returned to Terminal and captured stereo PCM | Returned to Terminal and captured stereo PCM | Passed |
| Freedoom timedemo | 7,117 game ticks in 4,226 real ticks | 7,117 game ticks in 5,356 real ticks | 7,117 game ticks in 2,432 real ticks |

WSL also passed 108 release-harness tests and 41 artifact and baseline
tests. Windows passed the same 108 release-harness tests. The WSL
interactive run recorded 3,631,790 stereo frames at 44,100 Hz. The
sample contained 168,542 nonzero frames and the longest silent interval
between active frames lasted 1.902 seconds. Windows captured 3,242,379
frames and Ubuntu captured 2,976,579 frames at the same rate. These
checks establish AC97 output. Smooth playback needs its own check.

## Disk identities

Windows and WSL matched all 480 compared products, including both
kernel links, the flat kernel, the bootloader and the ISO. All three hosts
produced identical release and work disks. Hashes use SHA-256.

| File | All three hosts |
| --- | --- |
| Freedoom WAD | `7323bcc168c5a45ff10749b339960e98314740a734c30d4b9f3337001f9e703d` |
| 200 MiB release | `c43603b69e321e1152414702031199ffb3f45a1e5f960970e58aae9d620d2550` |
| 384 MiB work disk | `e8b7daf87107f16af32e44a8a657198ef91c99a56660fd2e7ecd10c710e322e1` |
| Flat kernel | `3a5a058eb9e56132d0b6b79e6a1c092253bacc327db7c11644da442b6aa685ac` |

## Reruns

- The Windows hosted bootstrap rejected four workers. The retry passed
  with `CUPID_BOOTSTRAP_JOBS=2`, the default for the native Windows target.
- Running the build-graph unit tests at the checkout root looked for
  files under the staged names. All 154 passed from `build/seed` on both
  Windows and WSL.
- The WSL corpus check looked for a checkout-local boot sector and
  kernel. It booted on retry with `--production-root build/seed`.
  [PR #62](https://github.com/cupidthecat/cupid-os/pull/62) fixes the
  default and tests it with a real disk and FAT16 readback.

- The first Windows Terminal and Notepad attempts opened the release
  while the publisher still held its file handle. The reruns use a
  private copy of the verified image.
- Copying the checked release into the linked-program smoke test saved
  a repeated kernel build. WSL and native Windows ran all three programs
  on their private copies.

The three-host qualification for [issue #42](https://github.com/cupidthecat/cupid-os/issues/42)
passed. A separate full rebuild inside the WSL guest is still running
under software emulation. The [bootstrap test record](Verification-notes)
links to the earlier completed guest replay.
