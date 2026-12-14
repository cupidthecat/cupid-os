"""Run CupidFM's input loop with deterministic mouse states and paint contention."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests.checkout import source_file


ROOT = Path(__file__).resolve().parents[1]
GCC = shutil.which("gcc")
PROGRAM = r"""
#include <string.h>

static int frame, paint_busy, painting, mouse_y_pos, view_height = 330;
static int dialogs, dialog_during_paint, folders_created, unlinks, messages;
static int read_index, idle, presents;

char *get_cwd(void) { return "/home"; }
int vfs_open(const char *path, int flags) {
    read_index = 0;
    return strcmp(path, "/home/source") == 0 ? 2 : 1;
}
int vfs_readdir(int fd, char *entry) {
    static const char *names[] = {"alpha", "bravo"};
    if (fd == 2) {
        if (read_index++) return 0;
        memset(entry, 0, 136);
        strcpy(entry, "contents.txt");
        return 1;
    }
    if (read_index >= 2) return 0;
    memset(entry, 0, 136);
    strcpy(entry, names[read_index++]);
    entry[132] = 1;
    return 1;
}
int vfs_close(int fd) { return 0; }
int vfs_unlink(const char *path) { unlinks++; return 0; }
int vfs_mkdir(const char *path) { folders_created++; return 0; }
int vfs_rename(const char *old_path, const char *new_path) {
    return strcmp(old_path, "/home/moved.txt") == 0 ? 0 : -1;
}
int vfs_copy_file(const char *source, const char *dest) { return 0; }
int open_application(const char *path, const char *name) { return 0; }
void notepad_open_file(const char *path) {}
int input_dialog(const char *prompt, char *name, int length) {
    dialogs++;
    dialog_during_paint += painting;
    return 0;
}
int confirm_dialog(const char *prompt) { return 0; }
void message_dialog(const char *message) { messages++; }
int popup_menu(int x, int y, void *items, int count) { return -1; }
int gui_win_create(const char *title, int x, int y, int w, int h) { return 1; }
int gui_win_is_open(int id) { return frame < 3; }
int gui_win_can_draw(int id) { return 1; }
int gui_win_content_x(int id) { return 80; }
int gui_win_content_y(int id) { return 70; }
int gui_win_content_w(int id) { return 518; }
int gui_win_content_h(int id) { return view_height; }
int gui_win_poll_key(int id) { return -1; }
int gui_win_begin_paint(int id) {
    if (paint_busy && frame == 1) return -1;
    painting = 1;
    return 0;
}
void gui_win_end_paint(int id) { painting = 0; }
void gui_win_present(int id) { presents++; }
void gui_win_close(int id) {}
int mouse_x(void) { return 130; }
int mouse_y(void) { return 70 + mouse_y_pos; }
int mouse_buttons(void) { return !idle && frame == 1 ? 1 : 0; }
int mouse_scroll(void) { return 0; }
int uptime_ms(void) { return frame * 100; }
void yield(void) { frame++; }

#define gfx2d_rect_fill(...) ((void)0)
#define gfx2d_rect(...) ((void)0)
#define gfx2d_hline(...) ((void)0)
#define gfx2d_vline(...) ((void)0)
#define gfx2d_line(...) ((void)0)
#define gfx2d_text(...) ((void)0)
#define exec open_application
#define main cupid_fm_main
#include "fm.cc"
#undef main
#undef exec

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    const char *scenario = argv[1];
    if (strcmp(scenario, "cut-folder") == 0) {
        strcpy(cwd, "/home/target");
        strcpy(clip_paths[0], "/home/source");
        clip_count = clip_cut = clip_is_dir[0] = 1;
        fm_paste();
        return folders_created || unlinks || clip_count != 1 || messages != 1;
    }
    if (strcmp(scenario, "failed-move") == 0) {
        strcpy(cwd, "/home/target");
        strcpy(clip_paths[0], "/home/moved.txt");
        strcpy(clip_paths[1], "/home/failed.txt");
        clip_count = 2;
        clip_cut = 1;
        fm_paste();
        return clip_count != 1 || !clip_cut || messages != 1 ||
            strcmp(clip_paths[0], "/home/failed.txt") != 0;
    }
    if (strcmp(scenario, "long-path") == 0) {
        memset(cwd, 'a', sizeof(cwd) - 1);
        cwd[0] = '/';
        file_count = 1;
        strcpy(files[0].name, "document.txt");
        fm_open_selected();
        return messages != 1;
    }
    if (strcmp(scenario, "partial-row") == 0) {
        view_height = 103;
        mouse_y_pos = 82;
        cupid_fm_main();
        return files[0].selected || files[1].selected;
    }
    if (strcmp(scenario, "list-row") == 0) {
        mouse_y_pos = 82;
        cupid_fm_main();
        return files[0].selected || !files[1].selected;
    }
    if (strcmp(scenario, "idle") == 0) {
        idle = 1;
        mouse_y_pos = 12;
        cupid_fm_main();
        return presents != 1;
    }
    paint_busy = strcmp(scenario, "busy-paint") == 0;
    mouse_y_pos = 12;
    cupid_fm_main();
    return dialogs != 1 || dialog_during_paint != 0;
}
"""


@unittest.skipUnless(GCC, "requires GCC")
class FileManagerInputTests(unittest.TestCase):
    def test_clicks_and_failed_folder_moves(self):
        with tempfile.TemporaryDirectory() as tmp:
            program = Path(tmp) / "file-manager.exe"
            app = source_file(ROOT, "src/apps/file_manager/fm.cc")
            subprocess.run(
                [GCC, "-std=c11", "-I", str(app.parent), "-x", "c", "-", "-o", str(program)],
                input=PROGRAM.encode(), check=True, timeout=30,
            )
            for scenario in ("busy-paint", "modal", "list-row", "partial-row",
                             "cut-folder", "failed-move", "long-path", "idle"):
                with self.subTest(scenario=scenario):
                    subprocess.run([str(program), scenario], check=True, timeout=5)
