# Bank and multiport elaboration

The CLI calls `elaborate` after successful AST validation. Elaboration is a
recursive walk over the AST through the `Elaborate` trait:

```text
Model::elaborate          one ElabContext per reactor and for the deployment
 ├─ Reactor::elaborate    walks the body and splices the children's results
 │   ├─ Instantiation::elaborate   bank [n] x -> x_0 ... x_{n-1}
 │   ├─ Connection::elaborate      bank/multiport -> channels, next group ID
 │   └─ other items                kept as BodyItem::Original
 └─ Deployment::elaborate  same walk as Reactor
```

Containers only orchestrate; each expandable node owns its rule. The
`ElabContext` carries the model (for port lookup), the members generated so
far in the current body, and the next group ID. Each reactor and the deployment
becomes a `Scope` whose `body` lists the expanded items in source order.
Unchanged items borrow the original AST, which is never mutated.

- `mod.rs`: `elaborate`, which runs the walk and then revalidation.
- `model.rs`: `Scope`, `BodyItem`, `Instance`, `Channel`, `Endpoint`.
- `expansion.rs`: the `Elaborate` impls, member naming and channel pairing.

Supported:

- A fixed bank `[n] x` becomes members `x_0` ... `x_{n-1}` at its original
  position. Names are not reserved: a member that clashes with another
  declaration is reported by revalidation as a user error. Members borrow the
  declaration (assignments, annotations).
- A connection touching a bank or a multiport becomes one `Channel` per
  (member, channel) pair: equal bank sizes, equal port widths, same indices.
  Each channel borrows its connection (delay, location) and keeps the original
  connection ID. Endpoints carry the resolved port index in the definition.
- Scalar connections and parent-port forwarding stay `BodyItem::Connection`.

Not supported: mixed bank/non-bank connections, forwarding into banks,
broadcast, interleaving, aliases, physical connections and unequal shapes.
Source-level checks live in `validation`, including the rejection of reaction
references to banks; elaboration only rejects shapes it cannot expand. Banks
are capped at 10000 members. Each expanded bank or ordinary multiport
connection is capped at 10000 channel connections before allocation; these are
prototype limits, not language rules.

Fan-out to several inputs and several connections into one input are not
handled here; see the open questions on connection semantics.

After successful expansion, `validation::emission_checks::validate_elaborated`
rechecks effective instances using the same instance rules as source validation.
Source validation must have succeeded before calling `elaborate`. Reactor
parameters and ports are registered first; other value declarations are
registered in body order without revalidating their original nodes. Instances
are checked before their effective names are registered. Deployment duplicate
checks use the effective instance table. Diagnostics describe an elaboration
invariant violation and retain the originating declaration's source span.
Connections are exposed through `EffectiveConnection`. Ordinary connections
reuse source validation against the effective instance table. Generated channels
check visible instances, port direction/ordinal, channel bounds, payload types,
port widths, source endpoint identity and pair-wise member/channel coordinates.
Group IDs must follow source connection order, and each group must contain its
complete ordered set of channels. Forwarding compares parent and child port
widths and payload types through the same Connection validation rules used on
the source AST. Invalid user forwarding is rejected before expansion; shape
errors introduced in the plan are reported as elaboration invariant failures.
Diagnostics point to the original connection endpoint.

This checks generated instances and connections; unchanged reaction/state/timer
nodes still rely on the preceding source validation. It does not rebuild or
revalidate a second ordinary AST. Emission resolves child instances through the
same effective views, including reaction references and port forwarding.
Reaction references themselves are not revalidated here; references to banks
are rejected before expansion, so retained child references target scalar instances.

Expanded instances are scalar by construction: `Instance::effective()` always
provides `width: None`. Revalidation does not independently check that a bank
width was removed. Source instance views retain the original width for source
validation.

The optional `successful_cli_corpus_has_no_revalidation_diagnostics` Rust test
accepts a directory of successful `.ulf` inputs through
`RFLOW_REVALIDATION_CORPUS`. Run it explicitly with `cargo test -p ulf-parser
successful_cli_corpus_has_no_revalidation_diagnostics -- --ignored --nocapture`
from the frontend workspace, after building a successful-input corpus.
