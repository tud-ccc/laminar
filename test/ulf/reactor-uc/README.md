# reactor-uc tests in uLF

The tests and benchmarks of [reactor-uc](https://github.com/lf-lang/reactor-uc),
converted from LF to uLF, with a runner that takes them through the RFlow
pipeline down to a running reactor-uc program. They are meant as a shared
corpus: for the frontend and the reactor-uc backend, and as input for the
static scheduler (`rflow-opt --rflow-to-qsrir`).

The tests are sorted by the feature that decides which flow can run them.
`lf2ulf.py` picks the category from the content of each file:

| directory | tests | contains |
|---|---|---|
| `basic/` | 122 | everything else |
| `federated/` | 22 | a `federated reactor` |
| `logical-actions/` | 40 | a `logical action`, which the static scheduler does not support |

Inside a category, `legacy/`, `only_build/` (built, not run) and `benchmarks/`
hold the files from those directories of reactor-uc, and the rest comes from
`test/lf/src`.

`test/lf/src/failing` is left out, since those fail with lfc too, and
`test/lf/src/lib` is inlined into the files that import it.

## Conversion

`../scripts/lf2ulf.py` only rewrites what uLF spells differently: it drops the `target`
declaration, turns `main reactor` into `reactor Main` plus a deployment,
`x = new R()` into `instance x: R = R()`, marks reaction sources with `=>`,
and inlines imports. Everything else is left as written, so a test fails where
the toolchain lacks a feature, not where the conversion guessed. The files are
generated; regenerate them rather than editing them:

```bash
python3 test/ulf/scripts/lf2ulf.py --import /path/to/reactor-uc
```

## Running

```bash
RFLOW_PARSER=.../ulf-parser RFLOW_OPT=.../rflow-opt \
  python3 test/ulf/scripts/run_reactor_uc.py  # frontend only, seconds
LAMINAR=.../laminar ... run_reactor_uc.py     # also generate the C, as in CI
LAMINAR=.../laminar REACTOR_UC=/path/to/reactor-uc \
  ... run_reactor_uc.py                       # also build and run the C, minutes
... run_reactor_uc.py --update                # rewrite expected.tsv after a change
```

`expected.tsv` records for each test the first stage that fails, or `pass`:
`parse` (ulf-parser), `opt` (rflow-opt), `translate` (`laminar --emit
reactor-uc`, or rflow-translate when LAMINAR is not set), `build` (the generated C)
and `run` (exit code 0 within 10 s). The runner fails on any difference,
improvements included, so the file always says what works and a change that
makes tests pass shows up in its diff.

## Status

After #9 (reactor-uc `ef57a23cc4cd`):

| stage reached | basic | federated | logical-actions | total |
|---|---|---|---|---|
| pass | 9 | 6 | 3 | 18 |
| fails at run | 15 | 1 | 0 | 16 |
| fails at build | 43 | 2 | 25 | 70 |
| fails at translate | 2 | 0 | 1 | 3 |
| fails at parse | 53 | 13 | 11 | 77 |

Most parse failures are frontend features that are not implemented yet: array,
generic and custom types, deadlines, reactor-local preambles, and some
connection forms. Most build failures come from reaction bodies that use the
LF C API in ways the backend does not generate yet, and from the headers of
nested reactors, which the generated C does not find. Nine of the run failures
are tests that end through the target property `timeout`, which uLF has no
equivalent for; the conversion drops it, so they run until the runner's timeout.
