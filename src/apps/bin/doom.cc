// help: DOOM - use the shell builtin 'doom' command to launch
// help: Usage: doom [-iwad <path>]
// help: (This CupidC stub exists so 'ls /bin/' shows DOOM)

/**
 * @file doom.cc
 * @brief Provide a directory entry for the Doom shell command.
 *
 * Direct execution prints instructions for launching the built-in command.
 */

void main() {
    serial_write_string("[doom.cc] use shell builtin 'doom' to launch DOOM\n");
    serial_write_string("[doom.cc] Example: doom -iwad /disk/doom1.wad\n");
}

main();
