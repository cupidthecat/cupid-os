/**
 * @file hosted_i386_windows_contract.cc
 * @brief Check standard output from a Windows i386 program.
 *
 * The entry point calls the Windows output adapter and returns a status to
 * the launcher.
 */

int cupid_windows_write_stdout(const char *text, unsigned int size);

static const char cupid_windows_marker[] = "Cupid-built Windows runtime: ok\n";

int main(void) {
    unsigned int size = (unsigned int)sizeof(cupid_windows_marker) - 1u;
    return cupid_windows_write_stdout(cupid_windows_marker, size) == (int)size ? 37 : 91;
}
