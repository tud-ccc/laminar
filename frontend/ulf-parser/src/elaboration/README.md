# Bank elaboration

Elaboration is an AST-to-AST transformation. The pipeline is

```text
parse -> validate -> [ elaborate one round -> validate ]* -> emit
                       repeated until is_fully_elaborated
```

Every validation run uses the same `validation::validate`. The elaborated model
is an ordinary LF AST, so each later run checks it like user input and thereby
also checks the elaboration itself. A round does not have to lower everything:
`elaborate` repeats rounds until `is_fully_elaborated` holds, up to `MAX_ROUNDS`
as a guard. Banks need one round; a future construct (a compile-time loop, say)
may expand into constructs that need another. Elaborating a fully elaborated
model changes nothing.

Elaboration is a recursive walk through the `Elaborate` trait:

```text
ElabContext::new          phase 1: Rewrites, every deleted declaration of the
                          model with the names that replace it
Model::elaborate          phase 2: one scope per reactor and for the deployment
 ├─ Reactor::elaborate    walks the body and splices the children's results
 │   ├─ Instantiation::elaborate   bank [n] x -> x_0 ... x_{n-1}
 │   ├─ Connection::elaborate      x.out -> y.in -> x_i.out -> y_i.in
 │   ├─ Reaction::elaborate        reaction(x.out) -> reaction(x_0.out, ...)
 │   └─ other items                cloned unchanged
 └─ Deployment::elaborate  same walk as Reactor
```

Every item in a reactor or deployment body answers `is_fully_elaborated`: a bank
says no, and items that nothing expands say yes. The model, reactors and the
deployment ask their children. A new body item does not compile until it
answers. A connection or reaction that refers to a bank says yes, since the bank
itself is what is left to expand. Top-level preambles, `mod` and `use` are not
asked, since nothing expands them.

Each round has two phases. Phase 1 (`Rewrites::collect`) visits every body and
lets each node that is not fully elaborated `declare` what it replaces: a bank
records its member names from `member_name(bank, i)`, the one naming rule.
Phase 2 rebuilds the bodies: a bank is replaced by the members named in phase 1,
and every reference to it, in connection endpoints and in reaction source,
observer and effect lists, is renamed only through `Rewrites::rewrite`. Phase 2
therefore does not depend on the order of reactors or declarations. Containers
only orchestrate; each expandable node owns its rule. The `ElabContext` carries
the model (for port lookup), the phase 1 table, and the instance declarations of
the current body.

- `mod.rs`: `elaborate`, which runs rounds of the walk and `validate` until
  `is_fully_elaborated` holds; emission asserts the same.
- `expansion.rs`: `Rewrites` (phase 1 and `rewrite`), the `Elaborate` trait and
  impls, member naming and the bank connection checks.

Supported:

- A fixed bank `[n] x` becomes scalar instances `x_0` ... `x_{n-1}` at its
  original position. They copy the declaration (assignments, annotations) and
  keep its source location; `Identifier::is_generated` tells them apart from
  names the user wrote. Names are not reserved: a member that clashes with
  another declaration fails the second validation, and the diagnostic names
  the bank.
- A connection between two banks of equal size becomes one connection per
  member pair, `x_i.out -> y_i.in`. The copies keep the source location for
  diagnostics; afterwards they are ordinary connections, exactly as if the user
  had written them out by hand.
- A reaction reference to a bank port is replaced in place by one reference
  per member: `reaction(x.o) -> x.i` on `[2] x` becomes
  `reaction(x_0.o, x_1.o) -> x_0.i, x_1.i`. The reaction body is target code
  and is not rewritten; it has to use the member names.
- Multiport channels stay inside one connection. Emission emits one
  `rflow.connect` per channel with explicit bank and port indices; validation
  already requires equal widths.
- Scalar connections and parent-port forwarding are cloned unchanged.

Not supported: mixed bank/non-bank connections, forwarding into banks,
broadcast, interleaving, aliases, physical connections and unequal shapes.
Source-level checks live in `validation`; elaboration only rejects shapes it
cannot expand. Banks
are capped at 10000 members. Each bank or multiport connection is capped at
10000 channel connections; these are prototype limits, not language rules.

Fan-out to several inputs and several connections into one input are not
handled here; see the open questions on connection semantics.

The second validation checks LF invariants, not that every member connection
of an expanded connection is present: an AST with one connection fewer is still valid LF.

The optional `successful_cli_corpus_has_no_revalidation_diagnostics` Rust test
accepts a directory of successful `.ulf` inputs through
`RFLOW_REVALIDATION_CORPUS`. Run it explicitly with `cargo test -p ulf-parser
successful_cli_corpus_has_no_revalidation_diagnostics -- --ignored --nocapture`
from the frontend workspace, after building a successful-input corpus.
