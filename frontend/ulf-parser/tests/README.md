# Frontend diagnostic regressions

These tests run the CLI as a subprocess. They require a freshly built parser,
not Cargo/CMake integration. Set its runtime library environment as needed.

```sh
RFLOW_PARSER=/absolute/path/to/ulf-parser \
RFLOW_OPT=/absolute/path/to/rflow-opt \
python3 tools/frontend/ulf-parser/tests/test_diagnostics.py -v
```

RFLOW_OPT is optional; when provided, positive repository examples also pass
through the RFlow verifier. Negative cases must exit with status 1, print no
MLIR, report the source filename and expected context, and never print a panic.
Each CLI invocation has a timeout.

The frontend now lives in the `tools/frontend` Cargo workspace. Build the
parser package (not the entire compiler driver) before running these tests:

```sh
cargo build --locked --manifest-path tools/frontend/Cargo.toml -p ulf-parser
cargo test --locked --manifest-path tools/frontend/Cargo.toml -p ulf-parser
```

Set `RFLOW_INCLUDE_DIR` to the repository's `include` directory. For a shared
LLVM/MLIR installation, set `MLIR_SYS_220_PREFIX`, `TABLEGEN_220_PREFIX` and
`LLVM_INCLUDE_DIR` to that toolchain, `MLIR_SYS_LINK_SHARED=1`, and runtime
`LD_LIBRARY_PATH` to its `lib` directory. `LIBCLANG_PATH` must point to a
directory that actually contains libclang; an MLIR-only installation may not
include it. The CLI binary is now named `ulf-parser`; when using a custom
`CARGO_TARGET_DIR`, set `RFLOW_PARSER` to its `debug/ulf-parser` binary.

The fixtures directory includes positive and negative programs. ContainedPorts
is reduced from Reactor-UC's LF test and checks nested instance ports, their
SSA bindings and reaction sources/effects. With RFLOW_OPT set it also checks
RFlow verification and a debug-location-preserving round trip. ArrayState and
Shutdown preserve the constructs that are not supported.
ActionBuffer and MinSpacingAction in test/ulf preserve their original reaction
bodies while adapting target/main/instance syntax to the current frontend.

## Architecture and changes

Previously, pest handled syntax diagnostics with miette, but AST construction
used expect; numeric FromPest conversions used unwrap. The AST validator
returned ValidationError values that main ignored. The validator primarily
checked time units and did not walk deployment. Consequently, missing references
and unsupported expressions reached panic/expect/todo branches in emission.

ValidationError is now also a miette Diagnostic. Identifiers and initializers
retain their original pest spans, giving exact byte offsets including repeated
names and UTF-8 source. Diagnostics are rendered with a NamedSource containing
the input path. Syntax errors use the same source-labelled representation.
AST conversion failure and MLIR printing failure propagate errors.

The existing visitor still runs. emission_checks adds scope-aware checks using
the same ValidationError collection, including deployment. All recoverable
validation errors are printed before emission starts. Available names and a
conservative one-substitution spelling suggestion are included where applicable.
Numeric tokens are checked before AST conversion, and emitted standard MLIR
operations are verified before anything is printed to stdout.

## Crash paths covered

- AST integer overflow and capitalized True/False conversion.
- Unknown reactor, mismatched constructor, unknown/duplicate/missing parameters.
- Missing initializer/reaction references, including lookup in an empty block.
- Missing connection instances and wrong or missing input/output port names.
- Unsupported connection forms and aliases; missing nested instances and ports.
- Missing parameter types, unsupported types and some literal/type mismatches.
- Negative or overflowing time values and unsupported time expressions.
- Unsupported C/string/time initializers, computed widths and invalid action
  buffer annotations.
- Silently ignored method/init/deadline/tardy/import constructs now diagnosed.
- Code type aliases such as `{=int=}` and `{=bool=}` are rejected before MLIR
  type parsing. Ordinary LF aliases still map to MLIR types; code types are
  passed through verbatim and must use a supported MLIR spelling such as
  `{=i32=}` or `{=i1=}`. Regressions cover state, parameter, port and action
  declarations, source labels, multiple diagnostics and valid reference types.
- Pointer types such as `int*`, `int**` and `{=int*=}` map to `!llvm.ptr`.
  Tests cover uninitialized states, parameter references, ports and actions,
  and verify the generated MLIR with RFLOW_OPT when configured. Pointer arrays
  remain unsupported and retain diagnostic/source-position coverage. Comments
  containing stars do not turn ordinary integer types into pointers.
  Pointer literal initialization (including `state value:int*=0`) is rejected
  before emission: integer-to-pointer/null conversion is not implemented.
  Tests cover numeric, boolean and integer-code initializers in states,
  parameter defaults and instance arguments, source locations and independent
  errors. Existing pointer references remain valid; these tests do not establish
  downstream C codegen support or compatibility of pointer pointee types.
- Reactor-local preambles are rejected with their source location and reactor
  name, instead of being silently dropped. Module-level preamble generation is
  unchanged; tests check the emitted code bytes and RFlow verification, not
  downstream codegen routing or C compilation.
- Duplicate explicit reaction names in one reactor are diagnosed before
  emission, at the repeated name. Reaction names remain separate from value
  names and local to their reactor; cross-reactor reuse and reaction/state
  name sharing are covered by positive tests. Before emitting a reactor's body,
  all explicit reaction names are reserved; unnamed reactions skip occupied
  `reactionN` names. Tests cover later declarations, consecutive collisions,
  per-reactor scope, unchanged non-conflicting names and deterministic output.
- State declarations with `none` (including `{=none=}`) are rejected before
  emission, rather than failing later when creating an LLVM poison value.
  Tests retain `none` payload support for ports/actions and check ordinary
  initialized/uninitialized states, source locations and independent errors.
- A declaration with an unsupported type (including arrays and rejected code
  types) is kept in scope with an unknown type. References to it are not
  reported as missing, and initializer, parameter and connection type
  comparisons that depend on it are skipped. Independent diagnostics remain:
  missing references, duplicate declarations, connection widths and delays.
- Builtin triggers match whole identifiers: `startup_value` and `shutdown2`
  are ordinary references, not keyword prefixes. Regressions cover known and
  missing references, real startup/shutdown triggers, and whitespace/comments
  at the keyword boundary.

## LF exploration

All 65 top-level .lf files in the local reactor-uc/test/lf/src corpus were run
unchanged: all were rejected gracefully at the current syntax boundary, with
no crashes. This is not evidence that their bodies are supported: most begin
with the deliberately removed target syntax.

Normalized examples give deeper coverage:

| Example | Result / classification |
| --- | --- |
| Existing seven test/ulf examples | Positive frontend and rflow-opt coverage |
| ActionBuffer, MinSpacingAction | New positive action/state/timing coverage |
| ContainedPorts | Positive nested reaction port emission and RFlow round-trip coverage |
| ArrayState | Unsupported initializer syntax |
| Shutdown | Unsupported one-argument timer syntax |
| Synthetic missing names, parameters, ports | Invalid programs |
| Timer parameter reference | Emission limitation, not inherently invalid LF |
| Oversized literals, wrong literal types | Invalid values or unsupported conversions |

## Remaining work

This is an incremental validation gate, not a complete conversion of EmitMLIR
to Result. Builder/internal invariant unwraps and todo branches remain behind
the checked entry point; direct internal callers must not bypass validation.
AST construction errors are graceful but do not yet always identify the exact
failing AST node. Parsing stops after the first syntax error.

Scopes currently follow emission's declaration-before-use order. Forward
references, cyclic reactor graphs, dependent parameter defaults and complete
type checking of SSA references still need a resolution/type-analysis pass.
Custom/array/generic types, numeric coercions, reaction references to whole banks, dynamic
time expressions, imports and arbitrary C initializers remain unsupported.
RFlow-specific verification still requires rflow-opt, because the Rust context
allows unregistered RFlow operations.

Next steps: introduce resolved/typed AST references, move EmitMLIR methods to
fallible results incrementally, and attach source spans to every expression and
reaction. Extend timing/type checks from these shared resolved representations.
No packaging, CMake or automatic lit integration is introduced here.

## Bank expansion coverage

CLI tests check flattened instance names/counts, SSA endpoint pairings,
nonzero port indices, explicit/default parameters, delays and connection group
IDs. Reactor-body tests retain state-before-instance order and raw reaction
code, and exercise naming collisions and deterministic output. Width-one and
unconnected banks are included. With RFLOW_OPT set, connection tests also
validate emitted MLIR; without it they check frontend output only.

## Multiport connection expansion

Fixed, equal-width multiport connections between ordinary instances are now
expanded in elaboration, before MLIR emission. Port names and widths remain in
RFlow; each generated connection records separate source/destination channel
indices. Banks can also connect multiports when both bank sizes and both port
widths match: member i, channel j connects to member i, channel j. Equal total
channel counts alone are not sufficient (2 x 3 does not match 3 x 2).
Each original bank connection is limited to 10000 expanded channel connections
in this prototype. Broadcast, interleaved and parameter-dependent widths remain
unsupported; reaction C code is not rewritten.

CLI regressions cover widths 1/2/3 in reactor and deployment bodies, instance
bindings, nonzero port ordinals, channel pairing, delays and connection groups.
With RFLOW_OPT set they also verify the IR and a debug-location round trip.
Rust tests check that channels exist before emission and reject corrupted
channel counts, indices, endpoints and group IDs.

Bank-plus-multiport CLI tests cover reactor/deployment scopes, widths including
one, generated-name collisions, parameter defaults/overrides, nonzero port
ordinals, per-member channel ordering, delays and separate connection groups.
Negative tests reject mismatched shapes and excessive channel products. Rust
tests additionally corrupt the expanded plan and test the 10000-connection
boundary. These tests do not establish generated C runtime correctness.

## Warning diagnostics

ValidationError carries a miette severity (default Error; `.warning()` marks
a warning). All diagnostics are printed in collection order with the same
message, source label and help. Only errors stop compilation, and the summary
`compilation stopped after N error(s)` counts errors only; with warnings alone,
emission continues and MLIR is printed. No warning rules exist yet. Severity,
ordering and the stop decision are covered by Rust unit tests in `lib.rs`
(`cargo test`), because the CLI cannot produce a warning without a rule.

## Parent/child forwarding validation

Forwarding (`parent_input -> child.input` and `child.output -> parent_output`)
uses the same `Connection::validate_for_emission` shape rules before and after
elaboration. Source type/width mismatches are user diagnostics, not elaboration
invariant failures. Only diagnostics found while revalidating an expanded plan
receive the `elaboration produced invalid connection` prefix.

The forwarding regression matrix classifies failures as follows:

| Programs | Classification | Expected behavior |
| --- | --- | --- |
| Different payload types or port widths, in either direction | Invalid program; previously a validation-stage/diagnostic bug | Source diagnostic with both endpoints, shape details, destination span and help |
| Unsupported payload type plus a width mismatch | Unsupported feature plus independent invalid-program error | Collect both diagnostics |
| Invalid width plus a payload mismatch | Invalid program | Collect both diagnostics |
| Missing parent port, child instance or child port | Invalid program | Name diagnostic without cascading shape errors |
| Matching scalar, width-one and width-two ports with int/bool/double/none/pointer payloads | Supported frontend input | Emit two forwarding operations |
| Valid source whose expanded instance is deliberately replaced with a different reactor type | Internal elaboration invariant violation | The same shape rules reject the transformed plan |

The positive matrix checks frontend MLIR emission, not C runtime semantics for
all these payload/width combinations. The separate ReactorUC integration suite
remains the C end-to-end check for its documented bank/multiport/scalar cases.
