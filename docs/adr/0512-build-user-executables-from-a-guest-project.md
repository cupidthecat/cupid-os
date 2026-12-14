# Build user executables from a guest project

The three user examples used to need a host-generated plan and an ISO
mount. Keep their plan and five build steps with the editable source in
`user/`. The plan creates its output directory, compiles the examples with
their shared header, then links one executable per object.

In a local plan, a compile list can name its output objects relative to
the project. A link job can do the same for its objects, linker script and
output. The compiler still uses the logical source names under the job's
source root. Workers validate the resolved paths before running the job.
Object and executable outputs must be under `/home` or `/tmp`. Two
spellings of the same compile-list destination count as a duplicate.

The installed kernel and user projects have separate plans and output
directories. The operator chooses the project with `cd` and runs the
same worker in either directory.
