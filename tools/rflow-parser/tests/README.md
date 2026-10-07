# Frontend diagnostic regressions

These tests run the CLI as a subprocess. They require a freshly built parser,
not Cargo/CMake integration. Set its runtime library environment as needed.

```sh
RFLOW_PARSER=/absolute/path/to/rflow-parser \
RFLOW_OPT=/absolute/path/to/rflow-opt \
python3 tools/rflow-parser/tests/test_diagnostics.py -v
```

RFLOW_OPT is optional; when provided, positive repository examples also pass
through the RFlow verifier. Negative cases must exit with status 1, print no
MLIR, report the source filename and expected context, and never print a panic.
Each CLI invocation has a timeout.

The fixtures directory deliberately includes unsupported programs, unlike the
positive examples in test/ulf. ContainedPorts is reduced from Reactor-UC's LF
test; ArrayState and Shutdown preserve the constructs that are not supported.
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
- Unsupported connection forms, aliases and nested reaction references.
- Missing parameter types, unsupported types and some literal/type mismatches.
- Negative or overflowing time values and unsupported time expressions.
- Unsupported C/string/time initializers, computed widths and invalid action
  buffer annotations.
- Silently ignored method/init/deadline/tardy/import constructs now diagnosed.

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
| ContainedPorts | Emission limitation: nested reaction ports |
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
Custom/array/generic types, numeric coercions, nested reaction ports, dynamic
time expressions, imports and arbitrary C initializers remain unsupported.
RFlow-specific verification still requires rflow-opt, because the Rust context
allows unregistered RFlow operations.

Next steps: introduce resolved/typed AST references, move EmitMLIR methods to
fallible results incrementally, and attach source spans to every expression and
reaction. Extend timing/type checks from these shared resolved representations.
No packaging, CMake or automatic lit integration is introduced here.
