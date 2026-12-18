# Pipeline stages of one program

`Workers.ulf` connects a bank of three workers to a bank of three sinks.
`ulf-parser --stages` runs the normal pipeline on it and prints each stage:

```text
read        LF source
parse       initial AST
validate    validate(initial AST)
elaborate   the recursive calls of each round, then validate()
expanded    expanded AST  (+ generated instances, ~ copied connections)
revalidate  validate(expanded AST) with the same validate()
emit        MLIR instances and connections
```

`ulf-parser --stage NAME` prints only that stage, e.g. `--stage expanded`.

`Bad.ulf` connects an `int` output to a `bool` input. The stages run in order
and stop at the first one that fails: `--stage read` and `--stage parse` show the
source and the tree, `--stage validate` shows the error, and later stages report that
they did not run.

`Groups.ulf` fans one output out to a logical and a delayed connection and
connects a multiport. Each `rflow.connect` becomes one reactor-uc connection
object; the backend reads everything it needs from the IR, with no group ID
from the frontend.

From the repository root, after `source .cache/frontend-env.sh`:

```bash
examples/stages/run.sh stages   # the seven stages
examples/stages/run.sh c        # down to C, and run it
examples/stages/run.sh groups   # fan-out -> C objects, and run it
```

`test_stages_example` in `frontend/ulf-parser/tests/test_diagnostics.py` and `test_stages_examples`
in `test/Target/ReactorUC` keep these outputs checked.
