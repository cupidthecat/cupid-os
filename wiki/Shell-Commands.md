# Shell Commands

Cupid OS runs built-ins and programs from `/bin` and `/home/bin`.
Press Tab to complete a command or path. Use the arrow keys to recall a command.
Each line holds up to 255 bytes. A longer line cancels the command,
including any pending CupidC block. Use a source file for longer input.

In `src/kernel/lang/shell`, `shell.cc` handles terminal input and JIT sessions.
`shell_dispatch.cc` searches for programs and redirects output.
`shell_builtins.cc` lists the built-ins and implements their handlers.

Commands marked with _(CupidC)_ are programs in `/bin/` that are JIT-compiled when invoked. See [User Programs](User-Programs) for authoring instructions.

---

## Command Reference

### System Commands

| Command | Usage | Description |
|---------|-------|-------------|
| `help` | `help` | List all available commands _(CupidC)_ |
| `clear` | `clear` | Clear the screen _(CupidC)_ |
| `echo` | `echo <text>` | Print text to the terminal _(CupidC)_ |
| `echo` | `echo -c <color> <text>` | Print colored text (auto-resets) |
| `time` | `time` | Show system uptime _(CupidC)_ |
| `reboot` | `reboot` | Reboot the machine _(CupidC)_ |
| `history` | `history` | Show the last 16 commands entered _(CupidC)_ |
| `sysinfo` | `sysinfo` | Show uptime, CPU frequency, timer frequency, and memory usage _(CupidC)_ |
| `date` | `date [+epoch\|+short]` | Show current date and time from the RTC _(CupidC)_ |
| `cupidfetch` | `cupidfetch` | Show system info with ASCII art (includes date/time) |
| `godspeak` | `godspeak` | Print one random word from `/god/Vocab.DD` in GodSpeak format _(CupidC)_ |
| `godsong` | `godsong [seed]` | Play a TempleOS-inspired randomized PC speaker melody _(CupidC)_ |
| `fontswitch` | `fontswitch` | GUI font picker for bundled/user TTF faces and bitmap fallback _(CupidC)_ |

### Networking, Remote Shells, and Browser

| Command | Usage | Description |
|---------|-------|-------------|
| `ifconfig` | `ifconfig` | Show primary NIC address, gateway, DNS, MAC, link, and counters _(CupidC)_ |
| `arp` | `arp` | Show ARP cache _(CupidC)_ |
| `ping` | `ping <host-or-ip>` | ICMP echo test _(CupidC)_ |
| `resolve` | `resolve <host>` | DNS A-record lookup _(CupidC)_ |
| `netstat` | `netstat` | Show socket table state _(CupidC)_ |
| `curl` | `curl [opts] <url>` | HTTP/HTTPS client with GET/POST, headers, output files, and redirects _(CupidC)_ |
| `wget` | `wget [opts] <url>` | HTTP/HTTPS downloader with auto-named or `-O` output _(CupidC)_ |
| `browser` | `browser [url]` | Graphical HTTP/HTTPS browser with HTML/CSS layout and forms _(CupidC)_ |
| `ssh` | `ssh [opts] user@host [command]` | SSH-2 client with host-key verification, password auth, PTY shell, and remote exec _(CupidC)_ |
| `telnet` | `telnet <host> [port]` | Telnet client with option negotiation, TTYPE, NAWS, and Ctrl-] local prompt _(CupidC)_ |
| `sshd` | `sshd [start\|stop\|status\|passwd]` | Start/manage the in-kernel SSH server on guest port 22 |

### Filesystem Commands (VFS)

| Command | Usage | Description |
|---------|-------|-------------|
| `cd` | `cd [path]` | Change current working directory (supports `.` and `..`) _(CupidC)_ |
| `pwd` | `pwd` | Print current working directory _(CupidC)_ |
| `ls` | `ls [path]` | List files in the current directory or given path _(CupidC)_ |
| `cat` | `cat <file>` | Display file contents (relative to CWD or absolute) _(CupidC)_ |
| `head` | `head [-n N] <file>` | Print the first lines of a file _(CupidC)_ |
| `tail` | `tail [-n N] <file>` | Print the last lines of a file _(CupidC)_ |
| `wc` | `wc <file>` | Count lines, words, and bytes _(CupidC)_ |
| `sort` | `sort <file>` | Sort file lines _(CupidC)_ |
| `cp` | `cp <source> <dest>` | Copy files _(CupidC)_ |
| `mount` | `mount` | Show all mounted filesystems _(CupidC)_ |
| `mkdir` | `mkdir <dir...>` | Create directories _(CupidC)_ |
| `rmdir` | `rmdir <dir...>` | Remove empty directories _(CupidC)_ |
| `rm` | `rm <file...>` | Remove files _(CupidC)_ |
| `touch` | `touch <file...>` | Create empty files _(CupidC)_ |
| `find` | `find [path] [name]` | Find files/directories recursively _(CupidC)_ |
| `grep` | `grep <pattern> <path...>` | Search file contents _(CupidC)_ |
| `mv` | `mv <source> <dest>` | Move/rename a file _(CupidC)_ |
| `exec` | `exec <path>` | Load and run a CUPD executable |

### Legacy Disk Commands

| Command | Usage | Description |
|---------|-------|-------------|
| `sync` | `sync` | Flush the block cache to disk _(CupidC)_ |
| `cachestats` | `cachestats` | Show block cache hit/miss statistics _(CupidC)_ |

### Editor & Scripting

| Command | Usage | Description |
|---------|-------|-------------|
| `ed` | `ed [filename]` | Launch the ed line editor - CupidC program ([details](Ed-Editor)) |
| `ctxt` | `ctxt <file.ctxt>` | Render/inspect CupidDoc `.ctxt` files _(CupidC)_ |
| `cupid` | `cupid <script.cup> [args...]` | Run a CupidScript file |

Scripts can also be run as:
- `./script.cup [args]` - prefix with `./`
- `script.cup [args]` - just type the `.cup` filename

### Color Commands

| Command | Usage | Description |
|---------|-------|-------------|
| `setcolor` | `setcolor <fg> [bg]` | Set terminal foreground (and optional background) color _(CupidC)_ |
| `resetcolor` | `resetcolor` | Reset colors to defaults (light gray on black) _(CupidC)_ |
| `printc` | `printc <fg> <text>` | Print text in a specific color (auto-resets) _(CupidC)_ |

Color values: 0=Black, 1=Blue, 2=Green, 3=Cyan, 4=Red, 5=Magenta, 6=Brown, 7=Light Gray, 8=Dark Gray, 9=Light Blue, 10=Light Green, 11=Light Cyan, 12=Light Red, 13=Light Magenta, 14=Yellow, 15=White

### Job Control Commands (CupidScript Builtins)

| Command | Usage | Description |
|---------|-------|-------------|
| `jobs` | `jobs [-l]` | List background jobs (with `-l` to show PIDs) |
| `declare` | `declare -A <name>` | Create an associative array |

### Process Commands

| Command | Usage | Description |
|---------|-------|-------------|
| `ps` | `ps` | List all processes with PID, state, and name _(CupidC)_ |
| `kill` | `kill <pid>` | Terminate a process by PID (cannot kill PID 1) _(CupidC)_ |
| `spawn` | `spawn [n]` | Create 1-16 test counting processes _(CupidC)_ |
| `yield` | `yield` | Voluntarily yield CPU to the next process _(CupidC)_ |

### Debug Commands

`dis FILE` lists an ELF binary or compiles a `.cc` source listing. Saved raw
images require an explicit mode and origin, or the map written by CupidASM:

```text
dis --raw --mode 16 --base 0x7c00 boot.bin
dis --raw --range-map boot.map --require-known boot.bin
```

The map supplies the origin and code16, code32, or data boundaries. Both
`cupid.raw-map.v1` and `v2` are accepted. Its recorded size must match the
image. `--require-known` rejects unknown, invalid, or truncated code before
printing a listing; declared data remains `db` rows. Paths resolve against
the current directory and use unquoted tokens. Mode/base options and a map
cannot be combined. `exec -d FILE` keeps its ELF or `.cc` form.

| Command | Usage | Description |
|---------|-------|-------------|
| `memdump` | `memdump <hex_addr> [length]` | Hex + ASCII dump of memory (default 64 bytes, max 512) _(CupidC)_ |
| `memstats` | `memstats` | Show heap and physical memory statistics _(CupidC)_ |
| `memleak` | `memleak [seconds]` | Detect allocations older than threshold (default 60s) _(CupidC)_ |
| `memcheck` | `memcheck` | Walk all heap blocks and verify canary integrity _(CupidC)_ |
| `stacktrace` | `stacktrace` | Print current call stack (EBP frame chain) _(CupidC)_ |
| `registers` | `registers` | Dump all general-purpose CPU registers + EFLAGS _(CupidC)_ |
| `loglevel` | `loglevel [level]` | Get/set serial log level (`debug`/`info`/`warn`/`error`/`panic`) _(CupidC)_ |
| `logdump` | `logdump` | Print the in-memory circular log buffer _(CupidC)_ |
| `crashtest` | `crashtest <type>` | Test crash handling (see below) _(CupidC)_ |

### Crash Test Types

| Type | What it does |
|------|-------------|
| `panic` | Trigger a kernel panic with a test message |
| `nullptr` | Dereference a NULL pointer (page fault) |
| `divzero` | Divide by zero (exception) |
| `assert` | Trigger an assertion failure |
| `overflow` | Overflow a heap buffer (detected on free by canary check) |
| `stackoverflow` | Allocate 64KB on stack (page fault) |

### Date & Time Commands

The `date` command reads the hardware Real-Time Clock (RTC) and displays the current date and time.

| Usage | Output |
|-------|--------|
| `date` | Full format: `Friday, February 6, 2026  6:51:58 PM` |
| `date +short` | Short format: `Feb 6  6:51 PM` |
| `date +epoch` | Seconds since Unix epoch (Jan 1, 1970): `1770393118` |

The `date` command is also available as a CupidScript built-in, so `$(date +epoch)` works for command substitution in scripts.

---

## Shell Features

### Terminal Colors

The terminal supports ANSI escape sequences for colored output. Colors work in both CupidScript scripts and interactive shell:

```bash
# Using built-in commands
setcolor 2            # Green text
echo "Success!"
resetcolor

# Colored echo
echo -c 4 "Error: something went wrong"

# Print with auto-reset
printc 14 "Warning: disk nearly full"
```

### Redirect output

Use `>` to replace a file and `>>` to append. The shell captures output
from built-ins and JIT programs in the current process. A program started
by `exec` has its own process.

```sh
echo nop > /nop.asm
echo ret >> /nop.asm
as -f bin --map /nop.map -o /nop.bin /nop.asm
dis --raw --range-map /nop.map --require-known /nop.bin
```

CupidDis should list `90  nop` followed by `C3  ret`.

### CupidScript pipes and redirection

```sh
cat file.txt | grep error
# Redirect input from file
sort < unsorted.txt

# Redirect stderr
command 2> errors.log
command 2>&1            # Merge stderr into stdout
```

### Command Substitution

```bash
# Capture command output
FILES=$(ls /home)
echo "Files: $FILES"

# Backtick syntax
COUNT=`wc -l file.txt`
```

### Background Jobs

```bash
long_task &             # Run in background
echo "PID: $!"          # Last background PID
jobs                    # List background jobs
jobs -l                 # List with PIDs
```

### Tab Completion
- Press Tab after a partial command name to complete built-ins and discovered commands from `/bin` and `/home/bin`.
- Press Tab after a path prefix to complete files and directories relative to the current directory or an absolute path.
- Directory prefixes such as `cupidasm /demos/` list matching entries and keep the editable prefix intact.
- When several entries match, the shell lists them without consuming the current command line.

### Command History
- **Up arrow** - Previous command
- **Down arrow** - Next command (or clear line)
- Up to 16 commands stored

### Input Editing
- **Backspace** - Delete last character
- Characters are echoed as typed

### F7 GodSpeak Hotkey
- **F7 in Terminal/shell** - Runs `godspeak` (standalone CupidC program)
- **F7 in CupidC Notepad** - Inserts GodSpeak text at cursor (prefix once, then additional words on repeated F7)
- Data source: `/god/Vocab.DD`

### Prompt

The shell prompt is also a TempleOS-style CupidC REPL. It shows the current
working directory and, after a successful REPL evaluation, prints the last
execution time and `ans` before the next prompt. The reference behavior comes
from TempleOS's `ExeCmdLine()`, `LexStmt2Bin()`, and `CmdLinePmt()`.

```
/home> _
```

Example:

```
/home> 3 + 4;
0.000s ans=0x00000007=7
/home> ans;
0.000s ans=0x00000007=7
```

Navigate with `cd` to change the prompt:

```
/home> cd /dev
/dev> cd /
/> _
```

REPL notes:

- CupidC is tried before normal command dispatch.
- End REPL statements with semicolons for HolyC-style behavior.
- Zero-argument REPL-defined functions can be called as `Foo;`, matching the
  TempleOS command line convention.
- Multi-line blocks use a continuation prompt:

```
/home> U32 Add(U32 a, U32 b) {
..>   return a + b;
..> }
```

- Reset persistent REPL state with `reset`.
- Forward-call patches remain in the long-lived REPL compiler state, so a later
  function definition can satisfy earlier REPL-defined callers.

---

## Examples

```bash
# System info
> sysinfo
> time

# Terminal colors
> setcolor 2
> echo "This text is green!"
> resetcolor
> echo -c 4 "This is red"
> printc 14 "This is yellow"

# Navigate the VFS
/> cd /home
/home> ls
HELLO   .TXT    1234
SCRIPT  .CUP     256
/home> cat HELLO.TXT
Hello from CupidOS disk!
/home> cd /dev
/dev> ls
null
zero
random
serial

# Show mount points
> mount
Mounted filesystems:
  /       ramfs
  /dev    devfs
  /home   fat16

# Create and write files
> ed /tmp/test/hello.txt
> cat /tmp/test/hello.txt

# Legacy disk access
> lsdisk
> catdisk README.TXT

# Create and run a script
> ed hello.cup
a
echo "Hello from CupidScript!"
.
w
q
> cupid hello.cup

# Process management
> ps
> spawn 3
> ps
> kill 4

# Debugging
> memstats
> memcheck
> memdump 0xB8000 32
> loglevel debug
> logdump
```

---

## See Also

- [CupidScript](CupidScript) - Scripting language reference
- [Ed Editor](Ed-Editor) - Editor usage guide
- [Debugging](Debugging) - In-depth debugging guide
