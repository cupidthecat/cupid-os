# CupidC Compiler

Cupid OS includes a shell compiler for interactive programs and a freestanding
compiler for building the kernel and toolchain. Both read `.cc` files.

## Getting Started

The standalone compiler emits an i386 ELF object. Its logical source
paths are relative to `--root`. Build and link your first host object
with the [toolchain walkthrough](Cupid-Toolchain-Reference#compile-link-and-inspect-a-program).

CupidC rebuilt from the current source omits unreachable internal
`inline` functions in files without assembly. Calls, function pointers,
and attributes such as `used` keep the definitions they need.

From the Cupid OS shell, run a source file directly with `cc` (also spelled
`cupidc`). To keep an executable, compile it with `ccc` and then run it with
`exec`.

```text
cc /home/program.cc
ccc /home/program.cc -o /home/program
exec /home/program
```

Files saved under `/home` persist on a writable disk. For a temporary
executable, `/tmp` accepts files up to 10 MiB. Omitting `-o` uses
the source path without its `.cc` suffix. For a full kernel or toolchain
rebuild, use the CupidBuild job in the source checkout.
[Build inside Cupid OS](Toolchain-Bootstrap)

For a standalone compiler job or a CupidBuild compile list, put `cupid`
on its own profile line to use shared Cupid types such as `U64` and `I64`.
Select either `cupid` or `doom` for each job. Ordinary jobs use C11.

The [language reference](#language-reference), [kernel bindings](#kernel-bindings)
and [shell examples](#examples) cover the interactive compiler.

The [interactive compiler](https://github.com/cupidthecat/cupid-os/tree/bootstrap/cupid-self-hosting/src/kernel/lang/cupidc) reads one token ahead.
If a string, character literal or block comment runs off the end of the
file, the diagnostic points to its opening line.

## Bit-fields in local records

The freestanding compiler built from source can initialize named
bit-fields in local records. For example, this initializes only the
green channel in the second color. The remaining channels start at zero.

```c
struct color { unsigned int r : 8, g : 8, b : 8, a : 8; };
struct color palette[2] = { [1] = { .g = 128 } };
```

Use a four-byte integer storage unit. This initializer form excludes
volatile and atomic fields. The checked host seed still rejects it.

## Hosted flexible-array members

Hosted CupidC can address and decay a final flexible-array member such as
`char bytes[]`. The element type must be complete, and access preserves its
const or volatile qualification. The member offset can precede the end of
record padding; `sizeof` of the record does not give the array a length.
Taking its address is valid. `sizeof` of the incomplete array and arithmetic
on a pointer to that whole array remain errors.

Native Windows and Linux tests cover byte, halfword and record elements,
layout, qualifiers and invalid declarations. The complete image-input owner
uses a flexible tail for copied strings. Checked stage-two tool builds pass
on both hosts. Full producer and seed acceptance remain separate; see the
[integration record](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/SOURCE-OWNER-INTEGRATION.md).

## Private halfword storage and constant array data

`short` and `I16` use signed two-byte storage; `unsigned short` and `U16` use
unsigned two-byte storage. Objects align to two bytes. Pointers and fixed
native cdecl argument slots remain four bytes. Signed loads and results
sign-extend; unsigned values zero-extend. Both halfword types promote to `int`
for default arguments. The existing unsigned-word conversions remain intact.

Halfword pointer arithmetic and subscripts use the two-byte element stride,
including for assignments and updates. Dereferenced fixed arrays retain
their remaining row shape for `sizeof`, and `_mm_set1_ps` and
`_mm_set1_pd` accept halfword scalar arguments. Explicit halfword casts accept
arithmetic scalars and represented object or function addresses; vector, record
and void operands receive errors.

Fixed signatures cover `htons`, `ntohs`, `bind`, `connect`, `accept`, `sendto`,
`recvfrom` and `udp_send_raw`. Port outputs use `U16 *` and write two bytes.
Named native calls, record callbacks and class methods normalize their halfword
results even if the callee leaves unrelated bits in upper EAX. Arity and
incompatible-argument errors preserve recovery in the same compiler state.

Shell CupidC shares array layout and initialization across JIT, saved ELF
and REPL declarations. It can infer the first bound, pad a partial row
with zeros and initialize character rows from strings. See the
[array examples](CupidC-Language-Reference#private-halfword-integers-and-array-lists).

Run `cc /demos/cupidc/feature24_widetypes.cc` to check three-dimensional wide integers,
block-static doubles and character rows. The demo also checks that
`||` skips a counter update after a true wide or floating operand.

## Earlier runtime qualification

See the [October 13 checkpoint](https://github.com/cupidthecat/cupid-os/blob/4db08dc7c81262c73a1c1eef324dd55dd1bc203b/wiki/CupidC-Compiler.md#october-13-qualification-checkpoint)
and the [earlier hosted runtime checks](https://github.com/cupidthecat/cupid-os/blob/4db08dc7c81262c73a1c1eef324dd55dd1bc203b/wiki/CupidC-Compiler.md#earlier-hosted-runtime-qualification-checkpoint)
for the test commands and results from those builds.

## Shared compiler block assertions

The shared bootstrap frontend accepts C11 `_Static_assert` declarations inside
function compounds, including nested blocks and declarations after `return`.
It checks local typedefs, enum constants, and target layout at compile time.
Successful assertions add no runtime code. This source-head capability is
separate from the checked seed and private JIT/AOT parser.
[ADR 0412](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0412-cupidc-block-static-assertions.md) records its tests and limits.

---

## Overview

| Feature | Details |
|---------|---------|
| Language | C-like (HolyC-inspired) |
| Target | x86 32-bit machine code |
| Compiler type | Single-pass recursive descent |
| Calling convention | cdecl |
| Execution modes | JIT (in-memory) and AOT (ELF32 binary) |
| Privilege level | Ring 0 - full system access |
| Source extension | `.cc` |
| Code/data limit | 1 MB code buffer, 8 MB data/string buffer |
| Max source file | 256 KB |
| Forward calls and function addresses awaiting resolution | 4096 shared slots |
| Max symbols | 4096 |
| Max structs | 64 (up to 32 fields each) |

### Hosted fixed-frame stack growth

The hosted compiler probes fixed frames larger than 4,096 bytes. Frames up to
one page keep the original single reservation. A larger frame reserves at most
4,096 bytes per step and touches the new page with a read after every step,
including the final partial page. This lets Windows and other guarded stacks
grow before the prologue moves beyond the guard page.

Naked functions still have no compiler prologue, and the kernel entry keeps
its zero-frame path. The current checked PE tools also commit their full one
MiB stack as a defense from ADR 0274. The compiler rule in ADR 0275 is the
general fix and does not require active source to avoid large local frames.
Five focused tests passed in 23.344 seconds. A broader self-host run reached
generation three and timed out after 904 seconds without reporting a failure.
That timeout is not fixed-point evidence.

---

## Language Reference

### Types

This table describes the private in-OS JIT, AOT, and REPL compiler.

| Type | Size | Description |
|------|------|-------------|
| `int` | 32-bit | Signed integer |
| `unsigned int`, `uint32_t`, `U32` | 32-bit | Unsigned integer with preserved private runtime semantics |
| `char` | 8-bit | Character / byte |
| `bool` | 32-bit | Boolean (alias for int) |
| `U0` | - | HolyC-style `void` spelling |
| `U8`, `I8` | 8-bit | Unsigned/signed byte spellings |
| `U16`, `I16` | 16-bit | Unsigned/signed word spellings |
| `U32`, `I32` | 32-bit | Unsigned/signed dword spellings |
| `U64`, `I64` | parsed | Accepted C/HolyC compatibility spellings; current codegen remains 32-bit |
| `long`, `short`, `signed`, `unsigned` | parsed | Accepted C compatibility spellings; represented 32-bit signedness is preserved |
| `float`, `double` | 32/64-bit | SSE scalar floating point |
| `float4`, `double2` | 128-bit | SSE vector types |
| `void` | - | No value (functions only) |
| `int*` | 32-bit | Pointer to int |
| `char*` | 32-bit | Pointer to char |
| `struct` | varies | User-defined composite type |
| `struct*` | 32-bit | Pointer to struct |

### Shared bootstrap frontend type spellings

The shared frontend now gives Cupid's native spellings exact i386 type-graph
identities in Cupid mode. `U0` is `void`. `U8`, `U16`, `U32`, and `U64` are
unsigned integers of 1, 2, 4, and 8 bytes. `I8`, `I16`, `I32`, and `I64` are
the matching signed types. `Bool` and `bool` are signed 4-byte `int` types.
`float4` and `double2` are distinct 16-byte vectors aligned to 16 bytes.

Strict C11 mode does not reserve those names. Existing C source may still use
them as identifiers or typedef names. Invalid mixed specifiers fail at the
second token, leave no partial type behind, and allow another parse in the
same job. With the Cupid profile selected, unchanged
`src/kernel/cpu/simd_intrin.h` publishes all 29 intrinsic bindings. ADR 0225
records this boundary.

### Hosted driver language selection

The hosted `cupidc` command accepts `--cupid` for source that uses the shared
frontend's Cupid vocabulary. The switch selects Cupid mode in both the
preprocessor and parser, so native integer and SIMD spellings work without a
private test harness. `--gnu` remains an independent extension switch and may
appear on either side of `--cupid`. Doom compatibility is a separate source
profile and cannot be combined with Cupid mode. Without an explicit language
switch, the hosted driver keeps its C11 default. ADR 0270 records this command
boundary.

### Hosted standard definitions

The hosted i386 include root now provides `<stddef.h>` without importing a host
C library. It takes the target's unsigned 32-bit `size_t` and `NULL` definition
from `cupid_host_abi.h`, defines `ptrdiff_t` and `wchar_t` as signed 32-bit
integers, and defines `max_align_t` with `long long`, `long double`, and pointer
alignment members.

The standard `offsetof(type, member)` macro expands to CupidC's typed
`__builtin_offsetof` operation. Source-head CupidC accepts that implementation
operation in strict C11 mode. It still requires a complete record or union,
uses the target member layout, and rejects an invalid, missing, or bit-field
member with a specific diagnostic. GNU alignment spellings remain available
only when GNU extensions are enabled.

Adding this header grows the source-head fixed-point closure to 59 inputs with
snapshot SHA-256
`0b591a0bef928186641b3aa1fb98c1e145e6c4905c8b6cb87c34a1ace4bc87d2`.
The active Linux and Windows manifests bind this 59-input snapshot. CupidBuild
accepts a promoted v2 manifest with `source_input_count` 58 or 59 and rejects
57 or 60, retaining a bounded path from the preceding pair. The first
promotion attempt failed closed with `fixed-point provenance differs`; no
invalid seed became active. Fresh candidates converged. After promotion,
separate self-consumption reproofs passed on both hosts. The normal JPEG
recipes now enter the promoted typed transaction directly. ADR 0365 records
the header and compiler boundary, ADR 0366 records manifest compatibility, and
ADR 0367 records the preceding promotion, and ADR 0370 records the active promotion.

### Private typedef declarators

Private JIT, AOT, and persistent REPL source accepts comma-separated value and
pointer aliases. One-dimensional fixed-array aliases keep their count and
element type in automatic, global, block-static, structure, class, and REPL
storage. Array parameters decay to element pointers, while `sizeof` keeps the
complete object size. An array field keeps that size and a record element's
identity through `.` or `->`; indexed reads and writes may continue to another
member, even when the outer record is itself selected from an array. The
compiler rejects an unsized or multidimensional alias and the other
unrepresented array-declarator combinations before it publishes an incorrect
layout.

A direct file-scope function-pointer typedef retains its result, record
identities, fixed parameter list, prototype state, and variadic boundary. A
free-function parameter or Cupid class method parameter declared with that
alias carries the signature through JIT, AOT, and persistent REPL compilation,
including use from a later REPL unit. A declaration-initialized automatic
object also keeps the signature, and each comma declarator receives its own
copy. A file object declared directly with the alias also keeps the signature.
It may start as `NULL`, receive a compatible callback through checked plain
assignment, make a typed indirect call, and be cleared. Indirect calls use the
same cdecl conversion and layout path as direct calls. The private typedef table
holds sixteen entries, and each callback signature may contain at most 32
parameters. Each declaration may introduce only one function-pointer alias. A
typedef-backed global callback accepts a compatible defined or later-defined
function designator. Private CupidC writes or patches the address in initialized
data. A named raw callback file object and direct free-function parameter also
retain the parsed signature. The file object uses the same initialized-data,
assignment, call, and null rules. The parameter uses the same cdecl conversion
and arity checks. A structure or class field declared directly with a callback
typedef keeps the signature for checked stores, named copies, null checks, and
clearing. Nested record members and indexed record-array members use the same
path. Raw callback field declarators retain the parsed signature. Direct
postfix calls through raw or typedef-backed fields use typed fixed and variadic
cdecl conversion and evaluate the member designator once. Typedef-backed
callback arrays on structure and class fields retain the signature through
indexed stores, named copies, and direct calls. Each index is evaluated once.
Raw callback objects with static storage use the same initialized-data path. A
block-static scalar may start as null or from a compatible function, including
one defined later, and keeps its checked assignment and call signature across
function invocations. File-scope, block-static, and persistent REPL raw
callback arrays may have one fixed dimension or infer their count from a
nonempty braced initializer. Defined functions are written into the data
slots, later functions receive absolute data patches, explicit null entries
stay zero, and a fixed array's omitted elements are zero-filled. An indexed
store or call retains the array signature, checks the callback or arguments,
and evaluates the index once.

A callback parameter may itself be a callback type. A raw nested declarator
receives a child handle from the raw-signature pool, while a typedef-backed
parameter keeps the child typedef handle. Signature comparison follows those
handles recursively and checks each nested result, fixed parameter list,
record-pointer identity, and variadic boundary. Initialization, assignment,
higher-order fixed arguments, indirect calls, and conditional callback arms
keep the existing compatibility rule for unprototyped callbacks. Matching
function declarations and definitions also require the same prototype state.
Raw and typedef child handles may be mixed when the applicable structure
agrees.

Each nested callback value still occupies one four-byte i386 cdecl slot. The
metadata graph is limited to 16 signature levels. Its backing pool holds 33
raw entries, with one used by the active kernel callback descriptor so source
units retain their 32-entry budget. A depth or capacity failure rolls the
new handles back with the surrounding source or REPL transaction, so a later
valid compile can reuse the state. This covers the active
`void (*p_icon_set_drawer)(int, void (*)(int, int))` binding for
`set_icon_drawer` in `src/kernel/lang/cupidc/bindings/cupidc_desktop.cc`.
The checked CupidC seed builds that module.

Native bindings also have a public fixed-signature registration seam. A
reviewed entry publishes the existing `cc_function_pointer_signature_t`, so a
direct kernel call shares fixed conversion, complete cdecl slot layout,
cleanup, arity, default variadic promotion, and result transport with other
typed calls. The reviewed set contains console, string, port, all 50 `libm`
entries, and `set_icon_drawer(int, void (*)(int, int))`. The icon binding
retains `void(int, int)` in the existing raw graph and places that handle in
the outer descriptor. Unreviewed bindings use an explicitly named legacy
result-only path and retain their previous source-width arguments. ADR 0332
records fixed native signatures, and ADR 0333 records the nested binding.

The separate data-backed raw-array path serves the active six-entry table in
`src/kernel/doom/src/f_wipe.cc`. The table groups three handlers per wipe and uses
indexes `wipeno*3`,
`wipeno*3+1`, and `wipeno*3+2`. Fixed-size automatic raw callback arrays use
cleared local frame storage and retain their signature through brace
initialization, indexed stores, copies, and calls. Unsized automatic arrays,
raw callback array parameters, raw callback arrays in records or classes, and
multidimensional raw callback arrays remain unsupported. Conditional field
values, callback alias chains, raw method parameters, aggregate results, and
arbitrary computed callback expressions remain outside
the typed path. ADR 0325 records raw fields and direct calls, ADR 0328 records
typedef-backed callback field arrays, and ADR 0330 records data-backed raw
callback arrays and block-static scalar callbacks.

The source-current private callback ABI module passes all 318 tests in 60.519
seconds, and the full GUI module passes all 128 tests in 0.955 seconds. A
private four-vCPU frontier boot records all four CPUs online,
`[feature14-callback-raw-array] PASS modes=2 phases=3 calls=12 stored=1 persistent=1`,
`[feature14-callback-nested] PASS outer=1 inner=1 value=43`,
`PASS feature14_simd`, and clean in-OS CupidC JIT completion. Its 157,520-byte
log has SHA-256
`b34a68aebdfecaeeb347c1ff4764cbe609a6ed2f154557a15133a601101585c6`.
The broader frontier changes 109,518 framebuffer pixels and captures
32,701,862 AC97 frames and 76,710 PC-speaker frames.
The standalone CupidC seeds do not contain this private parser. The active Doom
source remains in the production Doom cohort built by checked-seed hosted
CupidC; it is now also a source contract for the private compiler. This
capability does not transfer that cohort to in-OS CupidC, promote a seed, or
remove a remaining bootstrap dependency.
Direct structure and array callback results are rejected; record-pointer
results retain their record identity. A rejected source or REPL unit restores
the typedef table with the prior symbols, patches, control state, code, and
data. ADR 0303 records free-function parameters, ADR 0306 records global
callback storage and checked assignment, ADR 0310 records automatic objects
and Cupid class method parameters, ADR 0313 records static callback
initialization, ADR 0319 records direct explicit function addresses, and ADR
0321 records typedef-backed record and class fields.

### Unsigned 32-bit operations

Private `unsigned int` values retain their type through objects, pointers,
calls, enums, unary operations, and usual arithmetic conversion. Comparisons,
division, remainder, and right shift use unsigned i386 behavior. `/=`, `%=`,
and `>>=` keep that signedness and evaluate the destination once. Conversion
to `float` and `double` is exact across the sign boundary, including ordinary
and method returns. Values in C's defined interval convert back from either
floating width through casts, initialization, assignment, fixed arguments,
and returns. Conditional expressions use both arms to choose their integer
type, and `sizeof` produces unsigned `size_t`. The 40 kernel calls declared
with unsigned-word results publish the same type. ADR 0249 records the
conversion and mutation boundary. The feature-13 guest checks four conversion
boundaries, signed and high-bit unsigned `%=` results, and one evaluation of a
side-effecting destination. Its boot marker is `[feature13-unsigned] PASS
conversions=4 remainders=2 once=1`.

### Runtime unary signs

Unary plus accepts `char`, `int`, `float`, and `double`. It keeps the value
and applies the usual integer promotion to `char`. Unary minus uses integer
`NEG` for `char` and `int`. For `float` and `double`, it changes only the
IEEE-754 sign bit, preserving signed zero and every other payload bit.

Other operand types produce
`unary sign requires an arithmetic scalar operand`. The compiler rolls that
failed expression back, so the next REPL expression can still compile. The
four-CPU frontier allows this deliberate diagnostic only during the
`feature13_double.cc` check. A stale or repeated copy is still treated as a
compiler failure.

### Runtime scalar comparisons

The private JIT and AOT compiler accepts `==`, `!=`, `<`, `>`, `<=`, and
`>=` for scalar `float` and `double` values. Matching widths compare
directly, while a mixed-width pair compares as `double`. Each operator
returns `0` or `1` as an `int`.

Signed zero compares equal to positive zero. If either input is NaN, `!=` is
true and the other five relations are false. Floating operators reject
pointers, aggregates, function pointers, and SIMD vectors instead of
converting their storage bits.

### Runtime scalar truth

The private compiler accepts `float` and `double` wherever C requires a
scalar truth value. Unary `!`, `if`, `?:`, `while`, `for`, and
`do ... while` all use the same conversion. Positive and negative zero are
false. Every finite nonzero value, either infinity, and every NaN are true.
The normalized result lives in EAX before the existing branch code uses it.

Integer and pointer conditions keep their existing EAX path. Void
expressions, structures by value, `float4`, and `double2` fail with
`truth test requires a scalar operand`.

Kernel calls participate in the same result rules. Each of the 557 registered
bindings carries its declared result type. Reviewed entries also carry fixed
or variadic parameter types. The table contains 326 value calls
and 231 `void` calls. Its values split into 208 promoted integers, 41 unsigned
words, 25 `float`, 25 `double`, 19 character pointers, and eight other
pointers. A result from `input_dialog`, for example, can control an `if`
without losing its integer type, while a high-bit `htonl` result keeps
unsigned comparison.

The binding audit also compares each registration's arity with its declared C
function pointer. The `kmalloc` binding has one unsigned size parameter and
uses a wrapper that supplies allocator provenance to `kmalloc_debug`. This
keeps `new`, array `new`, and `del` on the typed call path without relying on
undeclared stack words. JIT and AOT tests cover the complete allocation and
release path, and the guest frontier runs `feature7_new_del.cc`.

The reviewed `libm` cohort publishes exact floating prototypes, including
`double sqrt(double)` and `float sqrtf(float)`. Integer inputs convert to the
declared width before the call, and a binary32 input widens for a binary64
parameter. Mixed 4- and 8-byte values keep complete cdecl slots. A fixed kernel
call reports too few or too many arguments before execution, while a type
mismatch uses the standard fixed-parameter diagnostic.

The table includes the 46 effects, bitmap-font, transform, GUI, and theme
bindings that were missing for `gfxgui_test.cc`. Three accessors return
pointers to the built-in constant themes. The remaining entries call linked
kernel implementations directly. The guest AOT check compiles all 107
embedded programs. Notepad includes `ctxt.cc` and three headers for the
document, view and CTXT actions. The browser includes 26 fragments.
The same check runs the embedded top-level, class,
`#exe`, allocation, and `reg` and `noreg` demos through the JIT and
checks their results.
The fixed guest frontier runs the graphics test as
both an ELF and private JIT program, then verifies nested-owner cleanup after
voluntary exit and remote kill. A delayed request for the old lifetime must
skip the reused PID before the replacement's helper kills it; the next ELF
graphics run reuses that PID. It requires an
exact custom-font pixel, an isolated blurred-surface pixel with unchanged
screen state, center and off-center transformed-image pixels, an off-origin
rotation and scale point, identity after popping the transform, frame 240,
cleanup, and clean JIT return. The later GodSong command waits for its own
settings line and the popup's post-acquisition input marker. It uses no timed
settle or startup-only graphics diagnostic.

### Floating variable updates

Scalar `float` and `double` lvalues support prefix and postfix `++` and `--`.
Each form adds or subtracts exactly 1.0 at the operand's own width. Prefix
expressions return the stored value. Postfix expressions return the exact old
payload, including negative-zero and NaN bits, after storing the update.

The same typed path handles direct locals, parameters, and globals as well as
pointer dereferences, fixed-array elements, direct and pointer members, and
members of indexed records. A derived designator is evaluated once. The path
also works in standalone statements and `for` increments. Aggregate values,
incomplete array rows, function pointers, `float4`, and `double2` are not
scalar update targets. The feature-13 gate requires
`[feature13-indirect-update] PASS score=41 once=3 zero=0x80000000`, compiles
`/demos/cupidc/feature13_derived_aot.cc`, runs the resulting ELF, and requires
`[feature13-derived-aot] PASS score=41 once=2 zero=0x80000000` before the same
loaded PID exits.

### Mixed-width function calls

Private CupidC uses one cdecl layout for direct calls and both method-call
forms. Integers, pointers, function pointers, `float`, and the implicit method
`self` value occupy four bytes. A `double` occupies eight bytes with its low
word at the lower stack address. A fixed `float4` or `double2` parameter
occupies one inline 16-byte slot in low-address word order.

Arguments are still evaluated from left to right. The compiler then arranges
their complete words at increasing addresses in source order. Callees use the
same widths when they assign parameter offsets, and callers reclaim the whole
outgoing area. Vector parameters are loaded with `MOVUPS`, so mixed slots may
be packed at four-byte granularity. This private ABI does not promise 16-byte
call-site alignment. Matching vectors return through XMM0. A parameter is an
independent 16-byte copy, and a const parameter cannot be modified.

A fixed SIMD prefix may precede scalar variadic values. SIMD values in the
variadic tail and unprototyped SIMD calls are rejected because no fixed type is
available. A named block-local `T (*name)(parameters)` declaration retains its
fixed types, variadic state, and result. Its indirect call uses the same cdecl
conversions and 4-, 8-, or 16-byte slots as a direct call, including SIMD
arguments and XMM0 results. A free-function or Cupid class method parameter
declared with a direct file-scope function-pointer typedef carries the same
metadata and call path. A declaration-initialized automatic object carries it
too. A file object declared with that typedef carries the metadata as well.
Grouped zero or `((void *)0)` initializes its zero-filled storage. A compatible
defined or later-defined function designator initializes the same slot through
a direct write or data-address patch. Compatible plain assignment stores a
callback, and null clears it. A structure or class field declared through the
typedef or a raw function-pointer declarator keeps the signature through
checked stores, named copies, null checks, clearing, and direct postfix calls.
Direct, nested, and indexed record-array member paths share that behavior and
evaluate the selected designator once. A data-backed raw callback scalar or
one-dimensional array at file scope, block-static scope, or persistent REPL
scope also keeps the signature. Fixed-size automatic raw callback arrays use
cleared local frame storage and keep the same signature. Unsized automatic
arrays, callback array parameters, raw callback arrays in records, multidimensional raw callback
arrays, empty `()`, callback alias chains, and `void *`
pointers remain unsupported or signature-erased. Direct structure and array callback results are
rejected; record-pointer results retain their record identity. Named SIMD
intrinsics continue to lower inline. A plain function initializer or direct
callback argument must match the retained result, record identity, fixed
parameters, and variadic boundary. Casting through `void *` deliberately skips
that comparison. Named local copies follow the same rule. Later function addresses
are fixed up, and a prescan-only signature must match the real definition. A
compatible conditional keeps and checks every callback arm. A represented
integer constant expression that evaluates to zero is valid, including unary,
cast, arithmetic, character, and `sizeof` forms. Runtime zeros and mutable enum
storage remain unproved. Null conditional arms are neutral for explicit
erasure; every non-null object arm must be cast through `void *`. Failed
functions, methods, and complete sources restore emission, patches, control
state, prior function symbols, kernel bindings, and the reused `void(void)`
`__start` thunk. The active ISO callback passes its `uint8_t` entry length to a
declared `uint32_t` slot through this path. `feature13_double.cc` retains its
ten mixed-scalar calls. `feature14_simd.cc` contains distinct direct, named
local callback, typedef-parameter callback, typedef-global callback, automatic
callback, method callback, and typedef-field callback markers. The global and
automatic markers are
`[feature14-callback-global] PASS float4=4 initialized=1 assigned=1`
`cleared=1 calls=2` and
`[feature14-callback-automatic] PASS local=4 method=4 calls=2`. ADR 0301 records
the named local callback foundation, ADR 0303 records typedef parameters, ADR
0306 records global callback storage, ADR 0310 records automatic objects and
Cupid class method parameters, ADR 0313 records direct function initialization
of global callback data, ADR 0319 records direct explicit function addresses,
and ADR 0321 records typedef-backed record and class fields.

A typedef-backed global callback may begin with a compatible defined function
or one defined later in the translation unit. Private CupidC writes a known
address into initialized data immediately and records an absolute data patch
for a later definition. JIT and fixed-address AOT therefore start with the same
callback value. A failed initializer or conflicting later definition rolls the
data patch and provisional signature back with the rest of the program.
Raw and typedef-backed callback fields retain their signatures and support
direct postfix calls. The call path covers fixed and variadic arguments,
represented scalar, pointer, floating, and SIMD results, and nested or indexed
designators evaluated once. A real field takes precedence over same-named
method sugar. Typedef-backed callback field arrays retain the signature through
indexed stores, named copies, and direct calls, with each index evaluated once.
Raw callback scalars and one-dimensional arrays with static storage share the
global initialized-data, absolute-patch, checked store, and typed indexed-call
rules. Fixed-size automatic raw callback arrays use contiguous four-byte frame
slots, are cleared on every declaration, and support brace initialization,
later targets, indexed stores, copies, and calls. Conditional callback
expressions, unsized automatic or parameter raw callback arrays, raw callback
arrays in records, multidimensional raw callback arrays,
alias chains, raw method parameters, and aggregate callback results remain
unsupported. The raw signature pool accepts 32 distinct parameter
signatures. Runtime initialization and assignment accept `&(function)` and
nested grouping. A 33rd distinct signature receives
`too many raw function-pointer signatures`, and a valid retry compiles and runs
in the same state. ADR
0315 records the raw file and parameter boundary, ADR 0321 records the
typedef-backed field boundary, ADR 0324 records grouped runtime addresses, and
ADR 0325 records raw fields and direct postfix field calls, and ADR 0328
records typedef-backed callback field arrays. ADR 0330 records the static
storage raw callback array boundary, and ADR 0351 records fixed automatic
storage.

A fixed `int` or `unsigned int` parameter may also receive a represented
object pointer as one unchanged i386 word. Narrow and floating destinations
remain rejected, and the existing represented pointer-category rule is
unchanged. The unchanged `/lib/cupidc/notepad/ctxt.cc` call to `ctxt_parse_action` reaches
this coercion boundary. The file is an include fragment, and
`/bin/notepad.cc` includes it completely and passes private AOT compilation.
ADR 0230 records the rule and recovery contracts.

### Arrays

Fixed-size arrays, both local (stack-allocated) and global (data section):

```c
// Global arrays - stored in data section
int scores[100];
char buffer[256];
double samples[32];

void main() {
    // Local arrays - stack-allocated
    int arr[10];
    char buf[64];
    float weights[8];

    arr[0] = 42;
    buf[0] = 'A';
    weights[0] = samples[0];
}
```

Array elements are accessed with `arr[i]` and can be assigned with `arr[i] = value`.

Compound assignment also works: `arr[i] += value`, `arr[i] -= value`, `arr[i] *= value`, `arr[i] /= value`.

The private compiler keeps the declared element type on one-, two-, and
three-dimensional fixed `float` and `double` arrays. Global, local,
block-static, and persistent REPL arrays share the same checked allocation and
typed SSE access. Each subscript scales by the remaining row size, and
`sizeof(array[index])` reports that row without evaluating the index.
Depth-one floating pointers retain their pointee width through address
expressions, returns, array-parameter decay, dereference, subscripting, direct
pointer updates, assignment, and floating increment or decrement. Structure
and class objects, their arrays, and their pointers retain scalar floating
fields and one-dimensional fixed floating field arrays. Pointer, index, and
member updates evaluate the derived destination once, and postfix keeps the
old raw payload. Deeper floating pointers, pointer-to-array types, and
assignment through a pointer-valued floating field subscript remain
unsupported.

Fixed `float4` and `double2` arrays with one, two, or three dimensions use a
16-byte vector leaf in global, local, block-static, and persistent REPL
storage. Declared rank remains separate from byte stride, so an inner extent of
one cannot collapse a row into a vector leaf. Outer indexes scale by the
complete remaining row or middle slice. The final access uses unaligned-safe
packed moves, so automatic arrays do not depend on accidental stack alignment.
Plain assignment and `+=`, `-=`, `*=`, and `/=` retain the vector type,
evaluate every index once, and allow `.x`, `.y`, `.z`, or `.w` lane access
where the type permits it. Row and vector `sizeof` keep their complete sizes
without evaluating an index. Incomplete rows are rejected instead of escaping
as untyped pointers. Direct whole vectors and fully indexed leaves support
prefix and postfix `++` and `--`. The update broadcasts an exact one to every
lane, evaluates an indexed destination once, and writes through the retained
address. Prefix returns the new vector. Postfix restores the exact old 128-bit
payload after the store. Const qualification is retained through typedef
aliases. Const direct vectors and fixed-array leaves remain readable. Plain
and arithmetic compound assignment, plus prefix and postfix `++` and `--`, are
rejected before a store. Global, block-static, and persistent REPL direct
vectors use complete 16-byte storage. SIMD pointers, record fields, row values,
lane updates, and computed vector updates remain outside this boundary.
Fixed-prototype direct functions and methods use the cdecl vector boundary
described above. Matching vectors also support direct `+`, `-`, `*`, and `/`
expressions. Every direct operation keeps the written left value in the
machine destination. MIN and MAX intrinsics keep the second operand for NaN
and equal signed-zero inputs. For a both-NaN ADD or MUL, the processor or
emulator may preserve either input payload.
ADR 0294 records this whole-vector update path, and ADR 0299 records fixed SIMD
calls.

Array bounds at file scope and inside structs accept constant integer
expressions, including enum values and simple arithmetic. That keeps
feature-test code like `int table[BASE + EXTRA];` source-compatible
with normal C examples without adding a full C preprocessor.

### Structs

User-defined composite types with named fields:

```c
struct Point {
    int x;
    int y;
};

struct Rect {
    struct Point origin;
    int width;
    int height;
};

typedef struct Pair {
    int left;
    int right;
} Pair;

typedef Pair *PairPointer;

void main() {
    struct Point p;
    p.x = 10;
    p.y = 20;
    print_int(p.x);

    // Heap-allocated structs via pointer
    struct Point *hp = kmalloc(sizeof(struct Point));
    hp->x = 100;
    hp->y = 200;
    print_int(hp->x);
    kfree(hp);
}
```

**Struct features:**
- Up to 64 named struct types, each with up to 32 fields
- Fields use represented integer, floating, pointer, fixed-array, and complete
  nested-record types, subject to the SIMD restrictions below
- Stack-allocated structs (`struct Foo s;`) are zero-initialized
- Heap-allocated structs via `kmalloc(sizeof(struct Foo))`
- Member access with `.` (value) and `->` (pointer)
- Member addresses with `&value.field` and `&pointer->field`; the pointer form
  loads the pointee before applying the field offset
- Chained access: `rect.origin.x`, `ptr->origin.y`
- Fields use their represented alignment; final record allocation rounds to a
  4-byte boundary
- Private JIT, AOT, and persistent REPL source may use anonymous or tagged
  structure typedefs. Alias chains and pointer aliases keep the structure
  layout. Declarations may contain several value or pointer aliases. The
  private typedef table holds sixteen aliases in total.
- One-dimensional fixed-array aliases keep complete storage in automatic,
  global, block-static, structure, class, and persistent REPL declarations.
  Function and method parameters decay to element pointers, while `sizeof`
  keeps the complete array size. Array members preserve complete size and
  record-element identity through direct, pointer, and indexed outer-record
  access.
- Fixed field arrays require a positive count and a checked byte product.
  Padding, cumulative field size, and final allocation alignment stay within
  the signed parser range. A failed REPL line restores every committed record,
  including a forward tag that the rejected line tried to complete.

### sizeof Operator

Compute the size of a type at compile time:

```c
int a = sizeof(int);           // 4
int b = sizeof(char);          // 1
int c = sizeof(struct Point);  // 8 (two ints)

struct Foo *p = kmalloc(sizeof(struct Foo));
```

### Enumerations

Define named integer constants:

```c
enum {
    RED,        // 0
    GREEN,      // 1
    BLUE        // 2
};

enum Colors {
    BLACK = 0,
    WHITE = 15,
    YELLOW = 14
};

void main() {
    int color = RED;       // 0
    int bg = WHITE;        // 15
    print_int(color);
}
```

Enum values are stored as global integers in the data section. Values auto-increment from 0, or can be set explicitly with `= value` (including negative values).

Enum initializers also accept constant integer expressions, so later
declarations can use enum-derived bounds or bit flags.

### C Compatibility Tokens

CupidC is a small single-pass compiler that accepts several common C spellings
used by larger examples and demos:

- storage/qualifier spellings: `extern`, `inline`, `register`, `restrict`, `const`, `volatile`
- wide type spellings: `long`, `short`, `signed`, `unsigned`, `long long`
- attributes: the private in-OS compiler accepts compatibility spellings; the
  shared bootstrap compiler gives `weak`, `section`, `unused`, and `used`
  canonical declaration meaning, and the current checked seed carries all
  four into production. The checked seed also gives `returns_twice` a
  direct-call control-flow meaning
- labels and `goto` for simple local control-flow cases

Most of these are compatibility front-end features, not a promise of
full hosted C semantics. Generated code still targets the 32-bit flat
kernel ABI.

### Self-hosting compiler path

The shared CupidC compiler takes preprocessed C through a typed frontend,
linear IR and an i386 ELF32 emitter. It builds the kernel, Doom, user
programs and the toolchain. Read the [toolchain reference](Cupid-Toolchain-Reference#compile-link-and-inspect-a-program)
for CLI flags and a compile example. [Toolchain bootstrap](Toolchain-Bootstrap)
covers building from checked seeds and rebuilding inside Cupid OS.

Project C sources use `.cc`. Hosted C fixtures select C with `-x c`.
Historical copies under `src/apps/legacy/` stay outside the install glob.

The [capability matrix](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/CAPABILITY-MATRIX.md)
tracks language coverage. See the
[earlier compiler checkpoints](https://github.com/cupidthecat/cupid-os/blob/4db08dc7c81262c73a1c1eef324dd55dd1bc203b/wiki/CupidC-Compiler.md#self-hosting-compiler-path)
for older source cohorts and test results.

### Global Variables

Variables declared outside functions are stored in the data section:

```c
// Scalar globals with optional initializers
int count = 0;
int max_size = 1024;
int error_code = -1;
char *greeting = "Hello";

// Global arrays
int data[256];
char name[64];

// Global struct variables
struct Point origin;

void main() {
    count = 42;
    data[0] = 100;
    origin.x = 10;
    origin.y = 20;
    print(greeting);
}
```

Global variables support:
- Integer and character literal initializers (including negative values)
- String literal initializers (pointer to data section string)
- Arrays of any supported element type
- Struct variables (zero-initialized)
- All operators: `=`, `+=`, `-=`, `*=`, `/=`, `++`, `--`

### Built-in Constants

| Constant | Value | Description |
|----------|-------|-------------|
| `NULL` | 0 | Null pointer constant |
| `true` | 1 | Boolean true |
| `false` | 0 | Boolean false |

### Operators

Full C operator precedence is supported:

| Precedence | Operators | Description |
|-----------|-----------|-------------|
| 10 | `*` `/` `%` | Multiplication, division, modulo |
| 9 | `+` `-` | Addition, subtraction |
| 8 | `<<` `>>` | Bitwise shift |
| 7 | `<` `>` `<=` `>=` | Relational comparison |
| 6 | `==` `!=` | Equality comparison |
| 5 | `&` | Bitwise AND |
| 4 | `^` | Bitwise XOR |
| 3 | `\|` | Bitwise OR |
| 2 | `&&` | Logical AND |
| 1 | `\|\|` | Logical OR |

**Unary operators:** `!` (logical NOT), `~` (bitwise NOT), `-` (negate), `*` (dereference), `&` (address-of), `++` / `--` (increment/decrement)

**Assignment operators:** `=`, `+=`, `-=`, `*=`, `/=`

**Type casts:** `(int)expr`, `(char*)ptr`

### Control Flow

```c
// If/else
if (x > 5) {
    print("big");
} else {
    print("small");
}

// While loop
while (i < 10) {
    i++;
}

// Do-while loop
do {
    process();
    i++;
} while (i < 10);

// For loop
for (int i = 0; i < 10; i++) {
    print_int(i);
}

// Switch/case
switch (cmd) {
    case 'a':
        print("add");
        break;
    case 'd':
        print("delete");
        break;
    default:
        print("unknown");
        break;
}
```

The private compiler tags each breakable control as a loop or switch. `break` exits the innermost control. `continue` finds the nearest loop and removes the saved selector for each switch it crosses. `while` continues at its condition, `do-while` continues at its condition trampoline, and `for` continues at its iteration expression.

CupidC accepts 128 active loop-or-switch control frames and reserves 64 `break` patches per frame. It also accepts 1,024 active statement-parser calls. The next entry fails before further recursion with `control nesting too deep` or `statement nesting too deep`, and a failed REPL evaluation restores both counters. The recursive dispatcher keeps a four-byte checked CupidC frame, while token-heavy simple statements run in a helper that is no longer live across nested statement parsing. The compiler resolves recorded jump patches when each construct ends.

### Functions

Functions use the cdecl calling convention and may declare up to 32 parameters.

```c
int add(int a, int b) {
    return a + b;
}

void main() {
    int result = add(5, 10);
    print_int(result);
}
```

Every program must have a `main()` function - it is the entry point.

Forward references are supported: functions can call other functions that are defined later in the file. The compiler resolves these after parsing is complete.

### String and Character Literals

```c
char* msg = "Hello, CupidOS!\n";
char ch = 'A';
char esc = '\x1B';  // ESC character for ANSI codes
```

#### Escape Sequences

CupidC supports the following escape sequences in string and character literals:

| Escape | Meaning | ASCII Value |
|--------|---------|-------------|
| `\n` | Newline (LF) | 10 |
| `\t` | Tab | 9 |
| `\r` | Carriage return (CR) | 13 |
| `\b` | Backspace | 8 |
| `\\` | Backslash | 92 |
| `\'` | Single quote | 39 |
| `\"` | Double quote | 34 |
| `\0` | Null terminator | 0 |
| `\xNN` | Hexadecimal byte (00-FF) | Variable |

**Hexadecimal Escapes**: The `\xNN` escape sequence allows specifying a byte value in hexadecimal. Both uppercase and lowercase hex digits are supported:

```c
char *red = "\x1B[31m";     // ANSI red color code
print("\x48\x69");          // Prints "Hi" (0x48='H', 0x69='i')
```

String literals are stored in the data section and their address is loaded into registers.

### Comments

```c
// Line comments

/* Block
   comments */
```

### Inline Assembly

Direct x86 assembly inside CupidC functions:

```c
void disable_interrupts() {
    asm {
        cli;
        hlt;
    }
}
```

**Supported instructions:**

| Category | Instructions |
|----------|-------------|
| No operand | `cli`, `sti`, `hlt`, `nop`, `ret`, `iret`, `pushad`, `popad`, `cdq` |
| Register | `push`, `pop`, `inc`, `dec` |
| Reg, Reg/Imm | `mov`, `add`, `sub`, `xor`, `cmp` |
| I/O | `in al, dx` / `out dx, al` |
| Control | `call`, `int` |

Registers: `eax`, `ecx`, `edx`, `ebx`, `esp`, `ebp`, `esi`, `edi`, `al`, `cl`, `dl`, `bl`

---

## Kernel Bindings

CupidC programs can call kernel functions directly. These are pre-registered in the symbol table at compile time:

### Console Output

| Function | Signature | Description |
|----------|-----------|-------------|
| `print` | `void print(char* s)` | Print string to screen |
| `println` | `void println(char* s)` | Print string + newline |
| `putchar` | `void putchar(char c)` | Print single character |
| `print_int` | `void print_int(int n)` | Print integer |
| `print_hex` | `void print_hex(int n)` | Print hex value |
| `clear_screen` | `void clear_screen()` | Clear the display |

### Console Input

| Function | Signature | Description |
|----------|-----------|-------------|
| `getchar` | `int getchar()` | Read a single character from the keyboard (blocking) |

### Memory Management

| Function | Signature | Description |
|----------|-----------|-------------|
| `kmalloc` | `void* kmalloc(int size)` | Allocate memory (kernel heap) |
| `kfree` | `void kfree(void* ptr)` | Free allocated memory |

### String Operations

| Function | Signature | Description |
|----------|-----------|-------------|
| `strlen` | `int strlen(char* s)` | Get string length |
| `strcmp` | `int strcmp(char* a, char* b)` | Compare two strings |
| `strncmp` | `int strncmp(char* a, char* b, int n)` | Compare up to n characters |
| `strcpy` | `char* strcpy(char* dst, char* src)` | Copy string (including null terminator) |
| `strncpy` | `char* strncpy(char* dst, char* src, int n)` | Copy up to n characters (pads with nulls) |
| `strcat` | `char* strcat(char* dst, char* src)` | Concatenate src onto end of dst |
| `strchr` | `char* strchr(char* s, int c)` | Find first occurrence of character c in s |
| `strstr` | `char* strstr(char* haystack, char* needle)` | Find first occurrence of substring |
| `memset` | `void* memset(void* p, int val, int n)` | Fill memory |
| `memcpy` | `void* memcpy(void* dst, void* src, int n)` | Copy memory |
| `memcmp` | `int memcmp(void* a, void* b, int n)` | Compare n bytes of memory |

### Port I/O

| Function | Signature | Description |
|----------|-----------|-------------|
| `outb` | `void outb(int port, int value)` | Write byte to I/O port |
| `inb` | `int inb(int port)` | Read byte from I/O port |

### File System

| Function | Signature | Description |
|----------|-----------|-------------|
| `vfs_open` | `int vfs_open(char* path, int flags)` | Open a file |
| `vfs_close` | `int vfs_close(int fd)` | Close a file |
| `vfs_read` | `int vfs_read(int fd, void* buf, int size)` | Read from file |
| `vfs_write` | `int vfs_write(int fd, void* buf, int size)` | Write to file |
| `vfs_seek` | `int vfs_seek(int fd, int offset, int whence)` | Seek within an open file |
| `vfs_stat` | `int vfs_stat(char* path, void* stat_buf)` | Get file info (size + type) |
| `vfs_readdir` | `int vfs_readdir(int fd, void* dirent)` | Read next directory entry |
| `vfs_mkdir` | `int vfs_mkdir(char* path)` | Create a directory |
| `vfs_unlink` | `int vfs_unlink(char* path)` | Delete a file |
| `vfs_rename` | `int vfs_rename(char* old, char* new)` | Native rename within one mount; cross-mount moves return `EXDEV` |

### Shell Integration

| Function | Signature | Description |
|----------|-----------|-------------|
| `get_args` | `char* get_args()` | Get command-line arguments from the shell |
| `get_cwd` | `char* get_cwd()` | Get current working directory |
| `set_cwd` | `void set_cwd(char* path)` | Set the shell's current working directory |
| `resolve_path` | `void resolve_path(char* input, char* out)` | Resolve a relative path against CWD (out must be 256 bytes) |
| `get_history_count` | `int get_history_count()` | Get the number of entries in shell history |
| `get_history_entry` | `char* get_history_entry(int index)` | Get history entry by offset from newest (0 = most recent) |

### Timer

| Function | Signature | Description |
|----------|-----------|-------------|
| `uptime_ms` | `int uptime_ms()` | Get system uptime in milliseconds |

### RTC (Real-Time Clock)

| Function | Signature | Description |
|----------|-----------|-------------|
| `rtc_hour` | `int rtc_hour()` | Current hour (0-23) |
| `rtc_minute` | `int rtc_minute()` | Current minute (0-59) |
| `rtc_second` | `int rtc_second()` | Current second (0-59) |
| `rtc_day` | `int rtc_day()` | Current day of month (1-31) |
| `rtc_month` | `int rtc_month()` | Current month (1-12) |
| `rtc_year` | `int rtc_year()` | Current year (e.g. 2026) |
| `rtc_weekday` | `int rtc_weekday()` | Day of week (0=Sunday, 6=Saturday) |
| `rtc_epoch` | `int rtc_epoch()` | Seconds since Unix epoch (Jan 1, 1970) |
| `date_full_string` | `char* date_full_string()` | Formatted date: "Thursday, February 6, 2026" |
| `date_short_string` | `char* date_short_string()` | Formatted date: "Feb 6, 2026" |
| `time_string` | `char* time_string()` | Formatted time: "6:32:15 PM" |
| `time_short_string` | `char* time_short_string()` | Formatted time: "6:32 PM" |

### Process Management

| Function | Signature | Description |
|----------|-----------|-------------|
| `yield` | `void yield()` | Yield CPU to scheduler |
| `exit` | `void exit()` | Terminate current process |
| `exec` | `int exec(char* path, char* args)` | Execute a program |
| `process_list` | `void process_list()` | Print all processes (PID, state, name) |
| `process_kill` | `void process_kill(int pid)` | Terminate a process by PID |
| `spawn_test` | `int spawn_test(int count)` | Spawn N test counting processes (max 16), returns count spawned |

### Mount Info

| Function | Signature | Description |
|----------|-----------|-------------|
| `mount_count` | `int mount_count()` | Get the number of mounted filesystems |
| `mount_name` | `char* mount_name(int index)` | Get the filesystem name for mount at index |
| `mount_path` | `char* mount_path(int index)` | Get the mount path for mount at index |

### Diagnostics

| Function | Signature | Description |
|----------|-----------|-------------|
| `memstats` | `void memstats()` | Print heap and physical memory statistics |
| `detect_memory_leaks` | `void detect_memory_leaks(int ms)` | Report allocations older than `ms` milliseconds |
| `heap_check_integrity` | `void heap_check_integrity()` | Walk heap blocks and verify canary values |
| `pmm_free_pages` | `int pmm_free_pages()` | Number of free physical 4 KB pages |
| `pmm_total_pages` | `int pmm_total_pages()` | Total number of physical 4 KB pages |
| `dump_stack_trace` | `void dump_stack_trace()` | Print current call stack (EBP frame chain) |
| `dump_registers` | `void dump_registers()` | Print all CPU registers + EFLAGS |
| `peek_byte` | `int peek_byte(int addr)` | Read one byte from a memory address |
| `print_hex_byte` | `void print_hex_byte(int val)` | Print a byte as 2 hex digits |
| `get_cpu_mhz` | `int get_cpu_mhz()` | CPU frequency in MHz |
| `timer_get_frequency` | `int timer_get_frequency()` | Timer interrupt rate in Hz |
| `process_get_count` | `int process_get_count()` | Number of running processes |

### BMP Image Encoding/Decoding

| Function | Signature | Description |
|----------|-----------|-------------|
| `bmp_get_info` | `int bmp_get_info(char* path, void* info)` | Get BMP dimensions without loading pixels (fills `bmp_info_t`) |
| `bmp_decode` | `int bmp_decode(char* path, int* buf, int size)` | Decode 24-bit BMP to 32bpp XRGB buffer |
| `bmp_encode` | `int bmp_encode(char* path, int* buf, int w, int h)` | Encode 32bpp XRGB buffer to 24-bit BMP file |
| `bmp_decode_to_fb` | `int bmp_decode_to_fb(char* path, int x, int y)` | Decode BMP directly to framebuffer at position |

All BMP functions return `0` on success. Error codes: `-1` (invalid), `-2` (unsupported format), `-3` (I/O error), `-4` (buffer too small).

### gfx2d Image Pool (BMP / PNG / JPEG)

| Function | Signature | Description |
|----------|-----------|-------------|
| `gfx2d_image_load` | `int gfx2d_image_load(char* path)` | Load image from VFS path. Format auto-detected by signature: BMP, PNG, JPEG. Returns image handle (>= 0) or -1. |
| `gfx2d_image_load_mem` | `int gfx2d_image_load_mem(char* buf, int len)` | Decode a PNG or JPEG byte buffer directly (no VFS round-trip). Used by the browser to display network-fetched images. Returns handle or -1. |
| `gfx2d_image_free` | `void gfx2d_image_free(int handle)` | Release an image handle. |
| `gfx2d_image_draw` | `void gfx2d_image_draw(int handle, int x, int y)` | Blit image at (x, y), unscaled. |
| `gfx2d_image_draw_scaled` | `void gfx2d_image_draw_scaled(int handle, int x, int y, int w, int h)` | Blit scaled to (w, h). |
| `gfx2d_image_width` | `int gfx2d_image_width(int handle)` | Image width in pixels. |
| `gfx2d_image_height` | `int gfx2d_image_height(int handle)` | Image height in pixels. |

PNG decoder handles 8-bit color types 0/2/3/6 (gray, RGB, palette, RGBA), filters None/Sub/Up/Average/Paeth, non-interlaced.  JPEG decoder handles SOF0/SOF1 baseline at 8-bit precision, 1- or 3-component images, sub-samplings 1x1/2x1/1x2/2x2, restart markers.  Progressive JPEG, arithmetic coding, 12-bit, and CMYK are rejected.

### File Dialogs

| Function | Signature | Description |
|----------|-----------|-------------|
| `file_dialog_open` | `int file_dialog_open(char* start, char* result, char* ext)` | Open a file. Pass a 512-byte result buffer. Returns 1 on selection, 0 on cancel or a negative error. |
| `file_dialog_save` | `int file_dialog_save(char* start, char* name, char* result, char* ext)` | Choose a save path. Pass a 512-byte result buffer. Returns 1 on confirmation, 0 on cancel or a negative error. |

The `result` buffer must be 128 bytes. Pass `0` for `ext` to show all files.

### VFS Helpers

| Function | Signature | Description |
|----------|-----------|-------------|
| `vfs_read_all` | `int vfs_read_all(char* path, void* buf, int max)` | Read entire file into buffer; returns bytes read or negative error |
| `vfs_write_all` | `int vfs_write_all(char* path, void* buf, int size)` | Write buffer to file (creates/truncates); returns bytes written or negative error |
| `vfs_read_text` | `int vfs_read_text(char* path, char* buf, int max)` | Read text file as null-terminated string; returns string length |
| `vfs_write_text` | `int vfs_write_text(char* path, char* text)` | Write null-terminated string to file; returns bytes written |

### Block Cache

| Function | Signature | Description |
|----------|-----------|-------------|
| `blockcache_sync` | `int blockcache_sync()` | Flush dirty cache blocks and report device failure |
| `blockcache_stats` | `void blockcache_stats()` | Print cache hit/miss statistics |

### Serial Log Control

| Function | Signature | Description |
|----------|-----------|-------------|
| `set_log_level` | `void set_log_level(int level)` | Set log level (0=debug, 1=info, 2=warn, 3=error, 4=panic) |
| `get_log_level_name` | `char* get_log_level_name()` | Current log level as a string |
| `print_log_buffer` | `void print_log_buffer()` | Print the circular log buffer contents |

### Crash Testing

| Function | Signature | Description |
|----------|-----------|-------------|
| `kernel_panic` | `void kernel_panic(char* msg)` | Trigger a kernel panic with message |
| `crashtest_nullptr` | `void crashtest_nullptr()` | Dereference NULL pointer |
| `crashtest_divzero` | `void crashtest_divzero()` | Divide by zero |
| `crashtest_overflow` | `void crashtest_overflow()` | Overflow heap buffer (canary detection) |
| `crashtest_stackoverflow` | `void crashtest_stackoverflow()` | Allocate 64 KB on stack (page fault) |

### Networking - BSD sockets

Ports passed to / returned from these calls are network byte order - wrap
literals in `htons()`. See [Networking](Networking) for full protocol
details.

| Function | Signature | Description |
|----------|-----------|-------------|
| `socket` | `int socket(int type)` | `2`=TCP, `1`=UDP. Returns fd or negative error |
| `bind` | `int bind(int fd, U32 ip, U16 port)` | `ip=0` for INADDR_ANY |
| `listen` | `int listen(int fd, int backlog)` | Mark TCP socket passive |
| `accept` | `int accept(int fd, U32 *peer_ip, U16 *peer_port)` | Block until incoming SYN completes 3-way handshake |
| `connect` | `int connect(int fd, U32 ip, U16 port)` | Block until ESTABLISHED, refused, or 30 s timeout |
| `send` / `recv` | `int send(int fd, void *buf, U32 len)` / `recv(...)` | Stream I/O on TCP socket |
| `sendto` / `recvfrom` | `int sendto(int fd, void *buf, U32 len, U32 ip, U16 port)` / `recvfrom(...)` | UDP datagram I/O |
| `close` | `int close(int fd)` | Tear down socket (FIN handshake for TCP) |
| `dns_resolve` | `int dns_resolve(char *name, U32 *ip_out)` | UDP/53 A-record lookup, 16-entry cache |
| `htons` / `ntohs` | `U16 htons(U16)` / `U16 ntohs(U16)` | 16-bit byte swap |
| `htonl` / `ntohl` | `U32 htonl(U32)` / `U32 ntohl(U32)` | 32-bit byte swap |
| `IP_PROTO_ICMP` / `IP_PROTO_UDP` / `IP_PROTO_TCP` | `U32 IP_PROTO_TCP()` | Constants exposed as 0-arg getters |

### Networking - interface info & raw protocol

| Function | Signature | Description |
|----------|-----------|-------------|
| `net_get_ip` | `U32 net_get_ip()` | Local IPv4 of the primary NIC |
| `net_get_gateway` | `U32 net_get_gateway()` | Default gateway IPv4 |
| `net_get_dns` | `U32 net_get_dns()` | DNS server IPv4 |
| `net_get_mask` | `U32 net_get_mask()` | Subnet mask |
| `net_get_mac` | `void net_get_mac(U8 *out)` | Fills 6-byte MAC |
| `net_link_up` | `U32 net_link_up()` | 1 if link up, else 0 |
| `net_rx_packets` / `net_tx_packets` | `U32` | Counters since boot |
| `net_rx_drops` / `net_tx_errors` | `U32` | Error counters |
| `ip_parse` | `int ip_parse(char *s, U32 *out)` | `"a.b.c.d"` -> uint32 |
| `ipv4_send` | `int ipv4_send(U32 dst, U8 proto, U8 *payload, U32 plen)` | Build + send raw IPv4 (auto-fragments) |
| `arp_resolve` | `int arp_resolve(U32 ip, U8 *mac_out)` | Blocking resolve, 500 ms timeout |
| `arp_dump` | `void arp_dump()` | Print cache to serial |
| `arp_get_entries` | `int arp_get_entries(U32 *ips, U8 macs[][6], int max)` | Bulk read |
| `icmp_send_echo` | `int icmp_send_echo(U32 dst, U16 id, U16 seq, U32 paylen)` | Send echo request |
| `icmp_wait_reply` | `int icmp_wait_reply(U32 src, U16 id, U16 seq, U32 timeout_ms)` | Block for matching reply |
| `udp_send_raw` | `int udp_send_raw(U32 dst, U16 sport, U16 dport, U8 *data, U32 len)` | One-shot UDP datagram |

### Block devices (ATA / loopdev / USB-MSC)

| Function | Signature | Description |
|----------|-----------|-------------|
| `blkdev_count` | `int blkdev_count()` | Number of registered block devices |
| `blkdev_read` | `int blkdev_read(int idx, U32 lba, U32 count, void *buf)` | Read N sectors from blkdev[idx] |
| `blkdev_write` | `int blkdev_write(int idx, U32 lba, U32 count, void *buf)` | Write N sectors |
| `ata_read_sectors` | `int ata_read_sectors(U8 drive, U32 lba, U8 count, void *buf)` | Direct ATA read (drive 0 = master) |
| `ata_write_sectors` | `int ata_write_sectors(U8 drive, U32 lba, U8 count, void *buf)` | Direct ATA write |

### Keyboard, serial, PIT - direct driver access

| Function | Signature | Description |
|----------|-----------|-------------|
| `keyboard_read_event` | `bool keyboard_read_event(key_event_t *out)` | Pop one event (returns false if queue empty) |
| `keyboard_inject_scancode` | `void keyboard_inject_scancode(U8 sc)` | Synthesize a make/break scancode |
| `keyboard_get_shift` / `_ctrl` / `_alt` / `_caps_lock` | `bool` | Modifier-key state |
| `serial_read_char` | `int serial_read_char()` | Non-blocking COM1 RX, returns -1 if empty |
| `serial_write_char` | `void serial_write_char(char c)` | One byte to COM1 |
| `serial_write_string` | `void serial_write_string(char *s)` | NUL-terminated string |
| `serial_has_rx` | `int serial_has_rx()` | 1 if a byte is pending |
| `pit_set_frequency` | `void pit_set_frequency(U32 channel, U32 hz)` | Reprogram PIT channel |
| `timer_delay_us` | `void timer_delay_us(U32 us)` | TSC-based busy delay |

### PCI introspection (by index)

`idx` ranges from 0 to `pci_device_count()-1`. The kernel hides the
opaque `pci_device_t *` behind these index-based getters.

| Function | Returns |
|---|---|
| `pci_device_count()` | Number of PCI devices found at boot |
| `pci_get_vendor(idx)` | 16-bit vendor ID |
| `pci_get_device_id(idx)` | 16-bit device ID |
| `pci_get_class(idx)` | Packed `class<<16 | sub<<8 | prog_if` |
| `pci_get_irq(idx)` | IRQ line from PCI config space |
| `pci_get_bar(idx, bar)` | BAR value, `bar` = 0..5 |
| `pci_bar_is_mmio(idx, bar)` | 1 if MMIO, 0 if I/O port |
| `pci_enable_bus_master(idx)` | Set bus-master bit in command register |

### SMP / LAPIC / paging / PMM

> Misusing these functions can deadlock or corrupt the kernel. Use
> `bkl_lock` and `bkl_unlock` when the operation must be atomic with respect to
> other CPUs.

| Function | Signature | Description |
|----------|-----------|-------------|
| `lapic_get_id` | `U32 lapic_get_id()` | Local APIC ID of the calling CPU |
| `lapic_eoi` | `void lapic_eoi()` | End-of-interrupt (only call from a real ISR) |
| `bkl_lock` / `bkl_unlock` | `void bkl_lock()` / `bkl_unlock()` | Big kernel lock - recursive ticket spinlock, IRQ-save |
| `paging_map_mmio` | `void paging_map_mmio(U32 phys, U32 size)` | Identity-map a physical region with PWT|PCD bits |
| `pmm_alloc_page` | `void *pmm_alloc_page()` | Allocate one 4 KB physical page |
| `pmm_free_page` | `void pmm_free_page(void *page)` | Return a page to the PMM |

---

## Examples

### Hello World

```c
void main() {
    println("Hello from CupidC!");
}
```

### Fibonacci

```c
int fib(int n) {
    if (n <= 1) return n;
    return fib(n - 1) + fib(n - 2);
}

void main() {
    for (int i = 0; i < 10; i++) {
        print_int(fib(i));
        print(" ");
    }
    print("\n");
}
```

### Working with Pointers

```c
void swap(int* a, int* b) {
    int tmp = *a;
    *a = *b;
    *b = tmp;
}

void main() {
    int x = 10;
    int y = 20;
    swap(&x, &y);
    print_int(x);   // 20
    print(" ");
    print_int(y);   // 10
    print("\n");
}
```

### Direct Hardware Access

```c
void main() {
    // Write 'A' to COM1 serial port
    outb(0x3F8, 65);

    // Read keyboard scancode
    int code = inb(0x60);
    print_hex(code);
    print("\n");
}
```

### Inline Assembly

```c
void main() {
    int result;

    asm {
        mov eax, 42;
    }

    // EAX now contains 42
    print("The answer is: ");
    print_int(42);
    print("\n");

    // Disable then re-enable interrupts
    asm {
        cli;
        sti;
    }
}
```

### Array Manipulation

```c
void main() {
    int arr[5];

    for (int i = 0; i < 5; i++) {
        arr[i] = i * i;
    }

    for (int i = 0; i < 5; i++) {
        print_int(arr[i]);
        print(" ");
    }
    print("\n");
}
```

### String Processing

```c
void main() {
    char* msg = "CupidOS";
    int len = strlen(msg);

    print("String: ");
    print(msg);
    print("\nLength: ");
    print_int(len);
    print("\n");
}
```

### File I/O

```c
void main() {
    int fd = vfs_open("/home/hello.txt", 0);
    if (fd < 0) {
        println("Cannot open file");
        return;
    }

    char buf[128];
    int n = vfs_read(fd, buf, 127);
    if (n > 0) {
        buf[n] = 0;
        println(buf);
    }

    vfs_close(fd);
}
```

---

## Common Patterns

### Parsing Command-Line Arguments

Programs receive arguments as a single string via `get_args()`. To parse multiple space-separated arguments, use a token parsing function:

```c
// Parse a single token from a string
int parse_token(char *str, int start, char *out, int maxlen) {
    int i = start;

    // Skip leading spaces
    while (str[i] == ' ' || str[i] == '\t') {
        i = i + 1;
    }

    // Check if end of string
    if (str[i] == 0) {
        out[0] = 0;
        return 0;
    }

    // Copy token until space or end
    int j = 0;
    while (str[i] != 0 && str[i] != ' ' && str[i] != '\t' && j < maxlen - 1) {
        out[j] = str[i];
        i = i + 1;
        j = j + 1;
    }
    out[j] = 0;

    return i - start;
}

// Usage example
void main() {
    char *args = (char*)get_args();
    char token[256];
    int pos = 0;

    while (1) {
        int len = parse_token(args, pos, token, 256);
        if (len == 0) break;  // No more tokens

        print("Token: ");
        print(token);
        print("\n");

        pos = pos + len;
    }
}
```

This pattern is used in commands like `rm` to handle multiple file arguments.

### Error Handling with VFS

VFS functions return negative error codes on failure. Check return values and report a specific error:

```c
int fd = vfs_open(path, 0);
if (fd < 0) {
    print("Error opening file: ");
    print(path);
    print("\n");
    return;
}

// Use file...
vfs_close(fd);
```

Common VFS error codes:
- `-2`: No such file or directory (ENOENT)
- `-13`: Permission denied (EACCES)
- `-21`: Is a directory (EISDIR)

### Using ANSI Colors

Use hexadecimal escape sequences to embed ANSI color codes:

```c
void main() {
    char *red = "\x1B[31m";
    char *green = "\x1B[32m";
    char *reset = "\x1B[0m";

    print(red);
    print("Error: ");
    print(reset);
    print("Something went wrong\n");

    print(green);
    print("Success!\n");
    print(reset);
}
```

Common ANSI codes:
- `\x1B[0m` - Reset all attributes
- `\x1B[31m` - Red text
- `\x1B[32m` - Green text
- `\x1B[33m` - Yellow text
- `\x1B[34m` - Blue text
- `\x1B[35m` - Magenta text
- `\x1B[36m` - Cyan text
- `\x1B[95m` - Bright magenta

---

## Compiler Architecture

### Pipeline

The shell compiler emits i386 machine code as it parses a translation unit.

```text
[Source .cc]
     |
     v
[Expand includes and directives]        cupidc_lex.cc
     |
     v
[Tokenize]                              cupidc_lex.cc
     |
     v
[Parse and select operand types]        cupidc_parse.cc and parser/
     |
     v
[Emit arithmetic and conversions]       cupidc_elf.cc
     |
     v
[Resolve calls, pointers and labels]    cupidc_elf.cc
     |
     +--> [JIT runs from memory]        cupidc.cc
     |
     +--> [AOT saves an ELF32 file]     cupidc_elf.cc
```

### Source Files

| File | Role |
|------|------|
| `cupidc.h` | Tokens, types, limits, compiler state, and public API |
| `cupidc.cc` | Load source, start the compiler and manage the REPL |
| `bindings/cupidc_bindings.cc` | Register kernel functions and build typed signatures |
| `bindings/cupidc_desktop.cc` | Register graphics, desktop and input calls |
| `bindings/cupidc_bindings.h` | Share registration helpers between the two modules |
| `cupidc_lex.cc` | Source expansion, token scanning, lookahead and numeric literals |
| `cupidc_parse.cc` | Parse a whole program or a REPL line |
| `parser/cupidc_types.cc` | Resolve type names, field offsets and sizes |
| `parser/cupidc_expressions.cc` | Parse operators and track result types |
| `parser/cupidc_statements.cc` | Compile blocks, loops, branches and returns |
| `parser/cupidc_symbols.cc` | Look up names and restore definitions after errors |
| `cupidc_elf.cc` | i386 arithmetic, conversions, data layout, fixups and ELF32 output |

Each compiler session keeps its own expression state and rollback records.
When a REPL submission fails, the shell can restore earlier definitions
without changing another session. See the [parser files](https://github.com/cupidthecat/cupid-os/tree/bootstrap/cupid-self-hosting/src/kernel/lang/cupidc/parser)
for calls, callbacks, assignments and inline assembly.

An anonymous record has its own layout. In
`typedef struct { int x; int y; } Point;`, the name `Point` is an alias.
The declaration leaves the tag `struct Point` available for a separate type.

### Lexer

The lexer (`cupidc_lex.cc`) recognizes a broader set than the short list below; these are representative groups:

- **Types and declarations:** C integer spellings, Cupid aliases, `float`, `double`, `float4`, `double2`, pointers, structures, classes, enums, qualifiers, storage classes, and function-pointer declarators
- **Control and expressions:** selection and loop keywords, `switch`, `goto`, inline `asm`, `new`, `del`, the full operator token set, `?:`, member access, and ellipsis
- **Literals:** decimal and hexadecimal integers, floating literals with fractions, exponents, or an `f` suffix, strings, and character literals
- **Names and punctuation:** identifiers plus the usual C delimiters

Whitespace, `//` comments, and `/* ... */` comments are skipped.

### Parser & Code Generator

The recursive-descent parser emits code as it reads each expression.
For example, `x / y` and `x /= y` call the same integer encoder once the
parser has chosen signed or unsigned division. The assignment also stores
the result in `x`. The encoder checks that a four-byte field fits before
writing any of it. A full buffer stops compilation with `code section overflow`.

**Key parsing functions:**

| Function | Purpose |
|----------|---------|
| `cc_parse_program()` | Top-level: parse functions and globals |
| `cc_parse_function()` | Function definition with prologue/epilogue |
| `cc_parse_statement()` | Statement dispatch (if, while, for, return, etc.) |
| `cc_parse_expression()` | Operator precedence climbing |
| `cc_parse_primary()` | Atoms: numbers, strings, identifiers, unary ops |
| `cc_parse_asm_block()` | Inline assembly parsing and encoding |

**Code generation pattern:**

- Integer and pointer expressions use `EAX`; scalar floating and SIMD expressions use XMM registers, normally `XMM0`
- Unary plus preserves an arithmetic scalar. Unary minus uses `NEG EAX` for
  `char` and `int`, or flips only the IEEE-754 sign bit in XMM0 for `float`
  and `double`. Other operand types receive a specific diagnostic.
- Integer binary operations use the stack with `EAX` and `EBX`; floating and vector operations use XMM registers and explicit spills when needed
- Direct calls, stored function-pointer calls, and methods use four-byte
  scalar or pointer slots and eight-byte `double` slots. They preserve
  left-to-right evaluation, arrange complete words in source order, and clean
  the exact outgoing size. Floating results use the private compiler's XMM
  return path.
- Locals use `[EBP - offset]`, parameters use `[EBP + offset]`, and globals live in the data region
- Fixed floating arrays keep their scalar type and remaining row stride through
  one, two, or three dimensions. Leaf subscripts move values through XMM
  registers, and indexed arithmetic compound assignment uses the matching
  scalar SSE operation.
- Depth-one floating pointers retain their pointee width through declarations,
  address expressions, returns, function and method array parameters,
  dereference, subscripting, direct pointer updates, and assignment. Floating
  fields keep the same behavior through structure or class objects, arrays,
  and pointers.
- General `sizeof(expression)` parses its operand without keeping code, data,
  symbol, or stack side effects. An indexed multidimensional array reports the
  complete remaining row instead of its scalar leaf width.
- Direct functions, methods, named block-local callbacks, and free-function
  parameters declared with a direct file-scope callback typedef retain parsed
  fixed parameter types. Calls
  convert represented integer, `char`, `float`, and `double` arguments to the
  declared slot type before laying out cdecl words. A parsed variadic tail
  widens `float` to `double` and promotes `char` to `int`. Signature-erased
  function-pointer calls, kernel bindings, and calls without fixed parameter
  metadata retain source-width slots. Represented pointer categories and
  integer null forms can fill a known pointer slot.
- Character operands undergo integer promotion in integer arithmetic and use
  the integer conversion opcodes for floating arithmetic, assignment, casts,
  and known fixed calls.
- Each primary expression starts with fresh subscript metadata. Fixed array
  symbols, address expressions, pointer casts, and `new` results publish their
  own known stride instead of inheriting one from a previous expression.
- Decimal `float` and `double` tokens use a fixed 1536-bit integer workspace.
  The converter rounds the exact ratio once to nearest with ties to even. An
  `f` or `F` suffix selects binary32 before rounding. It covers subnormals,
  finite limits, infinity, and signed zero. Numeric tokens may contain up to
  95 characters including a suffix. Longer tokens and missing exponent digits
  receive focused diagnostics, and parser recovery keeps the first one.
- Decimal and hexadecimal integer tokens accumulate in `uint32_t`. They reject
  values above `UINT32_MAX`, require at least one hexadecimal digit, and count
  `u` or `U` inside the 95-character token limit. Signed constant-expression
  arithmetic checks every operation; an unsigned operand wraps modulo `2^32`.
- Fixed arrays, records, globals, persistent REPL declarations, and automatic
  frames check their complete size before reservation. One cumulative frame
  path covers arrays, records, SIMD values, scalars, multi-declarator
  statements, and function pointers.
- Adjacent C string tokens are written directly to one data object. Each token
  may decode to at most 1,023 bytes, but the joined value can use the remaining
  8 MiB private data section. Automatic expressions, file-scope pointer
  initializers, and persistent REPL declarations share this path. An overlong
  token or a joined value that exhausts the data section fails without
  publishing a truncated string.

[ADR 0189](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0189-preserve-floating-values-in-private-cupidc-unary-signs.md)
records the unary-sign decision, signed-zero evidence, useful type failure,
and same-REPL recovery.

[ADR 0198](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0198-layout-private-cupidc-mixed-width-calls.md)
records the private scalar cdecl slot widths, shared call layout, parameter
offsets, cleanup, and guest evidence.

[ADR 0210](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0210-use-native-binary64-browser-numbers.md)
records typed private floating arrays and the Browser binary64 path that
requires them.

[ADR 0215](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0215-type-private-floating-lvalues.md) records typed
floating pointers, multidimensional arrays, record fields, array-parameter
decay, and unevaluated row sizes in the private compiler.

[ADR 0273](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0273-update-private-derived-floating-lvalues.md)
records one-time destination evaluation and exact postfix results for pointer,
index, and member floating updates in the private compiler.

[ADR 0216](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0216-private-simd-arrays-and-operators.md) records
matching packed arithmetic, one-dimensional fixed SIMD arrays, observable
operand order, and the remaining private compiler boundary.

[ADR 0257](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0257-descend-private-multidimensional-simd-arrays.md)
records two-dimensional and three-dimensional SIMD storage, checked row
descent, unevaluated row sizes, and complete-subscript assignment.

[ADR 0299](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0299-pass-private-simd-values-through-cdecl.md) records
the fixed-prototype 16-byte stack slots, XMM0 returns, and the unsupported
metadata-free call boundaries.

[ADR 0217](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0217-round-private-decimal-literals-exactly.md) records
the integer decimal converter, target-width rounding, token boundary, and
diagnostic recovery.

[ADR 0218](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0218-extend-browser-numbers-and-private-strings.md)
records the Browser primitive-number lane and the adjacent private C strings
needed by its active self-test.

[ADR 0219](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0219-support-private-tagged-struct-typedefs.md) records
tagged structure typedefs, checked private allocation arithmetic, integer
constant rules, member addresses, and persistent REPL record rollback.

### Symbol Table

Symbols are stored in a 4,096-entry flat array and searched backward so that locals shadow globals:

| Kind | Description | Storage |
|------|-------------|---------|
| `SYM_LOCAL` | Local variable | `[EBP - offset]` |
| `SYM_PARAM` | Function parameter | `[EBP + offset]` |
| `SYM_FUNC` | User-defined function | Code offset |
| `SYM_KERNEL` | Kernel binding | Absolute address |
| `SYM_GLOBAL` | Global variable | Data section address |

### Memory Layout

```
JIT Mode:
  0x02200000 - 0x022FFFFF  Code region (1 MB)
  0x02300000 - 0x02AFFFFF  Data region (8 MB strings/globals)

AOT Mode:
  0x01100000 - 0x011FFFFF  Code segment
  0x01200000 - 0x019FFFFF  Data segment
  Code begins at file offset 0x80 in a fixed-address ELF32 executable
```

The AOT writer emits one executable `PT_LOAD` when the program has no data. It
adds the writable data `PT_LOAD` only when the data size is nonzero. Code keeps
the advertised file offset in both layouts. AOT remains a fixed-address,
single-translation-unit writer rather than a relocatable object producer.

### Forward References

When the parser encounters a call to an undefined function, it emits a placeholder `call` instruction and records a **patch entry**. After the entire program is parsed, `cc_parse_program()` resolves all forward references by patching the `call` targets with the correct addresses.

---

The shell compiler accepts `buffer->data[i] = value` when the field points
to an object. It uses the element size for the address and evaluates the
index once. In both JIT and AOT builds, `#undef main` after an include
restores the name for a test program's own entry point.

In shell CupidC, a `#exe` block runs once before JIT entry. AOT skips the
block and warns once. Both modes compile code after the closing brace,
including on the same line. An open block at the end of a source file or
header is a preprocessing error.

Shell identifiers can be up to 95 bytes long. Object-like macros accept
up to 255 replacement bytes. Each compilation tracks up to 64 distinct
paths marked with `#pragma once`. A longer name or value, or a 65th
marked file, stops compilation.

Start and end each `#ifdef` or `#ifndef` in the same file. An included
header can use macros from its caller and define macros for later lines.
Each conditional group allows one `#else`. Write one quoted path after
`#include`. An empty header is valid.

## Limitations

- Each invocation has a 1 MiB code buffer, an 8 MiB data/string buffer, and a 1 MiB preprocessor-output ceiling.
- Compiler state allows 4,096 symbols, 256 locals per function, 32 parameters, 4,096 forward patches, 1,024 functions, 64 structures, and 32 fields per structure.
- The private preprocessor supports quoted includes, `#pragma once`, object-like `#define`, `#undef`, `#ifdef`, `#ifndef`, `#else`, `#endif`, and Cupid `#exe`. Function-like macros and general `#if` expressions are not implemented.
- One preprocessed translation unit is compiled per invocation. AOT writes a fixed-address ELF32 executable directly; it does not produce separate relocatable objects for a later link.
- Programs use Cupid OS kernel bindings rather than a general hosted C standard library.
- Variadic declarations and definitions parse, but compiled CupidC code cannot yet traverse unnamed arguments.
- Direct code generation has no optimization pass.
- Numeric tokens are limited to 95 characters including a suffix. Integer
  literals are limited to the represented `uint32_t` range. Hexadecimal
  floating and `long double` literals are not implemented by the private
  compiler.
- One decoded string token is limited to 1,023 bytes. Adjacent tokens can fill
  the private data section, but wide strings and literal pooling are not
  implemented.
- Floating pointer depth greater than one, pointer-to-array types, and
  assignment through a pointer-valued floating field subscript remain
  unsupported. Indirect integer `++` and `--` also remain outside the private
  compiler boundary.
- SIMD pointers, SIMD record fields, allocation with `new`, SIMD array
  parameters, and row values remain unsupported. SIMD values cross fixed
  direct function, method, named local callback, and direct callback-typedef
  parameter boundaries. Variadic tails, unprototyped calls, and
  signature-erased function pointers remain rejected.
- Callback signature metadata covers named block-local declarators and direct
  file-scope function-pointer typedefs used by free-function parameters, Cupid
  class method parameters, declaration-initialized automatic objects, and file
  objects. Structure and class fields declared through those typedefs or raw
  function-pointer declarators retain the signature for checked stores, named
  copies, null checks, clearing, and direct postfix calls. Nested and indexed
  record-array member paths evaluate the selected designator once.
  Typedef-backed callback field arrays retain the signature through indexed
  stores, named copies, and direct calls. Raw callback scalars and
  one-dimensional arrays at file scope, block-static scope, or persistent REPL
  scope retain the same signature in data-backed storage. Arrays accept fixed
  counts or infer a count from a nonempty braced initializer. Fixed-size
  automatic raw callback arrays use cleared four-byte frame slots and retain
  their signature through brace initialization, indexed stores, copies, and
  calls. Unsized automatic arrays, callback array parameters, raw arrays in
  records, multidimensional raw arrays, callback alias chains, aggregate
  results, and arbitrary computed callback expressions remain unrepresented.
  Static callback storage accepts null or a compatible
  defined or later-defined function designator; fixed-array elements not named
  by an initializer stay zero.
  Private JIT and fixed-address AOT write or patch the function address in
  initialized data before execution.

The private compiler implements a broader runtime floating and SIMD language.
The hosted self-hosting path converts between `float` and `double`, evaluates
matching or mixed floating arithmetic and all six comparisons, selects
matching or mixed floating conditional arms, and converts every represented
signed or unsigned integer through 64 bits to either floating width through
casts and assignment conversion. Runtime arithmetic, all six comparisons, and
conditional selection apply the same usual arithmetic conversions. Only the
selected integer arm of a conditional converts. Inputs through four bytes use
SSE; wide inputs use x87 `FILD` and the unsigned correction before the result
is stored at its C width. The path stores
`+=`, `-=`, `*=`, and `/=` results at the left width. Prefix and postfix `++`
and `--` work on
modifiable non-atomic lvalues. Each update evaluates its destination once and
adds or subtracts exact-width `1.0`. A postfix expression returns the original
raw payload, including negative-zero or NaN bits. It also carries existing
`double` values and
source `float` values promoted to `double` through ellipsis and unprototyped
calls and supports `va_arg(double)`. Decimal constants, represented integer
conversions, mixed integer and floating arithmetic, and comparisons use the
public SSE path. Static initializers use the integer-only IEEE evaluator
described above. Non-atomic `long double` values use x87 80-bit
transport for bounded finite normal decimal `L` tokens, floating-width
conversions, unary plus and minus, all four
arithmetic operators, twelve-byte direct and indirect fixed, variadic, and
unprototyped arguments, function returns, direct and indirect call results,
and `va_arg(long double)`. Runtime truth, structured conditions, and `_Bool`
conversion cover `float`, `double`, and automatic `long double`. Runtime
arithmetic, comparisons, and conditional selection convert every represented
value integer and enum to `long double`. Operations that mix an eight-byte
integer with `float` or `double`, atomic and `long double` updates,
long-double decimal ratios beyond the bounded parser and SIMD remain open in
the hosted path. Static long-double
arithmetic folds with integer-only 128-bit intermediates.
Static long-double
truth, comparisons, short-circuit logic, conditional selection, and
floating-width conversion fold into target data. Runtime integer conversions
involving `long double` cover all signed and unsigned i386 widths.

---

## Shell Commands

| Command | Usage | Description |
|---------|-------|-------------|
| `cupidc` | `cupidc <file.cc>` | JIT compile and execute a CupidC source file |
| `ccc` | `ccc <file.cc> -o <output>` | AOT compile to ELF32 binary |

---

## User Programs (TempleOS-style)

The shell discovers CupidC programs in `/bin/` and `/home/bin/`. Programs added to `/home/bin/` can run without rebuilding the kernel.

### How It Works

When you type a command the shell doesn't recognize, it searches in order:

1. `/bin/<cmd>` - ELF/CUPD binary in ramfs
2. `/bin/<cmd>.cc` - CupidC source in ramfs (JIT compiled)
3. `/home/bin/<cmd>` - ELF binary on disk
4. `/home/bin/<cmd>.cc` - CupidC source on disk (JIT compiled)

The shell JIT-compiles a discovered `.cc` file before running it.

### Example: `mv` (Move/Rename Files)

The `mv` command is a CupidC user program at `/bin/mv.cc`:

```
> mv old.txt new.txt        # rename a file
> mv report.txt /tmp/       # move into a directory
> mv /home/a.txt /home/b/   # absolute paths
```

Source (`src/apps/commands/files/mv.cc`):

```c
// mv.cc - move/rename files for CupidOS

void resolve_path(char *out, char *path) {
    int i = 0;
    if (path[0] == '/') {
        while (path[i]) { out[i] = path[i]; i = i + 1; }
        out[i] = 0;
        return;
    }
    char *cwd = (char*)get_cwd();
    int ci = 0;
    while (cwd[ci]) { out[i] = cwd[ci]; i = i + 1; ci = ci + 1; }
    if (i > 1) { out[i] = '/'; i = i + 1; }
    int pi = 0;
    while (path[pi]) { out[i] = path[pi]; i = i + 1; pi = pi + 1; }
    out[i] = 0;
}

void main() {
    char *args = (char*)get_args();
    // ... parse source and dest, resolve paths,
    // check if dest is a directory, call vfs_rename()
}
```

Key patterns used:
- `get_args()` - retrieve shell arguments
- `get_cwd()` - resolve relative paths
- `vfs_stat()` - check if destination is a directory
- `vfs_rename()` - perform the move

### Writing Your Own Program

See the [User Programs](User-Programs) page for a complete guide.

---

## Workflow

1. Write a `.cc` source file using the `ed` editor:
   ```
   > ed /home/hello.cc
   a
   void main() {
       println("Hello from CupidC!");
   }
   .
   w
   q
   ```

2. Run it with JIT compilation:
   ```
   > cupidc /home/hello.cc
   Hello from CupidC!
   ```

3. Or compile to a persistent binary:
   ```
   > ccc /home/hello.cc -o /home/hello
   Compiled: 42 bytes code, 20 bytes data
   Written to /home/hello
   > exec /home/hello
   Hello from CupidC!
   ```

---

## Comparison with HolyC

CupidC draws direct inspiration from TempleOS's HolyC:

| Feature | HolyC (TempleOS) | CupidC (cupid-os) |
|---------|-------------------|--------------------|
| Execution | JIT compiled | JIT + AOT (ELF) |
| Architecture | x86-64 | x86-32 |
| Privilege | Ring 0 | Ring 0 |
| Types | Full C types + classes | int, char, void, bool, pointers, arrays, structs |
| Enums | Yes | Yes |
| Inline ASM | Yes | Yes |
| Port I/O | Direct access | `inb()`/`outb()` builtins |
| Hardware access | Full | Full |
| Structs | Yes | Yes |
| Classes | Yes | No |
| Preprocessor | `#include` | No |

## Shell REPL

The normal shell prompt includes a TempleOS-style CupidC REPL.
The shell tries to compile each line as CupidC first and only falls back to normal
command dispatch when REPL parsing or compilation fails. TempleOS's
`ExeCmdLine()`, `LexStmt2Bin()`, and `CmdLinePmt()` are the design references.

### Prompt behavior

- End statements and expressions with semicolons, HolyC-style.
- Zero-argument REPL functions can be invoked as `Foo;`.
- Multi-line blocks stay open until braces balance.
- The next prompt shows the elapsed execution time.
- Expression results are surfaced as TempleOS-style `ans`.
- Forward-call fixups persist across prompt entries, so later function
  definitions can resolve earlier REPL-defined callers.

Example:

```c
/home> U32 x = 7;
/home> x + 5;
0.001s ans=0x0000000C=12
/home> ans;
0.000s ans=0x0000000C=12
/home> U32 Add(U32 a, U32 b) {
..>   return a + b;
..> }
/home> Add(2, 3);
0.000s ans=0x00000005=5
```

### Fallback behavior

These inputs resolve as shell commands because they are not valid CupidC REPL input:

```text
help
ls /home
```

### Resetting REPL state

Use:

```text
reset
```

This clears persistent REPL variables, functions, structs, typedefs, and `ans`.

## Bootstrap records

The installed Linux and Windows seeds each carry CupidC, CupidASM,
CupidDis, CupidLD, CupidObj and CupidBuild. Run `make verify-bootstrap-seed`
or `make verify-windows-bootstrap-seed` to check the corresponding set.
[Rebuild from checked seeds](Toolchain-Bootstrap#rebuild-from-checked-seeds)

The [earlier checked-seed proof](https://github.com/cupidthecat/cupid-os/blob/4db08dc7c81262c73a1c1eef324dd55dd1bc203b/wiki/CupidC-Compiler.md#earlier-checked-seed-proof)
and [59-input manifests](https://github.com/cupidthecat/cupid-os/blob/4db08dc7c81262c73a1c1eef324dd55dd1bc203b/wiki/CupidC-Compiler.md#active-six-tool-bootstrap-manifests)
describe previous seed generations.

## Private compiler execution tests

Run the private compiler and terminal-harness checks from the repository root:

```sh
python -m unittest tests.test_private_cupidc_call_abi tests.test_gui_terminal_smoke
```

The ABI suite keeps one shared native driver in `tests/private_cupidc/harness.py`.
Its execution cases are grouped by integers, storage, SIMD, callbacks, bindings,
floating values, calls, language rules and REPL behavior. The original module
and class names still accept individual test selectors. Topic modules are
mixins; ordinary discovery collects their cases through the original class once.
