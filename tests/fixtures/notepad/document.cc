/**
 * @file document.cc
 * @brief Test the installed Notepad editor on a private disk.
 *
 * Check mixed line endings, undo and selection across edits. Count
 * dialogs to verify that failed saves, binary input and an oversized
 * clipboard selection leave the document intact.
 */

void main() {
    int result = check_document();
    vfs_unlink("/home/npstate.txt");
    vfs_unlink("/home/npbad.bin");
    if (result)
        serial_printf("[release-notepad] document check failed at %d\n", result);
    else
        serial_printf("[release-notepad] document check passed\n");
}

#define main notepad_window_main
#define message_dialog record_dialog
#include "/bin/notepad.cc"

int dialogs;

void record_dialog(char *message) {
    dialogs = dialogs + 1;
}

int check_document() {
    char *path = "/home/npstate.txt";
    char *original = "ab\r\ncd\n";
    char binary[3];
    char saved[16];
    binary[0] = 'a';
    binary[1] = 0;
    binary[2] = 'z';
    init_buffer();
    if (vfs_write_all(path, original, 7) != 7 || !load_file(path))
        return 1;

    cursor_col = 2;
    insert_newline();
    if (strcmp(file_buf, "ab\r\n\r\ncd\n") || cursor_line != 1 || cursor_col != 0)
        return 2;
    do_backspace();
    if (strcmp(file_buf, original) || cursor_col != 2)
        return 3;
    delete_char_at_cursor();
    if (strcmp(file_buf, "abcd\n") || cursor_col != 2)
        return 4;
    do_undo();
    if (strcmp(file_buf, original))
        return 5;

    select_all();
    np_insert("changed", 7);
    int fd = vfs_open(path, 0);
    if (fd < 0)
        return 6;
    save_file(path);
    vfs_close(fd);
    if (dialogs != 1 || !modified || strcmp(filename, path) || strcmp(file_buf, "changed"))
        return 7;
    if (vfs_read_all(path, saved, 7) != 7 || memcmp(saved, original, 7))
        return 8;

    if (vfs_write_all("/home/npbad.bin", binary, 3) != 3 || load_file("/home/npbad.bin"))
        return 9;
    if (dialogs != 2 || !modified || strcmp(filename, path) || strcmp(file_buf, "changed"))
        return 10;
    save_file(path);
    if (modified || vfs_read_all(path, saved, 7) != 7 || memcmp(saved, "changed", 7))
        return 11;

    char *large = (char *)kmalloc(8193);
    if (!large)
        return 12;
    memset(large, 'a', 8192);
    large[8192] = 0;
    select_all();
    np_insert(large, 8192);
    kfree(large);
    select_all();
    if (copy_selection() || dialogs != 3 || file_size != 8192 || !sel_active)
        return 13;
    do_new();
    np_insert("x", 1);
    do_undo();
    if (file_size != 0 || file_buf[0] || line_count != 1 || np_line_len(0) != 0)
        return 14;
    return 0;
}
