# Ed line editor

Open a source file from Terminal with `ed /home/project/src/user/examples/hello.cc`. Ed prints the number of bytes read. Type `1,$n` to see the file with line numbers, `/main/p` to find the entry point, and `s/hello/world/` to change the first match on that line. Type `u` to undo the change or `wq` to save and quit.

To create a file, start `ed` with no arguments. The following commands write a one-line file in HomeFS. The dot on its own line ends text entry.

```text
a
Hello, Cupid OS!
.
wq /home/hello.txt
```

## Addresses

A number selects a line. `.` selects the current line and `$` selects the last. Use `+` or `-` to move one line, or supply a distance such as `+3`. A range such as `2,5` includes both ends. `%` selects the whole file. Use `kx` to mark a line and `'x` to return to it.

Search forward with `/pattern/` or backward with `?pattern?`. Patterns support literal characters, the anchors `^` and `$`, the wildcard `.`, and repetition with `*`.

## Commands

| Command | Action |
| --- | --- |
| `p`, `n`, `l` | Print the selected lines, add line numbers or show escape characters. |
| `=` | Print the last line number. Give an address to print that number instead. |
| `a`, `i`, `c` | Append after a line, insert before it or replace the selected lines. End input with a single dot. |
| `d`, `j` | Delete the selected lines or join them. |
| `m addr`, `t addr` | Move or copy the selected lines after the destination. |
| `s/old/new/` | Replace the first match on each selected line. Add `g` for every match and `p` to print the result. |
| `g/pattern/cmd`, `v/pattern/cmd` | Run a command on matching or nonmatching lines. For example, `g/TODO/p` prints outstanding items. |
| `u` | Undo the last change. |
| `f [file]` | Show or set the current filename. |
| `r file` | Read a file after the last line, or after the given address. |
| `e file`, `E file` | Open another file. Uppercase `E` discards unsaved edits immediately. |
| `w [file]`, `W [file]` | Write or append the selected lines. The default range is the whole file. |
| `wq [file]` | Write and quit. A failed write leaves the editor open. |
| `q`, `Q` | Quit. Uppercase `Q` discards unsaved edits immediately. |
| `h`, `H` | Show the last error or toggle verbose errors. |

## Saving source

Ed preserves CRLF and LF line endings and a missing final newline. On HomeFS it writes a temporary file, then renames it over the destination. If the destination is busy or the disk fills during that write, the previous file remains available.

The document and its lines grow with available memory. Ed keeps one undo step and 26 marks. Commands allow 511 bytes. Search patterns, replacements and filenames allow 255 bytes each. Lines entered in append mode may be longer.

See the [shell command reference](Shell-Commands) and [filesystem guide](Filesystem).
