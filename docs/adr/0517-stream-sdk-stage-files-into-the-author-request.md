# Stream SDK stage files into the author request

CupidBuild now assembles the hosted SDK manifest request from a small
plan and both generations of the compiled files. The plan carries the
existing manifest facts and the ordered names and basenames for all
four groups of stage pairs. The worker checks the plan digest and
resolves each file under its assigned stage directory.

The worker retains the regular-file bindings before reading. It then
streams the file bytes through CupidBuild's guarded writer. The complete
request becomes visible after the source checks pass. A rejected plan
or failed capture leaves any preceding request in place. The worker
bounds the plan at 1 MiB, each file at 64 MiB and the request at 256 MiB.

The manifest author reads the same CUPMAN5 protocol and still decides
whether the paired bytes agree. The published manifest keeps the same
format. Python supplies the plan, starts the author and independently
compares the results. The older SDK path retains its Python request
builder.
