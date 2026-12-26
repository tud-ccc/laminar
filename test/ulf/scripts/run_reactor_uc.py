#!/usr/bin/env python3
"""Runs the converted reactor-uc tests and compares them with expected.tsv.

Each test goes through the stages below and is recorded with the first stage
that fails, or `pass`. The frontend stages always run. LAMINAR or RFLOW_TRANSLATE
also generates the C (laminar --emit reactor-uc, or rflow-translate on the
checked MLIR; LAMINAR wins), and REACTOR_UC also builds and runs it. When later
stages are left out, a test only has to get past the stages that ran.

    RFLOW_PARSER=... RFLOW_OPT=... python3 test/ulf/scripts/run_reactor_uc.py
    LAMINAR=... (also)                                # generate the C too
    LAMINAR=... REACTOR_UC=... (also)                 # build and run the C too
    ... run_reactor_uc.py --update                    # rewrite expected.tsv (needs C)
    ... run_reactor_uc.py basic/Bank.ulf --keep DIR  # one test, keep its files

Any change from expected.tsv fails, improvements too, so that the file always
says what works. A test passes `run` when it exits with 0 within the timeout;
only_build tests stop after `build`, as in reactor-uc.
"""
import argparse
import concurrent.futures
import os
import subprocess
import sys
import tempfile
from pathlib import Path

TESTS = Path(__file__).resolve().parent.parent / "reactor-uc"
EXPECTED = TESTS / "expected.tsv"
# `frontend` and `emitted`: passed every stage that ran, but later ones were left out.
STAGES = ["parse", "opt", "frontend", "translate", "emitted", "build", "run", "pass"]
TIMEOUT = 10


def run(args, cwd, timeout=120, **kwargs):
    try:
        result = subprocess.run(args, cwd=cwd, capture_output=True, text=True,
                                timeout=timeout, **kwargs)
        return result.returncode == 0, result.stdout + result.stderr
    except subprocess.TimeoutExpired:
        return False, f"timed out after {timeout} s"


def last_stage(env):
    """What a test gets when every stage that runs succeeds."""
    if not (env.get("LAMINAR") or env.get("RFLOW_TRANSLATE")):
        return "frontend"
    return "pass" if env.get("REACTOR_UC") else "emitted"


def check(test, env, work):
    """The first failing stage of one test, or `pass`, and the log of that stage."""
    work.mkdir(parents=True, exist_ok=True)
    try:
        parsed = subprocess.run([env["RFLOW_PARSER"], str(TESTS / test)], cwd=work,
                                capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired:
        return "parse", "timed out after 120 s"
    if parsed.returncode != 0:
        return "parse", parsed.stderr
    (work / "input.mlir").write_text(parsed.stdout)
    ok, log = run([env["RFLOW_OPT"], "--mlir-print-debuginfo", "input.mlir",
                   "-o", "checked.mlir"], work)
    if not ok:
        return "opt", log
    if last_stage(env) == "frontend":
        return "frontend", ""
    if env.get("LAMINAR"):
        ok, log = run([env["LAMINAR"], str(TESTS / test), "--emit", "reactor-uc"], work)
    else:
        ok, log = run([env["RFLOW_TRANSLATE"], "checked.mlir", "--emit-reactor-uc"], work)
    if not ok:
        return "translate", log
    if last_stage(env) == "emitted":
        return "emitted", ""
    generated = work / "src-gen" / "deployment"
    link = generated / "reactor-uc"
    if not link.exists():
        link.symlink_to(Path(env["REACTOR_UC"]).resolve(), target_is_directory=True)
    # As in test/Target/ReactorUC: avoid a DEBUG message with too few arguments.
    ok, log = run(["cmake", "-S", str(generated), "-B", "build", "-G", "Ninja",
                   "-DBUILD_LF_TESTS=OFF",
                   "-DCMAKE_C_FLAGS=-DLF_LOG_LEVEL_CONN=LF_LOG_LEVEL_INFO"], work)
    if ok:
        ok, log = run(["cmake", "--build", "build"], work, timeout=300)
    if not ok:
        return "build", log
    if "/only_build/" in test:
        return "pass", ""
    ok, log = run([str(work / "build" / "Main")], work, timeout=TIMEOUT)
    return ("pass", "") if ok else ("run", log)


def reached(status):
    """How far a status got: the index of its failing stage."""
    return STAGES.index(status)


def matches(actual, expected):
    # Later stages were left out: the test must be expected to get past this one.
    if actual in ("frontend", "emitted"):
        return reached(expected) > reached(actual)
    return actual == expected


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("tests", nargs="*", help="paths relative to test/ulf/reactor-uc")
    parser.add_argument("--update", action="store_true", help="rewrite expected.tsv")
    parser.add_argument("--keep", type=Path, help="keep the work files in this directory")
    parser.add_argument("-j", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    args = parser.parse_args()
    env = os.environ
    for name in ("RFLOW_PARSER", "RFLOW_OPT"):
        if not env.get(name):
            sys.exit(f"{name} is not set")
    if args.update and last_stage(env) != "pass":
        sys.exit("--update needs REACTOR_UC, and LAMINAR or RFLOW_TRANSLATE")

    expected = {}
    if EXPECTED.exists():
        for line in EXPECTED.read_text().splitlines():
            if line and not line.startswith("#"):
                test, status = line.split("\t")
                expected[test] = status
    tests = args.tests or sorted(str(p.relative_to(TESTS)) for p in TESTS.rglob("*.ulf"))

    with tempfile.TemporaryDirectory(prefix="reactor-uc-tests-") as tmp:
        root = args.keep.resolve() if args.keep else Path(tmp)

        def one(test):
            return test, *check(test, env, root / test.replace("/", "_"))

        with concurrent.futures.ThreadPoolExecutor(args.j) as pool:
            results = sorted(pool.map(one, tests))

    if args.update:
        lines = ["# test\tfirst failing stage, or pass (written by run_reactor_uc.py --update)"]
        lines += [f"{test}\t{status}" for test, status, _ in results]
        EXPECTED.write_text("\n".join(lines) + "\n")

    counts, changed = {}, []
    for test, status, log in results:
        counts[status] = counts.get(status, 0) + 1
        want = expected.get(test)
        if not args.update and (want is None or not matches(status, want)):
            changed.append((test, status, want, log))
    scope = {"frontend": ", frontend only", "emitted": ", C not built"}.get(last_stage(env), "")
    print(" ".join(f"{s}: {n}" for s, n in sorted(counts.items(), key=lambda i: reached(i[0]))),
          f"({len(results)} tests{scope})")
    for test, status, want, log in changed:
        print(f"\n{test}: now `{status}`, expected `{want}`")
        print("  " + "\n  ".join(log.strip().splitlines()[-8:]))
    if changed:
        print(f"\n{len(changed)} test(s) changed; if intended, run with --update")
    return 1 if changed else 0


if __name__ == "__main__":
    sys.exit(main())
