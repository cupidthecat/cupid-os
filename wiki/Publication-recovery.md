# Recover a failed publication

When a build stops, keep the first error, the output directory and the
job request together. Identify the producer and the destination before
retrying. A command may be part of a larger plan with several outputs.

## Follow one file

Suppose a compiler reads a header and produces a kernel object.

1. CupidBuild records the tool set, source, relevant headers and output
   location. The compiler reads the captured inputs.
2. The compiler writes a candidate under the expected logical identity.
   The checker examines the artifact, including its format.
3. The publisher checks that the source names and files still match
   the capture. It also checks the output and the directory it will
   write into. A same-name replacement can be a different file.
4. The publisher installs the candidate under a lock. When a replacement
   needs a backup, recovery retains enough information to restore the
   old result or finish cleanup.

If an editor saves the header by renaming a new file over the old
one, the compiler might have seen perfectly good bytes. The job still
has to establish that those bytes belong to the requested build.
Finish saving the input and run that job again.

## Interpret the first failure

| Symptom | Check | Next step |
| --- | --- | --- |
| Manifest or release mismatch | Host, manifest, release and all six tool hashes | Restore the matching set. Run `make verify-bootstrap-seed`. |
| Missing include in a checked compile | Logical root, forced headers and profile | Compare the captured inputs with the production rule. Fix the source path or declared dependency. |
| File changed or directory changed | Edits, new optional files, renamed parents and output aliases | Stop competing writers. Check the paths from the original request before retrying. |
| Output busy | Other builds, an open VM or a process holding the destination | Let the owner close it. Use a separate checkout for concurrent jobs. |
| Invalid object or image | The candidate's sections, symbols, relocations and entry | Inspect the earliest bad product with [CupidDis](CupidDis). Keep the last bootable disk. |
| Recovery failed | Marker, private paths, backups and current destination | Preserve all of them. Resolve the reported filesystem error before another attempt. |
| Guest plan stopped | The first serial error and the last completed step | Correct the job and run the plan again. Earlier products can still be present. |

## Cases where the output has several parts

**Assembly with a map.** A raw file and its range map describe one
assembly. The hosted writer records pending replacements for both
members. A matching committed record lets it finish cleanup. During
recovery it checks the pair before deciding which version to keep.
See [Checking machine code](Checking-machine-code).

**Hosted SDK.** A candidate directory holds many files. Keep its stage
ID, source inventory and request records. If WSL verified the candidate
on a Windows drive but installation stopped, use the native
[install command](Host-Builds#build-and-test-the-sdk) for that stage.
A new generation run needs its own fresh output directory.

**Guest checkout.** A completed archive and a completed work disk are
different milestones. Check for a successful archive write before the
publish job. Shut down before exporting, and boot a copy of the export.
[Work disks](Work-disks) lists the expected paths.

## What the earlier experiments established

The disk prototypes tested large files, retained handles and rollback
on synthetic or private outputs. Some used a different path adapter or
a different producer from the checked seed. A successful prototype
only establishes the behavior of the path it exercised. Use the
[production recipes](CupidBuild) to identify the command your build ran.
The [disk design notes](Disk-publication) explain the file, path and
directory checks separately.
