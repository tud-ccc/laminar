# Bank elaboration prototype

The CLI now calls `elaborate` after successful AST validation. It builds an
owned expansion plan from borrowed AST declarations and checks that plan before
emission. Emission consumes the ordered plan: each bank member becomes a
scalar `rflow.instance`, and each planned channel becomes a `rflow.connect`.
Non-bank nodes keep their existing emission paths. The original AST supplies
reactor definitions and unchanged expressions; it is never mutated.

Supported in this plan:

- Fixed positive integer banks become individual members (`x_0`, `x_1`, ...).
- All original instance names are reserved before generating member names.
  The caller also supplies other parent-scope names; collisions use suffixes.
- Equal-width banks with scalar output/input ports connect member by member.
- Each member borrows its declaration, preserving assignments and annotations.
- Each channel borrows its connection, preserving delay and source positions.
  Channels from one connection retain a shared connection identifier.
- Connections not touching banks remain unchanged.

The original AST is not mutated. `ElaboratedModel` borrows the model, while
each scope owns generated instance names and channel data. `Scope::body()`
provides an ordered view: unchanged AST items, generated instances, unchanged
connections and generated channels. A bank is replaced at its original body
position, not moved before states or other declarations. All channels of a
connection keep its original group ID. References in this view borrow the
scope's owned data; the scope does not store self-references.

Unsupported expansion shapes report the existing `ValidationError`. Mixed
bank/multiport connections, forwarding involving banks, broadcast and unequal
banks are not expanded. The prototype has a temporary resource cap of 10000
members per bank; this is not a ULF language rule or a total expansion budget.

All reactor and deployment scopes are traversed. Original declaration names
(including parameters, ports, states and explicit reaction names) are reserved.
Reaction source/observer/effect references to whole banks are rejected until
their expansion semantics are implemented. These are prototype restrictions.

Post-expansion checks verify unique valid names, member counts and ordering,
connection group counts, member pairing and port identity. They rely on the
first validation pass for source-level port and type validity, rather than
duplicating those rules. An inconsistent generated plan reports an internal
elaboration error with the original source location.

Instance emission uses generated names and original parameter assignments,
without a bank width attribute. Channel emission resolves the original port
index on each reactor definition, uses the new scalar instance SSA values,
and preserves delay and the original connection group ID. Bank/channel indices
use the dialect's zero defaults. This changes generated IR for banks.

CLI regressions check actual endpoint pairings, parameter values, nonzero port
indices, delays, connection groups, ordering and name collisions. Full RFlow
verification and generated C compatibility remain to be tested: rflow-opt is
currently blocked by missing QSRIR verifier implementations. In particular,
preserving connection group IDs does not prove backend grouping semantics.
Raw C bodies are neither inspected nor rewritten here; direct bank access in
raw C remains an unresolved compatibility case, not a supported guarantee.

No dialect or codegen changes are included. Multiport definitions and their
reaction-body access syntax remain unchanged.
