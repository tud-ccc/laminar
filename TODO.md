# TODO List

## !!! Check the new structure of this repository !!!

## Dialect design

- Most importantly, write comments all the time!
- Follow the naming and programming convention as dfg-mlir.
- Some of your transformations should go to verifier in `Ops.cpp`.

## Tests

- Check how LIT test work in llvm repository.
- And maybe, update the tests following that rules
- Think of a graph that will use all your features and see if there is any syntax errors.

## Passes

- As above, think about rewriting the current transformations into verifier, transformation should `TRANSFORM` code!
- Passes should always has its own file (folder for conversions), the current structure is really against the practical manner.

## Next remote meeting?
