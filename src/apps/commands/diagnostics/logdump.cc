/**
 * @file logdump.cc
 * @brief Display buffered log messages.
 *
 * The command invokes the kernel log printer to show recent diagnostics.
 */
void main() {
    print("=== Recent Log Entries ===\n");
    print_log_buffer();
}
