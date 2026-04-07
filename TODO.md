cat ~/workplace/rflow-mlir/TODO.md# TODO List

## !!! Check the new structure of this repository !!!

## Build

- [] Rebuild LLVM with following extra configurations
```bash
-DPython_EXECUTABLE="$VENV_DIR/bin/python" \
-DPython3_EXECUTABLE="$VENV_DIR/bin/python3" \
-DMLIR_ENABLE_BINDINGS_PYTHON=ON \
-DMLIR_ENABLE_EXECUTION_ENGINE=ON \
-DLLVM_BUILD_TOOLS=ON \
-DMLIR_BUILD_MLIR_C_DYLIB=ON \
-DLLVM_OPTIMIZED_TABLEGEN=ON
```
- [] Check the [requirements](python/requirements.txt)
- [] Rebuild the project with following extra configurations (!!! Use C++ standard 20!!!)
```bash
DPython_EXECUTABLE="$VENV_DIR/bin/python" \
-DPython3_EXECUTABLE="$VENV_DIR/bin/python3" \
-DMLIR_ENABLE_BINDINGS_PYTHON=ON \
-DMLIR_PYTHON_PACKAGE_PREFIX=mlir_rflow \
-DMLIR_BINDINGS_PYTHON_INSTALL_PREFIX=mlir_rflow \
-DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

## Dialect design

- [x] Rebase to LLVM-21.1.8 (`git checkout llvmorg-21.1.8`)
- [ ] Most importantly, write comments all the time!
- [ ] Follow the naming and programming convention as `dfg-mlir`.
- [x] Some of your transformations should go to verifier in `Ops.cpp`. (I'll check later)
- [ ] Some operations can be implemented more compact
  - [x] For instance, `elapsed_logical` and `elapsed_physical` can be implemented as `elapsed` with an attribute and similar
  - [x] New trigger operation, put startup/timer/shutdown into one operation with enums attributes.

## Tests

- [x] Double check the test files, make sure it follows the latest syntax
- [x] Check how LIT test work in llvm repository (Ask ChatGPT)
  - [x] merge error tests into one with LIT check
  - [x] change the name of test files to highlight the meaning of the test, e.g. remove the `test_` prefix
- [x] And maybe, update the tests following that rules
- [x] Think of a graph that will use all your features and see if there is any syntax errors.

## Passes

- [x] As above, think about rewriting the current transformations into verifier, transformation should `TRANSFORM` code!
- [x] Passes should always has its own file (folder for conversions), the current structure is really against the practical manner.
- [x] `Passes.cpp` no need to exist
- [x] `DCE` can be implemented as canonicalization, check how MLIR does it (`getCanonicalizationPatterns()`)
- [x] `DumpReactors` should be implemented as `Translation` (check `lib/Target`)

## Expected IR

I don't think `input` and `output` operations are needed, the trigger of input can be simply encoded in the input list?

``` SSA (Single Static Assignment)
rflow.reactor @Sender() -> (%out: !rflow.output<i32>)
{
  rflow.trigger @Init startup
  rflow.trigger @Timer timer (0, 1 sec)
  rflow.trigger @End shutdown
  // rflow.timer @t(0, 1 sec)
  %value = rflow.reaction @send() -> i32
  {
    %cst0 = arith.constant 0 : i32
    rflow.yield %c : i32 // check scf.yield
  } {triggers = [@Timer]}
  rflow.output %value to %out : i32 // check dfg
}
rflow.reactor @Receiver(%in: !rflow.input<i32>)
{
  rflow.timer @t(0, 1 sec)
  rflow.reaction @receive(%in)
  {
    %read = rflow.input/read %in : i32
    rflow.print %read : i32
  }
}
// Think about how to make sure there is only one main reactor as top graph
rflow.reactor @Main()
{
  // I found @ReactorName as @ReactionName very confusing
  %data = rflow.instance @send of @Sender() : () -> i32
  rflow.instance @receive of @Receiver : (%data) -> ()
}
```
- [x]Add !rflow.input<T> and !rflow.output<T>
- [x]Generate SSA value：%value = rflow.reaction @send() -> i32 { ... }
- [x]rflow.return → rflow.yield
- [x]Add rflow.output %value to %out op
- [x]Remove the rflow.input / rflow.output declaration op.
- [x]Instance syntax change