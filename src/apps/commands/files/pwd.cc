// help: Print the current working directory
// help: Usage: pwd
// help: Displays the absolute path of the current working directory.

/**
 * @file pwd.cc
 * @brief Show the current working directory.
 *
 * The program reads the shell path and prints it on its own line.
 */

void main() {
    char *cwd = (char *)get_cwd();
    println(cwd);
}
