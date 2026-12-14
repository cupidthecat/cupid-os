# Reading a build report

## Which source did the compiler read?

| Term | Meaning in Cupid OS |
| --- | --- |
| Active source | A file reached by a supported build target. A reference tree or an unused example on disk does not establish coverage. |
| Build root | The directory against which a recipe interprets paths. The host checkout and the staged tree under `build/seed` can use different names for the same source. |
| Logical path | The name the tool sees under its selected root. A leading slash in a compiler request can refer to that root. |
| Profile | The language mode, definitions, include search order and other settings for a family of translation units. Doom compatibility files and the upstream tree have distinct profiles. |
| Source closure | The primary input and everything selected to compile it, including headers and forced includes. |
| Frozen input | A private copy or retained view that the tool can consume while a separate check watches the original. |
| Cohort | The set checked together, such as the three user programs or the six tools for one host. |

For example, the compiler can ask for `/kernel/fs/ramfs.cc` with the guest
project as its root. The editable file is
`/home/project/src/kernel/fs/ramfs/ramfs.cc`. Changing the temporary
staged copy on a host will lose your edit at the next refresh.
[Source layout](Source-Layout) describes the map.

## What did the tool return?

- **Job.** One operation with a CTool allocator, limits, file adapter and
  diagnostics. A result can point into the job's storage. Copy it before
  closing the job if the caller needs it later.
- **Object.** An ELF32 file with sections, symbols and relocation sites.
  The addresses can still change at link time.
- **Raw image.** Bytes for a known load address. Keep the assembly map or
  linked ELF if you need the information stripped from the image.
- **Code anchor.** A location such as an entry point or function symbol
  that has to start a decoded instruction.
- **Worker.** A guest executable or hosted process that completes the
  requested work. Its exit status and the validity of the output are
  separate checks.

## Which result can I use?

| Term | What it establishes |
| --- | --- |
| Checked seed | A host-specific tool set whose manifest and artifact identities match the selected release. |
| Stage | One generation built using the preceding tools. The staged source directory is a separate concept. |
| Fixed point | Successive checked generations agree byte for byte for the selected inputs and platform. |
| Candidate | A private result awaiting verification or publication. It can still fail even after the producing tool exits successfully. |
| Receipt | A local record of the inputs and products a repeat build must verify before reusing them. |
| Publication | Installation of a checked result at its destination. A later job can still fail. |
| Promotion | Changing the checked starting tools for future builds. Building a new SDK in a private directory leaves the starting set alone. |

A fixed point answers whether the tools reproduce themselves. A [guest
replay](Release-checks#run-guest-checks) checks the worker and disk bytes
and boots the result. The [decision guide](Bootstrap-history) explains
how these checks developed.
