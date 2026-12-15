# Check a release

Choose a check that exercises the change. Keep the first failing
command, the input files, the selected seed and the serial log. A
report from a previous release can help explain the intended behavior,
but it cannot certify a new build.

## Start with the production graph

Run from the checkout on Linux or WSL with Python 3.10 or newer, GNU
Make and support for i386 executables. Use a separate checkout for
each simultaneous build. The [Windows commands](Host-Builds) use the
PE32 tools.

```sh
make verify-bootstrap-seed
make all
make check-bootstrap-audit
make -C build/seed verify-artifact-sizes
python3 bootstrap/guest/check_guest_source_plan.py --check-project-layout
```

The audit checks the recipes and their inputs. The layout check compares
the guest's installation groups, compiler profiles, source roles and
link order with the production recipes. Size limits catch growth.
A byte comparison catches a changed product of the same size.

| If you changed | Also check |
| --- | --- |
| A parser, instruction or diagnostic | A working example and a nearby invalid case. Keep a previous output and check that a failed operation preserves it. |
| The compiler or calling convention | Compile the real caller and callee, inspect their objects and run the call in the guest. Include an indirect call if applicable. |
| A command or demo | Run the shell corpus. Exercise both in-memory execution and a saved ELF. |
| Boot code or a linker script | Inspect the boot map, both links and the flat image. Boot a private copy on four CPUs. |
| Disk publication | Read back the filesystem, compare the expected assets and boot a stopped copy. Test a failed replacement with an existing destination. |
| SDK generation | Compare stages three and four on the same platform. Check that both hosts recorded the intended source inventory. |

## Qualify the same release on three hosts

The [December 2026 qualification](Release-qualification) records hosts,
image hashes and the checks that passed.

Use one source revision for native Linux, WSL and native Windows. The
repository includes the exact Freedoom WAD used by the runtime tests.
Fetch the Git LFS objects before building.

```sh
make -j4 all WAD_SRCS=third_party/freedoom/0.13.0/freedoom1.wad
make bootstrap-from-seed
```

Run `make bootstrap-windows-from-seed` on native Windows. The hosted
rebuild compares the tools from stages three and four. The OS build
writes the 200 MiB release to `build/seed/cupidos.img` and the editable
disk to `cupidos.img`. Record SHA-256 for both before booting either one
and use a private copy for checks that stage files.

On Linux or WSL, set `PYTHONPATH=.` and run these from the checkout. On
Windows PowerShell, set `$env:PYTHONPATH = '.'` and use `python`.

```sh
python3 bootstrap/guest/check_guest_release_runtime.py build/seed/cupidos.img --programs-only --key-pause 1.8
python3 bootstrap/guest/check_guest_release_runtime.py build/seed/cupidos.img --notepad-only --key-pause 1.8
python3 bootstrap/guest/check_guest_release_runtime.py build/seed/cupidos.img --doom-interactive --capture-ac97 build/doom.wav --key-pause 1.8
python3 bootstrap/guest/check_guest_release_runtime.py build/seed/cupidos.img --doom-only --key-pause 1.8 --timeout 14400
```

The Notepad test reads the saved bytes from HomeFS. The interactive
check sends keys and verifies that Doom returns to Terminal. The PCM
capture confirms AC97 output. Check for dropouts separately. The
timedemo checks that all 7,117 game ticks finish.

## Add a manual without losing it on the work disk

1. Write `cupidos-txt/NNNAME.CTXT` and link it from `00INDEX.CTXT`.
   Stage the new file before generating the tracked source inventory.
2. Add its object to `bootstrap/cupiddis-production-inputs.txt` in the
   same sorted order as Make. Update the document count in the build
   audit and check the expected transform counts in the graph tests.
3. Run the following from the checkout and review the generated changes.

```sh
python3 bootstrap/guest/check_guest_source_plan.py --write-checkout-inventory
make seed-tree
python3 bootstrap/guest/check_guest_source_plan.py --write-project-layout
make bootstrap-audit
make check-bootstrap-audit
```

The source inventory should gain a file. The layout should gain both a
docs entry and a wrap-text entry. Check the generated install table in
`build/seed/kernel/util/docs_programs_gen.cc` after building. Open the
installed page under `/docs` in Notepad and press F2 to check the source.
A host file can exist without reaching the running image.

The linked kernel embeds the manuals. If the size check stops the
release, inspect the changed objects and compare the generated table.
Record the verified byte counts for both links and the flat kernel in
`bootstrap/artifact-size-policy.json`, then rerun the check. A manual
edit should leave the boot sectors and all checked seed sizes alone.

## Run guest checks

Run from the checkout after a full build. These checks need QEMU. The
release test expects the ISO and Freedoom assets. The shell test compiles
embedded programs and exercises selected demos in a four-CPU guest.

```sh
PYTHONPATH=. python3 bootstrap/guest/check_guest_release_runtime.py build/seed/cupidos.img --notepad-only
PYTHONPATH=. python3 bootstrap/guest/check_guest_cupid_corpus.py
```

The corpus check uses the boot sector and kernel from `build/seed` when
run from the checkout.

For a full replay, use fresh, matching images with no guest edits and
an unused work directory. Allow several hours.

```sh
PYTHONPATH=. python3 bootstrap/guest/check_guest_checkout.py \
  --fixed-point cupidos.img --reference-release build/seed/cupidos.img \
  --work-directory build/replay --timeout 43200
```

The checker rebuilds the guest tools first and compares CupidBuild with
the installed worker. It then uses that worker for the release and next
work disk, compares the images and boots the new disk to run the user
project. A mismatch in the first tool is a reason to inspect the tool
inputs before debugging filesystem bytes.

See [Build performance](Build-performance) for repeat builds and
[Work disks](Work-disks) to export an edited image.
