# Bank elaboration

Elaboration is an AST-to-AST transformation. The pipeline is

```text
parse -> validate(&Model) -> elaborate(&Model) -> Model -> validate(&Model) -> emit
```

Both validation runs use the same `validation::validate`. The elaborated model
is an ordinary LF AST, so the second run checks it like user input and thereby
also checks the elaboration itself.

Elaboration is a recursive walk through the `Elaborate` trait:

```text
Model::elaborate          one ElabContext per reactor and for the deployment
 ├─ Reactor::elaborate    walks the body and splices the children's results
 │   ├─ Instantiation::elaborate   bank [n] x -> x_0 ... x_{n-1}
 │   ├─ Connection::elaborate      x.out -> y.in -> x_i.out -> y_i.in
 │   └─ other items                cloned unchanged
 └─ Deployment::elaborate  same walk as Reactor
```

Containers only orchestrate; each expandable node owns its rule. The
`ElabContext` carries the model (for port lookup) and the instances declared so
far in the current body, with the member names of banks.

- `mod.rs`: `elaborate`, which runs the walk and then `validate`, and
  `is_elaborated`, which emission asserts.
- `expansion.rs`: the `Elaborate` impls, member naming and member pairing.

Supported:

- A fixed bank `[n] x` becomes scalar instances `x_0` ... `x_{n-1}` at its
  original position. They copy the declaration (assignments, annotations) and
  keep its source location; `Identifier::is_generated` tells them apart from
  names the user wrote. Names are not reserved: a member that clashes with
  another declaration fails the second validation, and the diagnostic names
  the bank.
- A connection between two banks of equal size becomes one connection per
  member pair, `x_i.out -> y_i.in`. The copies keep the source location, which
  emission uses to give them one shared `unique_id` (connection group).
- Multiport channels stay inside one connection. Emission emits one
  `rflow.connect` per channel with explicit bank and port indices; validation
  already requires equal widths.
- Scalar connections and parent-port forwarding are cloned unchanged.

Not supported: mixed bank/non-bank connections, forwarding into banks,
broadcast, interleaving, aliases, physical connections and unequal shapes.
Source-level checks live in `validation`, including the rejection of reaction
references to banks; elaboration only rejects shapes it cannot expand. Banks
are capped at 10000 members. Each bank or multiport connection is capped at
10000 channel connections; these are prototype limits, not language rules.

Fan-out to several inputs and several connections into one input are not
handled here; see the open questions on connection semantics.

The second validation checks LF invariants, not that every member connection
of a group is present: an AST with one connection fewer is still valid LF.

The optional `successful_cli_corpus_has_no_revalidation_diagnostics` Rust test
accepts a directory of successful `.ulf` inputs through
`RFLOW_REVALIDATION_CORPUS`. Run it explicitly with `cargo test -p ulf-parser
successful_cli_corpus_has_no_revalidation_diagnostics -- --ignored --nocapture`
from the frontend workspace, after building a successful-input corpus.
