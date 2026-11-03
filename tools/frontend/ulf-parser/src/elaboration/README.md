# Bank and multiport elaboration

The CLI calls `elaborate` after successful AST validation. Each reactor and the
deployment becomes a `Scope` whose `body` lists the expanded items in source
order. Unchanged items borrow the original AST, which is never mutated.

- `mod.rs`: driver, reserved names, rejection of reaction references to banks.
- `model.rs`: `Scope`, `BodyItem`, `Instance`, `Channel`, `Endpoint`.
- `expansion.rs`: `expand_scope`, member naming and channel pairing.

Supported:

- A fixed bank `[n] x` becomes members `x_0` ... `x_{n-1}` at its original
  position. All declared names of the parent are reserved; collisions get a
  numeric suffix. Members borrow the declaration (assignments, annotations).
- A connection touching a bank or a multiport becomes one `Channel` per
  (member, channel) pair: equal bank sizes, equal port widths, same indices.
  Each channel borrows its connection (delay, location) and keeps the original
  connection ID. Endpoints carry the resolved port index in the definition.
- Scalar connections and parent-port forwarding stay `BodyItem::Connection`.

Not supported: mixed bank/non-bank connections, forwarding into banks,
broadcast, interleaving, aliases, physical connections and unequal shapes.
Source-level checks live in `validation`; elaboration only rejects shapes it
cannot expand. Banks are capped at 10000 members. Each expanded bank or ordinary
multiport connection is capped at 10000 channel connections before allocation;
these are prototype limits, not language rules.

Fan-out to several inputs and several connections into one input are not
handled here; see the open questions on connection semantics.
