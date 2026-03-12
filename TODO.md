# TODO List

## !!! Check the new structure of this repository !!!

## Dialect design

- [ ] Most importantly, write comments all the time!
- [ ] Follow the naming and programming convention as `dfg-mlir`.
- [x] Some of your transformations should go to verifier in `Ops.cpp`. (I'll check later)

## Tests

- [ ] Double check the test files, make sure it follows the latest syntax
- [ ] Check how LIT test work in llvm repository
  - [ ] merge error tests into one with LIT check
  - [ ] change the name of test files to highlight the meaning of the test, e.g. remove the `test_` prefix
- [ ] And maybe, update the tests following that rules
- [ ] Think of a graph that will use all your features and see if there is any syntax errors.

## Passes

- [x] As above, think about rewriting the current transformations into verifier, transformation should `TRANSFORM` code!
- [x] Passes should always has its own file (folder for conversions), the current structure is really against the practical manner.
- [ ] `Passes.cpp` no need to exist
- [ ] `DCE` can be implemented as canonicalization, check how MLIR does it
- [ ] `DumpReactors` should be implemented as `Translation`

## Next remote meeting?
