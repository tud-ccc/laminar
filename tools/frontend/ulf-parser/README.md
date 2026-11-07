
## Env Vars Setup

Before running Cargo build, please export the following env variables.

```bash
export LLVM_INCLUDE_DIR=<LLVM_PATH>/install/include/
export RFLOW_INCLUDE_DIR=<RFLOW_REPO>/include

```

mlir-sys finds MLIR through `MLIR_SYS_220_PREFIX`. If it is built with
`MLIR_SYS_LINK_SHARED=1`, the binary links `libMLIR-C.so` dynamically; set
`LD_LIBRARY_PATH` to `<prefix>/lib` when running it or the regression tests.
Otherwise every invocation fails with exit code 127 before parsing.

## Architecture

```
.ulf source
  → pest parser (grammar/linguafranca.pest)
  → AST (ast/mod.rs, FromPest)
  → validation (validation/)
  → bank expansion plan and invariant checks (elaboration/)
  → MLIR emission (ir/)
  → MLIR on stdout
```

Syntax errors and out-of-range numeric literals stop before AST construction.
An initial bank expansion plan is built after validation and checked before
emission. Emission uses its ordered body to generate scalar instances and
connections, borrowing unchanged nodes from the original AST. See
`src/elaboration/README.md` for supported shapes, limits and remaining work.

### Validation

Two passes collect diagnostics into one list:

- `ast_validation.rs`: the AST visitor; it currently checks time units.
- `emission_checks.rs`: scope-aware checks for what emission can handle.
  The driver walks reactors and the deployment in emission order and owns the
  scope (declared names and their emitted types). Each node checks itself
  through `ValidateForEmission` (Connection, Instantiation, Reaction,
  StateVar, Action, Timer).

A declaration with an unsupported type stays in scope with an unknown type,
so references to it are not reported again as missing, and type comparisons
that depend on it are skipped.

`ValidationError` is a miette diagnostic with message, source label, help and
severity. Errors stop compilation; warnings are printed and emission
continues. Diagnostics are printed in collection order (`report_diagnostics`
in `lib.rs`).

### Emission

Emission assumes validation has passed. Each AST node emits its own
operation through one of three traits in `ir/emission.rs`. There are no
default methods, so calling an emission method a node does not implement is
a compile error.

| Trait | Implemented by | Inputs |
| --- | --- | --- |
| `EmitMLIRComponent` | StateVar, Timer, Action, `Named<Reaction>`, `Named<Preamble>` | context, enclosing block |
| `EmitMLIRStructure` | Reactor, Deployment, Instantiation | context, model, enclosing block |
| `EmitMLIRConnection` | Connection | context, model, expanded `Scope`, enclosing block, `unique_id` |

- The block is the one the returned operation is appended to; nodes may
  insert helper operations (e.g. constants) into it first. Top-level nodes
  receive the module body. Reactor and Deployment build their own region.
- The parent chooses symbol names. Reactor keeps explicit reaction names and
  gives unnamed reactions the next free `reactionN`; the module names
  preambles `preambleN`. `Named` passes the node and its name to emission.
- The expanded `Scope` provides effective instances for connections and nested
  reaction references. `unique_id` numbers connections within that parent;
  ReactorUC codegen groups connections by it.

Remaining `panic!`/`todo!`/`expect` calls in emission are internal
invariants or unsupported features that validation reports first.

## Tests

See `tests/README.md`. `cargo test` runs the Rust unit tests (diagnostic
severity and reporting). `tests/test_diagnostics.py` runs the CLI regressions.
The repository lit suite covers the RFlow dialect through rflow-opt and does
not invoke this frontend.
