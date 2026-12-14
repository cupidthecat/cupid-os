// help: Reset terminal colors
// help: Usage: resetcolor
// help: Resets terminal foreground and background colors
// help: to their defaults.

/**
 * @file resetcolor.cc
 * @brief Reset terminal colors.
 *
 * The program emits the reset sequence through the shell output stream.
 */

void main() {
    putchar(27);
    print("[0m");
}
