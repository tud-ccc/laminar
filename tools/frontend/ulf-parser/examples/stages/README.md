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
7. MLIR instances and connections (unique_id = connection group)
```

`ulf-parser --stage N` prints only stage N.

`Bad.ulf` connects an `int` output to a `bool` input. The stages run in order
and stop at the first one that fails: `--stage 1` and `--stage 2` show the
source and the tree, `--stage 3` shows the error, and later stages report that
they did not run.

`Groups.ulf` shows why emission keeps a connection group (`unique_id`): each
connection statement becomes one C connection object of reactor-uc, even
after it is split into several `rflow.connect` operations.

From the repository root, after `source .cache/frontend-env.sh`:

```bash
tools/frontend/ulf-parser/examples/stages/run.sh stages   # the seven stages
tools/frontend/ulf-parser/examples/stages/run.sh c        # down to C, and run it
tools/frontend/ulf-parser/examples/stages/run.sh groups   # unique_id -> C objects
```

`run.sh groups` translates `Groups.ulf` but does not run it. `a.out` feeds two
groups, while the backend reserves one outgoing connection per port
(`countInstanceOutputConnections` in `lib/rflow-analysis/elements/connect.cpp`
returns 1, marked "Need Discussion"), so the program stops at a runtime
assertion. Counting the distinct `unique_id`s of a port would give the right
number; this is an open backend question.

`test_stages_example` in `tests/test_diagnostics.py` and `test_stages_examples`
in `test/Target/ReactorUC` keep these outputs checked.
