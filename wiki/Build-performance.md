# Build performance

Run `make` for an edit and `make all` for a release. A fresh build
also makes sense if the output directory came from another workspace.
Stop QEMU before replacing a disk it has open.

## What can be reused?

The host stages logical source names under `build/seed`. It compares
contents before writing. That keeps unchanged files stable, even when
the checkout and the checked compiler use different paths.

The local driver checks the receipt and hashes the sources and eligible
objects. It considers the host, selected tools, recipes, ordered link
inputs and compiler profiles. An old timestamp cannot establish that an
object still belongs to this source.

| Change | What the driver has to check |
| --- | --- |
| Edit one kernel file | Its bytes and the headers in its dependency list |
| Touch an unchanged file | The bytes can still qualify for reuse |
| Change a shared header | Each affected source. The driver can share a header digest during one observation. |
| Damage a generated table or linked image | Intermediate kernel recipes, both links and the raw image |
| Change disk assets alone | The verified kernel can stay while the publisher rebuilds the disk |
| Change geometry or seed paths | Use the release rules for the new configuration |

Doom and inputs outside the per-source table keep the complete profile.
The standard release disk also needs a whole-image digest and matching
ISO inputs. The editable disk has a separate check for guest changes.
See [Host builds](Host-Builds) before deleting a saved image.

## Limit concurrent work

| Work | Control |
| --- | --- |
| Ordinary host build | `make -j4` or `make CUPID_JOBS=4` |
| Serial graph scan | `make check-bootstrap-audit CUPID_AUDIT_JOBS=1` |
| Linux tool generations | `CUPID_BOOTSTRAP_JOBS` between 1 and 8 |
| Native Windows tool generations | The reviewed request fixes two compiler workers |
| Installed Linux SDK contracts | `make -C toolchain CUPID_SDK_JOBS=4` |

Limit jobs when memory is tight. Use one publisher per output directory.
Changing a worker count encoded in a signed-off job description can
invalidate the request even if the generated object would be the same.

## Compare the right runs

Record the host, acceleration mode, CPU count and whether the starting
tree had verified outputs. Time staging, compilation, inspection and disk
publication separately. Compare the resulting bytes before attributing a
speedup to an optimization.

One paired headless QEMU run compiled the shell compiler in 305.9 seconds
with the old lookup and 264.3 seconds with indexed bindings. Both produced
the same 287,748-byte object. Separate runs varied enough to reverse the
ordering. The paired measurements explain the indexing decision. They
do not predict a full rebuild time on another machine.

[Original measurements](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/BUILD-PERFORMANCE.md)
cover the host tools, checkout staging and the guest adapter.
[Compiler profiles](Compiler-profiles) explains how the index handles
scope and collisions.
