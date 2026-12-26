# Tests of the static flow

Programs for laminar's default flow: RFlow → QSRIR (static schedule) → LLVM →
executable. The reactor-uc tests in `../reactor-uc` cannot be used here,
since their bodies call the reactor-uc API (`reactor-uc/reactor-c.h`,
`validate`, `lf_is_present`, actions).

    LAMINAR=path/to/laminar python3 test/ulf/scripts/run_static.py
    ... run_static.py --update              # rewrite expected.tsv
    ... run_static.py Count.ulf --keep DIR  # one test, keep its files

Each test is compiled and run on 1 and on 2 cores. On 2 cores it has to pass
20 runs in a row, since races show up only sometimes. `expected.tsv` records
the first failing stage (`compile`, `run`) or `pass`; any change fails,
improvements too. Where the result depends on the machine, the entry lists
each possible one, as in `run|pass`: races on 2 cores show up on some machines
only, and a division by zero crashes laminar on x86 but not on ARM. `--update`
keeps such an entry while the result is one of them.

laminar may use at most 4 GB; above that it fails at `compile` instead of taking
the machine down.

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
