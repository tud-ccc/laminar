# Pipeline stages of one program

`Workers.ulf` connects a bank of three workers to a bank of three sinks.
`ulf-parser --stages` runs the normal pipeline on it and prints each stage:

```text
1. LF source
2. parse -> initial AST
3. validate(initial AST)
4. elaborate(): the recursive calls of each round, then validate()
5. expanded AST          (+ generated instances, ~ copied connections)
6. validate(expanded AST) with the same validate()
7. MLIR instances and connections
```

`ulf-parser --stage N` prints only stage N.

`Bad.ulf` connects an `int` output to a `bool` input. The stages run in order
and stop at the first one that fails: `--stage 1` and `--stage 2` show the
source and the tree, `--stage 3` shows the error, and later stages report that
they did not run.

`Groups.ulf` fans one output out to a logical and a delayed connection and
connects a multiport. Each `rflow.connect` becomes one reactor-uc connection
object; the backend reads everything it needs from the IR, with no group ID
from the frontend.

From the repository root, after `source .cache/frontend-env.sh`:

```bash
tools/frontend/ulf-parser/examples/stages/run.sh stages   # the seven stages
tools/frontend/ulf-parser/examples/stages/run.sh c        # down to C, and run it
tools/frontend/ulf-parser/examples/stages/run.sh groups   # fan-out -> C objects, and run it
```

`test_stages_example` in `tests/test_diagnostics.py` and `test_stages_examples`
in `test/Target/ReactorUC` keep these outputs checked.
