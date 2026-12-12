# reactor-uc tests in uLF

The tests and benchmarks of [reactor-uc](https://github.com/lf-lang/reactor-uc),
converted from LF to uLF, with a runner that takes them through the RFlow
pipeline down to a running reactor-uc program. They are meant as a shared
corpus: for the frontend and the reactor-uc backend, and as input for the
static scheduler (`rflow-opt --rflow-to-qsrir`).

| directory | from reactor-uc | files |
|---|---|---|
| `test/` | `test/lf/src` | 65 |
| `test/legacy/` | `test/lf/src/legacy` | 111 |
| `test/only_build/` | `test/lf/src/only_build` (built, not run) | 2 |
| `benchmarks/` | `benchmarks/src` | 6 |

`test/lf/src/failing` is left out, since those fail with lfc too, and
`test/lf/src/lib` is inlined into the files that import it.

## Conversion

`lf2ulf.py` only rewrites what uLF spells differently: it drops the `target`
declaration, turns `main reactor` into `reactor Main` plus a deployment,
`x = new R()` into `instance x: R = R()`, marks reaction sources with `=>`,
and inlines imports. Everything else is left as written, so a test fails where
the toolchain lacks a feature, not where the conversion guessed. The files are
generated; regenerate them rather than editing them:

```bash
python3 test/ulf/reactor-uc/lf2ulf.py --import /path/to/reactor-uc
```

## Running

```bash
RFLOW_PARSER=.../ulf-parser RFLOW_OPT=.../rflow-opt \
  python3 test/ulf/reactor-uc/run.py              # frontend only, seconds
LAMINAR=.../laminar REACTOR_UC=/path/to/reactor-uc \
  ... run.py                                      # also build and run the C, minutes
... run.py --update                               # rewrite expected.tsv after a change
```

`expected.tsv` records for each test the first stage that fails, or `pass`:
`parse` (ulf-parser), `opt` (rflow-opt), `translate` (`laminar --emit
reactor-uc`, or rflow-translate when LAMINAR is not set), `build` (the generated C)
and `run` (exit code 0 within 10 s). The runner fails on any difference,
improvements included, so the file always says what works and a change that
makes tests pass shows up in its diff.

## Status

On `main` at the time of import (reactor-uc `ef57a23cc4cd`):

| stage reached | tests |
|---|---|
| pass | 18 |
| fails at run | 9 |
| fails at build | 40 |
| fails at opt | 2 |
| fails at parse | 115 |

Most parse failures are frontend features that are not implemented yet:
initializers other than literals, C type names such as `int32_t`,
`instant_t` and `unsigned`, deadlines, reactor-local preambles, and some
connection forms. Most build failures come from reaction bodies that use the
LF C API in ways the backend does not generate yet, and from reactors nested
in other reactors' headers. Six of the run failures are tests that end through
the target property `timeout`, which uLF has no equivalent for; the
conversion drops it, so they run until the runner's timeout.
