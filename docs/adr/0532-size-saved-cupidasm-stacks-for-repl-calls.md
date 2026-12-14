# Size saved CupidASM stacks for REPL calls

Shell CupidASM resolves `repl_eval` and `repl_consume_prompt_result` when
it assembles source for JIT or links a saved ELF. A saved CupidASM ELF
uses the same 4 MiB stack as a saved CupidC ELF, since REPL compilation
runs on the caller's stack. Ordinary CupidLD executables use 32 KiB and
compiler workers use 2 MiB.

The loader selects the stack at the same point it claims the shell image
lease. The scheduler reaps the stack and releases the lease when the
program exits, so the same saved image can run again.

[Implementation and test evidence](../bootstrap/LOG.md)
