# Doom runtime

Run `doom` from Terminal. Build-time WADs live in `/disk/wads`.
User WADs, configuration and saved games live under `/home/doom`.
Use `doom -iwad /home/doom/doom2.wad` to select a particular file.
Use `doom -nomouse` to disable mouse input.

The FAT16 view exposes 8.3 filenames. The included Freedoom WAD appears
as `/disk/wads/freedo~1.wad` when staged. Use `ls /disk/wads` before
passing a path to Doom. WADs remain on FAT16 to avoid importing large
files into the HomeFS working tree.

## Check a release

From the checkout, run the release checker on an image that contains
the staged ISO and Freedoom WAD. It boots a private copy.

```sh
PYTHONPATH=. python3 bootstrap/guest/check_guest_release_runtime.py build/seed/cupidos.img --doom-interactive
```

Use `--doom-only` for the timedemo or `--doom-save` for a save and reload
across two boots. `--capture-ac97` takes a WAV path when checking an
interactive run or timedemo. See [Getting Started](Getting-Started)
for QEMU audio setup and [Filesystem](Filesystem) for disk paths.
