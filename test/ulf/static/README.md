# Tests of the static flow

Programs for drrc's default flow: RFlow → QSRIR (static schedule) → LLVM →
executable. The reactor-uc tests in `../reactor-uc` cannot be used here,
since their bodies call the reactor-uc API (`reactor-uc/reactor-c.h`,
`validate`, `lf_is_present`, actions).

    DRRC=path/to/drrc python3 test/ulf/static/run.py
    ... run.py --update                  # rewrite expected.tsv
    ... run.py Count.ulf --keep DIR      # one test, keep its files

Each test is compiled and run on 1 and on 2 cores. On 2 cores it has to pass
20 runs in a row, since races show up only sometimes. `expected.tsv` records
the first failing stage (`compile`, `run`) or `pass`; any change fails,
improvements too.

## Writing a test

- One feature per test, named after it; a comment on the first line says
  what is checked.
- Bodies are plain C. They can use `lf_set(port, value)`, `lf_get(port)` and
  `self->state`; include what else they need (`stdio.h`, `stdlib.h`) in the
  preamble.
- No actions: the static flow does not support them.
- The program does not stop by itself. The test checks its own result and
  calls `exit(0)` when it is right, or prints `FAIL: ...` and calls `exit(1)`.
  A test that never exits fails after 10 s.
