# Installed /bin inventory

This lists every file the kernel installed under `/bin` before issue #38.
The paths in the first column are the names in the old image.

**Table** means CupidObj generates the installation code and the kernel
copies the embedded file during boot. **Boot** means kernel startup used
to create a description file. The destination for each description names
the feature that already handled the command.

| Old path | Purpose | Producer | Destination |
| --- | --- | --- | --- |
| `/bin/audiotest.cc` | Exercise AC97 playback | Table | `/bin/audiotest.cc` |
| `/bin/auto.cc` | Complete a word from the vocabulary file | Table | `/bin/auto.cc` |
| `/bin/bgstudio.cc` | Preview and apply desktop backgrounds | Table | `/bin/bgstudio.cc` |
| `/bin/bible.cc` | Print a random verse | Table | `/bin/bible.cc` |
| `/bin/bmptest.cc` | Check a BMP round trip | Table | `/demos/graphics/bmptest.cc` |
| `/bin/browser.cc` | Launch the browser from the shell | Table | `/bin/browser.cc` |
| `/bin/browser/css.cc` | Parse CSS rules and font declarations | Table | `/lib/cupidc/browser/css.cc` |
| `/bin/browser/dom.cc` | Store document nodes and decode HTML entities | Table | `/lib/cupidc/browser/dom.cc` |
| `/bin/browser/font_face.cc` | Match web fonts to text | Table | `/lib/cupidc/browser/font_face.cc` |
| `/bin/browser/image.cc` | Load document and background images | Table | `/lib/cupidc/browser/image.cc` |
| `/bin/browser/input.cc` | Route keyboard and pointer input in the browser | Table | `/lib/cupidc/browser/input.cc` |
| `/bin/browser/js_dom.cc` | Expose document objects to JavaScript | Table | `/lib/cupidc/browser/js_dom.cc` |
| `/bin/browser/js_interp.cc` | Evaluate JavaScript syntax trees | Table | `/lib/cupidc/browser/js_interp.cc` |
| `/bin/browser/js_lex.cc` | Tokenize JavaScript source | Table | `/lib/cupidc/browser/js_lex.cc` |
| `/bin/browser/js_parse.cc` | Parse and schedule page scripts | Table | `/lib/cupidc/browser/js_parse.cc` |
| `/bin/browser/js_selftest.cc` | Run the JavaScript checks for browser --selftest | Table | `/lib/cupidc/browser/js_selftest.cc` |
| `/bin/browser/js_values.cc` | Convert and compare JavaScript values | Table | `/lib/cupidc/browser/js_values.cc` |
| `/bin/browser/layout.cc` | Compute browser layout | Table | `/lib/cupidc/browser/layout.cc` |
| `/bin/browser/main.cc` | Run the browser window | Table | `/lib/cupidc/browser/main.cc` |
| `/bin/browser/nav.cc` | Navigate between web pages | Table | `/lib/cupidc/browser/nav.cc` |
| `/bin/browser/net.cc` | Fetch page resources over HTTP | Table | `/lib/cupidc/browser/net.cc` |
| `/bin/browser/paint.cc` | Paint the browser view | Table | `/lib/cupidc/browser/paint.cc` |
| `/bin/browser/parser.cc` | Parse HTML into document nodes | Table | `/lib/cupidc/browser/parser.cc` |
| `/bin/browser/render_tree.cc` | Build a render tree from styled nodes | Table | `/lib/cupidc/browser/render_tree.cc` |
| `/bin/browser/style.cc` | Initialize browser styles and parse CSS values | Table | `/lib/cupidc/browser/style.cc` |
| `/bin/browser/style_cascade.cc` | Match CSS selectors and resolve the cascade | Table | `/lib/cupidc/browser/style_cascade.cc` |
| `/bin/browser/style_properties.cc` | Apply CSS declarations to computed styles | Table | `/lib/cupidc/browser/style_properties.cc` |
| `/bin/browser/url.cc` | Parse and resolve browser URLs | Table | `/lib/cupidc/browser/url.cc` |
| `/bin/browser/url_hash.cc` | Derive font cache paths from URLs | Table | `/lib/cupidc/browser/url_hash.cc` |
| `/bin/browser/util.cc` | Build strings for browser modules | Table | `/lib/cupidc/browser/util.cc` |
| `/bin/browser/woff.cc` | Unpack WOFF1 web fonts | Table | `/lib/cupidc/browser/woff.cc` |
| `/bin/browser/woff2.cc` | Decline unsupported WOFF2 font data | Table | `/lib/cupidc/browser/woff2.cc` |
| `/bin/cachestats.cc` | Display block cache statistics | Table | `/bin/cachestats.cc` |
| `/bin/cat.cc` | Print a file on the terminal | Table | `/bin/cat.cc` |
| `/bin/cd.cc` | Change the shell working directory | Table | `/bin/cd.cc` |
| `/bin/clear.cc` | Clear the terminal display | Table | `/bin/clear.cc` |
| `/bin/cp.cc` | Copy a file through the VFS | Table | `/bin/cp.cc` |
| `/bin/crashtest.cc` | Trigger a selected kernel fault for testing | Table | `/bin/crashtest.cc` |
| `/bin/ctxt.cc` | Parse and interact with formatted text | Table | `/lib/cupidc/notepad/ctxt.cc` |
| `/bin/cupid` | Describe the CupidScript interpreter | Boot | Shell builtin `cupid` |
| `/bin/cupidc_test1.cc` | Check CupidC preprocessing and literals | Table | `/demos/cupidc/cupidc_test1.cc` |
| `/bin/cupidc_test2.cc` | Check CupidC size expressions | Table | `/demos/cupidc/cupidc_test2.cc` |
| `/bin/cupidc_test3.cc` | Exercise compound expressions and aggregate values | Table | `/demos/cupidc/cupidc_test3.cc` |
| `/bin/cupidc_test4.cc` | Test qualified parameters and pointer types | Table | `/demos/cupidc/cupidc_test4.cc` |
| `/bin/cupidc_test5.cc` | Exercise CupidC declaration compatibility | Table | `/demos/cupidc/cupidc_test5.cc` |
| `/bin/cupidfetch.cc` | Display a system summary with ASCII art | Table | `/bin/cupidfetch.cc` |
| `/bin/curl.cc` | Request a URL from the command line | Table | `/bin/curl.cc` |
| `/bin/date.cc` | Show the calendar date and time | Table | `/bin/date.cc` |
| `/bin/dglibc_test.cc` | Run the Doom C library smoke test | Table | `/demos/cupidc/dglibc_test.cc` |
| `/bin/doom.cc` | Provide a directory entry for the Doom shell command | Table | Shell builtin `doom` |
| `/bin/echo.cc` | Echo shell arguments | Table | `/bin/echo.cc` |
| `/bin/ed.cc` | Edit text with line commands | Table | `/bin/ed.cc` |
| `/bin/exec` | Describe the ELF and CUPD loader | Boot | Shell builtin `exec` |
| `/bin/fat16.h` | Declare FAT16 access for shell programs | Table | `/lib/cupidc/include/fat16.h` |
| `/bin/feature10_repl.cc` | Demonstrate the CupidC shell prompt | Table | `/demos/cupidc/feature10_repl.cc` |
| `/bin/feature11_ternary.cc` | Exercise conditional expressions | Table | `/demos/cupidc/feature11_ternary.cc` |
| `/bin/feature12_float.cc` | Test single-precision arithmetic | Table | `/demos/cupidc/feature12_float.cc` |
| `/bin/feature13_derived_aot.cc` | Check floating-point updates in compiled programs | Table | `/demos/cupidc/feature13_derived_aot.cc` |
| `/bin/feature13_double.cc` | Test double arithmetic and math functions | Table | `/demos/cupidc/feature13_double.cc` |
| `/bin/feature14_simd.cc` | Exercise packed CupidC arithmetic | Table | `/demos/cupidc/feature14_simd.cc` |
| `/bin/feature15_libm.cc` | Check linked math functions | Table | `/demos/cupidc/feature15_libm.cc` |
| `/bin/feature16_asm_fpu.cc` | Exercise inline floating-point assembly | Table | `/demos/cupidc/feature16_asm_fpu.cc` |
| `/bin/feature17_iso.cc` | Exercise ISO mounts and file access through the shell and VFS | Table | `/demos/cupidc/feature17_iso.cc` |
| `/bin/feature18_swap.cc` | Check swap storage and handle lifetimes | Table | `/demos/cupidc/feature18_swap.cc` |
| `/bin/feature19_usb.cc` | Check USB discovery | Table | `/demos/cupidc/feature19_usb.cc` |
| `/bin/feature1_types.cc` | Demonstrate sized CupidC types | Table | `/demos/cupidc/feature1_types.cc` |
| `/bin/feature20_smp.cc` | Check processor discovery and atomic increments | Table | `/demos/cupidc/feature20_smp.cc` |
| `/bin/feature21_net.cc` | Exercise a TCP client | Table | `/demos/cupidc/feature21_net.cc` |
| `/bin/feature22_net_server.cc` | Serve a single HTTP response over TCP | Table | `/demos/cupidc/feature22_net_server.cc` |
| `/bin/feature23_full_access.cc` | Check CupidC kernel bindings | Table | `/demos/cupidc/feature23_full_access.cc` |
| `/bin/feature24_widetypes.cc` | Check integer widths and wide arithmetic | Table | `/demos/cupidc/feature24_widetypes.cc` |
| `/bin/feature25.cc` | Check loop control inside a switch | Table | `/demos/cupidc/feature25.cc` |
| `/bin/feature2_top_level.cc` | Demonstrate top-level CupidC statements | Table | `/demos/cupidc/feature2_top_level.cc` |
| `/bin/feature3_class.cc` | Demonstrate CupidC class methods | Table | `/demos/cupidc/feature3_class.cc` |
| `/bin/feature4_forward_calls.cc` | Check calls to later definitions | Table | `/demos/cupidc/feature4_forward_calls.cc` |
| `/bin/feature5_print_builtin.cc` | Exercise built-in printing | Table | `/demos/cupidc/feature5_print_builtin.cc` |
| `/bin/feature6_exe.cc` | Exercise an executable compilation block | Table | `/demos/cupidc/feature6_exe.cc` |
| `/bin/feature7_new_del.cc` | Demonstrate dynamic allocation in CupidC | Table | `/demos/cupidc/feature7_new_del.cc` |
| `/bin/feature8_reg_noreg.cc` | Exercise local storage hints | Table | `/demos/cupidc/feature8_reg_noreg.cc` |
| `/bin/feature9_abs_addr.cc` | Check absolute address syntax | Table | `/demos/cupidc/feature9_abs_addr.cc` |
| `/bin/find.cc` | Find matching paths | Table | `/bin/find.cc` |
| `/bin/fm.cc` | Browse files in a desktop window | Table | `/bin/fm.cc` |
| `/bin/fontswitch.cc` | Select the system TrueType font | Table | `/bin/fontswitch.cc` |
| `/bin/fp_drill.cc` | Deliberately trigger a SIMD floating-point exception | Table | `/bin/fp_drill.cc` |
| `/bin/gfxdemo.cc` | Animate a fullscreen graphics demo | Table | `/bin/gfxdemo.cc` |
| `/bin/gfxgui_test.cc` | Exercise graphics and GUI drawing | Table | `/demos/graphics/gfxgui_test.cc` |
| `/bin/gfxhandoff_exit.cc` | Check fullscreen cleanup on process exit | Table | `/demos/graphics/gfxhandoff_exit.cc` |
| `/bin/gfxhandoff_kill.cc` | Check fullscreen cleanup after process termination | Table | `/demos/graphics/gfxhandoff_kill.cc` |
| `/bin/gfxtest.cc` | Display a fullscreen rendering check | Table | `/demos/graphics/gfxtest.cc` |
| `/bin/godsong.cc` | Play a song on the PC speaker | Table | `/bin/godsong.cc` |
| `/bin/godspeak.cc` | Print a random line of text | Table | `/bin/godspeak.cc` |
| `/bin/grep.cc` | Search files for matching text | Table | `/bin/grep.cc` |
| `/bin/head.cc` | Print the beginning of a file | Table | `/bin/head.cc` |
| `/bin/help.cc` | Display help for installed programs | Table | `/bin/help.cc` |
| `/bin/history.cc` | Display shell command history | Table | `/bin/history.cc` |
| `/bin/kbdsub_test.cc` | Check keyboard event subscriptions | Table | `/demos/input/kbdsub_test.cc` |
| `/bin/kill.cc` | Request process termination | Table | `/bin/kill.cc` |
| `/bin/logdump.cc` | Display buffered log messages | Table | `/bin/logdump.cc` |
| `/bin/loglevel.cc` | Inspect or change serial logging verbosity | Table | `/bin/loglevel.cc` |
| `/bin/ls.cc` | List directory contents | Table | `/bin/ls.cc` |
| `/bin/memcheck.cc` | Run the kernel heap integrity check | Table | `/bin/memcheck.cc` |
| `/bin/memdump.cc` | Inspect a range of memory | Table | `/bin/memdump.cc` |
| `/bin/memleak.cc` | Request a memory leak report | Table | `/bin/memleak.cc` |
| `/bin/memstats.cc` | Display kernel memory statistics | Table | `/bin/memstats.cc` |
| `/bin/mkdir.cc` | Create directories through the VFS | Table | `/bin/mkdir.cc` |
| `/bin/mount.cc` | List mounted filesystems | Table | `/bin/mount.cc` |
| `/bin/mv.cc` | Move or rename a VFS entry | Table | `/bin/mv.cc` |
| `/bin/notepad` | Describe the Notepad application | Boot | Shell builtin `notepad` |
| `/bin/notepad.cc` | Edit text in a desktop window | Table | `/bin/notepad.cc` |
| `/bin/notepad_ctxt.h` | Open CTXT links and run embedded CupidC in Notepad | Table | `/lib/cupidc/notepad/notepad_ctxt.h` |
| `/bin/notepad_document.h` | Manage the Notepad buffer, selection and undo history | Table | `/lib/cupidc/notepad/notepad_document.h` |
| `/bin/notepad_view.h` | Lay out and draw the Notepad window | Table | `/lib/cupidc/notepad/notepad_view.h` |
| `/bin/oracle.cc` | Compose a random sentence | Table | `/bin/oracle.cc` |
| `/bin/paint.cc` | Edit a bitmap in fullscreen mode | Table | `/bin/paint.cc` |
| `/bin/printc.cc` | Print text in a chosen foreground color | Table | `/bin/printc.cc` |
| `/bin/ps.cc` | List running processes | Table | `/bin/ps.cc` |
| `/bin/pwd.cc` | Show the current working directory | Table | `/bin/pwd.cc` |
| `/bin/reboot.cc` | Request a machine reset | Table | `/bin/reboot.cc` |
| `/bin/registers.cc` | Display CPU registers | Table | `/bin/registers.cc` |
| `/bin/resetcolor.cc` | Reset terminal colors | Table | `/bin/resetcolor.cc` |
| `/bin/rm.cc` | Remove files through the VFS | Table | `/bin/rm.cc` |
| `/bin/rmdir.cc` | Remove empty directories | Table | `/bin/rmdir.cc` |
| `/bin/setcolor.cc` | Set terminal colors | Table | `/bin/setcolor.cc` |
| `/bin/shell` | Describe the interactive shell | Boot | Desktop Terminal |
| `/bin/shell.h` | Declare shell services used by applications | Table | `/lib/cupidc/include/shell.h` |
| `/bin/sort.cc` | Sort lines from a file | Table | `/bin/sort.cc` |
| `/bin/spawn.cc` | Launch scheduler test processes | Table | `/bin/spawn.cc` |
| `/bin/ssh.cc` | Connect to an SSH server and run an interactive shell | Table | `/bin/ssh.cc` |
| `/bin/ssh_channel.h` | Run the SSH session channel and forward terminal input and output | Table | `/lib/cupidc/ssh/ssh_channel.h` |
| `/bin/stacktrace.cc` | Print a stack trace | Table | `/bin/stacktrace.cc` |
| `/bin/sync.cc` | Flush the block cache | Table | `/bin/sync.cc` |
| `/bin/sysinfo.cc` | Report system and memory information | Table | `/bin/sysinfo.cc` |
| `/bin/tail.cc` | Print the end of a file | Table | `/bin/tail.cc` |
| `/bin/telnet.cc` | Run an interactive Telnet client | Table | `/bin/telnet.cc` |
| `/bin/terminal` | Describe the Terminal application | Boot | Shell builtin `terminal` |
| `/bin/terminal.cc` | Present a shell terminal in a desktop window | Table | `/bin/terminal.cc` |
| `/bin/test.cc` | Check basic program output | Table | `/demos/cupidc/test.cc` |
| `/bin/test_fpaug.cc` | Test floating-point compound assignment | Table | `/demos/cupidc/test_fpaug.cc` |
| `/bin/test_print.cc` | Exercise integer printing | Table | `/demos/cupidc/test_print.cc` |
| `/bin/textfile.h` | Save editor text through the VFS | Table | `/lib/cupidc/include/textfile.h` |
| `/bin/time.cc` | Display system uptime | Table | `/bin/time.cc` |
| `/bin/touch.cc` | Create files from shell arguments | Table | `/bin/touch.cc` |
| `/bin/volume.cc` | Read or change AC97 master volume | Table | `/bin/volume.cc` |
| `/bin/wc.cc` | Count text in files | Table | `/bin/wc.cc` |
| `/bin/wget.cc` | Download a URL to a file | Table | `/bin/wget.cc` |
| `/bin/yield.cc` | Yield the processor | Table | `/bin/yield.cc` |


## Build and compatibility

The checked CupidObj table still uses its original input names in the boot
log. RamFS chooses the actual destination before it inserts the file. Make
reads the app list from the source map, so a deleted app left in an old
staging tree cannot reappear in a new image.

Use the destination column to update absolute paths in scripts. Run moved
examples with `cc` and their full path. Terminal, Notepad, and the other
bundled apps keep their launch commands. The shell still handles `doom`,
`cupid`, and `exec`.

## Checks

- Windows and WSL produced matching kernel binaries and both passed the
  16 artifact size checks. The WSL build published the release and editable
  disks with the ISO and Freedoom WAD.
- The editable disk contained all 143 moved app sources byte for byte at
  their new paths under HomeFS.
- QEMU verified all 65 commands in /bin and checked that the old support
  paths were gone. Paint reached fullscreen, Browser passed its number
  self-test, and a demo ran from /demos/cupidc.
- Notepad saved an edit. Ed preserved a 45,707-byte source file and wrote
  a verified copy. Freedoom opened the staged WAD and returned to Terminal.
  The ELF hello, ls, and cat programs passed their runtime checks.
- The build audit reproduced its checked output. The 40 CupidC preprocessor
  tests passed, and the installation replay matched all three generated
  tables and objects.
