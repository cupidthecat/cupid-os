## @file
#  @brief Check the shell's process output sinks and file writes with a short-writing VFS.
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from tests.checkout import source_file
from tests.private_cupidc.emitter import compiler_command as _compiler_command


ROOT = Path(__file__).resolve().parents[1]

HOST = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PROCESSES 4
#define VFS_MAX_PATH 128
#define O_WRONLY 1
#define O_CREAT 2
#define O_APPEND 4
#define O_TRUNC 8
#define kfree free

typedef void (*shell_output_sink_t)(const char *, uint32_t, void *);
static uint32_t pid = 2;
static bool no_memory, stalled;
static int errors, opens, closes, previous_bytes;
static char file[8192];
static uint32_t size;
static void *kmalloc(uint32_t n) { return no_memory ? NULL : malloc(n); }
static int process_is_active(void) { return pid != 0; }
static uint32_t process_get_current_pid(void) { return pid; }
static void shell_print(const char *s) { errors++; }
static void shell_resolve_path(const char *name, char *path) {
    assert(strlen(name) < VFS_MAX_PATH);
    memcpy(path, name, strlen(name) + 1);
}
static int vfs_open(const char *name, int flags) {
    assert(!strcmp(name, "/out"));
    opens++;
    if (flags & O_TRUNC) size = 0;
    else assert(flags & O_APPEND);
    return 7;
}
static int vfs_write(int fd, const char *src, uint32_t n) {
    assert(fd == 7);
    if (stalled) return 0;
    if (n > 31) n = 31;
    assert(size + n <= sizeof(file));
    memcpy(file + size, src, n);
    size += n;
    return n;
}
static int vfs_close(int fd) { assert(fd == 7); closes++; return 0; }
static void previous(const char *s, uint32_t n, void *ctx) {
    assert(ctx == &previous_bytes);
    previous_bytes += n;
}
"""

DRIVER = r"""
int main(void) {
    char body[4096];
    memset(body, 'a', sizeof(body));
    shell_set_process_output_sink(pid, previous, &previous_bytes);
    assert(shell_redirect_begin(pid));
    assert(shell_output_write_current(NULL, 0));
    assert(shell_output_write_current(body, sizeof(body)));
    pid = 3;
    assert(!shell_output_putchar_current('x'));
    pid = 2;
    assert(shell_redirect_begin(pid));
    assert(shell_output_putchar_current('b'));
    shell_redirect_end(pid, "/out", false);
    assert(size == 1 && file[0] == 'b');
    assert(shell_output_putchar_current('c'));
    shell_redirect_end(pid, "/out", true);
    assert(size == 4098 && file[0] == 'b' && file[4097] == 'c');
    assert(!memcmp(file + 1, body, sizeof(body)));
    assert(previous_bytes == 0 && errors == 0 && opens == 2 && closes == 2);
    assert(shell_output_putchar_current('d') && previous_bytes == 1);

    assert(shell_redirect_begin(pid));
    assert(shell_output_putchar_current('e'));
    shell_redirect_end(pid, NULL, false);
    assert(shell_redirect_begin(pid));
    assert(shell_output_write_current(body, sizeof(body)));
    no_memory = true;
    assert(shell_output_putchar_current('f'));
    shell_redirect_end(pid, "/out", false);
    assert(!shell_redirect_begin(pid));
    assert(size == 4098 && opens == 2 && errors == 1);
    assert(shell_output_putchar_current('g') && previous_bytes == 2);

    no_memory = false;
    stalled = true;
    pid = 0;
    assert(shell_redirect_begin(pid));
    assert(shell_output_putchar_current('h'));
    shell_redirect_end(pid, "/out", false);
    assert(!shell_output_putchar_current('i'));
    assert(size == 0 && opens == 3 && closes == 3 && errors == 2);
    return 0;
}
"""


class ShellRedirectionTests(unittest.TestCase):
    def test_nested_capture_growth_and_failure_cleanup(self):
        compiler = _compiler_command()
        if not compiler:
            self.skipTest("native C compiler unavailable")
        shell = source_file(ROOT, "src/kernel/lang/shell/shell_dispatch.cc").read_text(encoding="utf-8")
        slots = [line for line in shell.splitlines()
                 if line.startswith("static ") and "[MAX_PROCESSES + 1];" in line
                 and "process_output_sink" in line]
        start = shell.index("void shell_set_process_output_sink(")
        end = shell.index("void shell_discard_redirects(", start)
        with tempfile.TemporaryDirectory(prefix="cupid-redirect-") as tmp:
            source = Path(tmp) / "redirect.c"
            exe = Path(tmp) / ("redirect.exe" if os.name == "nt" else "redirect")
            source.write_text("\n".join((HOST, *slots, shell[start:end], DRIVER)), encoding="utf-8")
            subprocess.run([*compiler, "-std=c11", str(source), "-o", str(exe)], check=True)
            subprocess.run([exe], check=True, timeout=10)


@unittest.skipUnless(os.getenv("CUPID_SHELL_TEST_IMAGE"), "set CUPID_SHELL_TEST_IMAGE for QEMU")
class GuestShellRedirectionTests(unittest.TestCase):
    def test_guest_builds_and_runs_redirected_sources(self):
        from tools.net_test import QemuNet

        with tempfile.TemporaryDirectory(prefix="cupid-shell-") as tmp:
            guest = QemuNet(image=Path(os.environ["CUPID_SHELL_TEST_IMAGE"]).resolve(), hostfwd=False)
            guest.pcap = Path(tmp) / "shell.pcap"
            try:
                guest.boot(150)
                guest.shell("echo nop > /nop.asm")
                guest.shell("echo ret >> /nop.asm")
                raw = guest.shell("as -f bin --map /nop.map -o /nop.bin /nop.asm")
                self.assertIn("/nop.bin (2 bytes)", raw)
                listing = guest.shell("dis --raw --range-map /nop.map --require-known /nop.bin")
                self.assertRegex(listing, r"00000000:\s+90\s+nop\s+00000001:\s+C3\s+ret")

                guest.shell("echo void main() { print_int(6 * 7); } > /answer.cc")
                output = guest.shell("cc /answer.cc > /result")
                self.assertIn("JIT execution complete", output)
                self.assertIn("42", guest.shell("cat /result").splitlines())
                self.assertIn("missing redirect filename", guest.shell("echo missing >"))
                self.assertIn("after", guest.shell("echo after").splitlines())
            finally:
                guest.stop()
