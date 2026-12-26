#!/usr/bin/env python3
"""Runs the tests of the static flow (laminar's default) and compares them with expected.tsv.

Each test is compiled with laminar and run, once per core count; on more than
one core it is run REPEAT times, since races show up only sometimes. A test
checks itself: it exits with 0 when its result is right, and with 1
otherwise. The result is the first stage that fails, or `pass`.

    LAMINAR=... python3 test/ulf/scripts/run_static.py
    ... run_static.py --update              # rewrite expected.tsv
    ... run_static.py Count.ulf --keep DIR  # one test, keep its files

Any change from expected.tsv fails, improvements too, so that the file always
says what works. An entry may list several statuses, as in `run|pass`, when
the result depends on the machine: races on more than one core, or a crash that
happens on x86 only.
"""
import argparse
import concurrent.futures
import os
import resource
import subprocess
import sys
import tempfile
from pathlib import Path

TESTS = Path(__file__).resolve().parent.parent / "static"
EXPECTED = TESTS / "expected.tsv"
CORES = [1, 2]
TIMEOUT = 10
# On more than one core a race may show up only sometimes; a test passes there
# only when it passes this many runs in a row.
REPEAT = 20
LOG_LIMIT = 100_000  # a program that never stops can print gigabytes
# laminar can allocate until the machine runs out of memory (Delay); stop it
# first. Set on this process, so that every command it runs inherits it.
MEMORY_LIMIT = 4 << 30


def run(args, cwd, env, timeout):
    """Whether the command exits with 0, and the end of its output."""
    with tempfile.TemporaryFile() as out:
        try:
            code = subprocess.run(args, cwd=cwd, env=env, stdout=out, stderr=subprocess.STDOUT,
                                  timeout=timeout).returncode
            note = "" if code == 0 else f"exit {code}"
        except subprocess.TimeoutExpired:
            code, note = None, f"timed out after {timeout} s"
        size = out.seek(0, os.SEEK_END)
        out.seek(max(0, size - LOG_LIMIT))
        log = out.read().decode(errors="replace")
    return code == 0, log + ("\n" + note if note else "")


def check(test, cores, laminar, work):
    """The first failing stage of one test on some cores, or `pass`, and its log."""
    work.mkdir(parents=True, exist_ok=True)
    # laminar puts its temporary files in TMPDIR; keep parallel runs apart.
    env = dict(os.environ, TMPDIR=str(work))
    ok, log = run([laminar, str(TESTS / test), "--cores", str(cores), "-o", "Main"], work, env, 120)
    if not ok:
        return "compile", log
    for i in range(1 if cores == 1 else REPEAT):
        ok, log = run([str(work / "Main")], work, env, TIMEOUT)
        if not ok:
            return "run", log + ("" if i == 0 else f"\n(failed on run {i + 1} of {REPEAT})")
    return "pass", ""


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("tests", nargs="*", help="paths relative to test/ulf/static")
    parser.add_argument("--update", action="store_true", help="rewrite expected.tsv")
    parser.add_argument("--keep", type=Path, help="keep the work files in this directory")
    parser.add_argument("-j", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    args = parser.parse_args()
    laminar = os.environ.get("LAMINAR")
    if not laminar:
        sys.exit("LAMINAR is not set")
    resource.setrlimit(resource.RLIMIT_AS, (MEMORY_LIMIT, MEMORY_LIMIT))

    expected = {}
    if EXPECTED.exists():
        for line in EXPECTED.read_text().splitlines():
            if line and not line.startswith("#"):
                test, *statuses = line.split("\t")
                expected[test] = [s.split("|") for s in statuses]
    tests = args.tests or sorted(str(p.relative_to(TESTS)) for p in TESTS.rglob("*.ulf"))
    jobs = [(test, cores) for test in tests for cores in CORES]

    with tempfile.TemporaryDirectory(prefix="static-tests-") as tmp:
        root = args.keep.resolve() if args.keep else Path(tmp)

        def one(job):
            test, cores = job
            work = root / f"{test.replace('/', '_')}.{cores}"
            return job, *check(test, cores, laminar, work)

        with concurrent.futures.ThreadPoolExecutor(args.j) as pool:
            results = {job: (status, log) for job, status, log in pool.map(one, jobs)}

    if args.update:
        lines = ["# test\t" + "\t".join(f"{c} core{'s' if c > 1 else ''}" for c in CORES)
                 + "\t(first failing stage, or pass; written by run_static.py --update)"]

        def entry(test, i, cores):
            # Keep an entry with several statuses while the result is one of them.
            status = results[(test, cores)][0]
            want = expected.get(test, [[]] * len(CORES))[i]
            return "|".join(want) if status in want else status

        lines += [test + "\t" + "\t".join(entry(test, i, c) for i, c in enumerate(CORES)) for test in tests]
        EXPECTED.write_text("\n".join(lines) + "\n")

    counts, changed = {}, []
    for test in tests:
        for i, cores in enumerate(CORES):
            status, log = results[(test, cores)]
            counts[status] = counts.get(status, 0) + 1
            want = expected.get(test, [[]] * len(CORES))[i]
            if not args.update and status not in want:
                changed.append((test, cores, status, want, log))
    order = ["compile", "run", "pass"]
    print(" ".join(f"{s}: {counts[s]}" for s in order if s in counts),
          f"({len(tests)} tests x {len(CORES)} core counts)")
    for test, cores, status, want, log in changed:
        print(f"\n{test} on {cores} core(s): now `{status}`, expected `{'|'.join(want) or None}`")
        print("  " + "\n  ".join(log.strip().splitlines()[-8:]))
    if changed:
        print(f"\n{len(changed)} result(s) changed; if intended, run with --update")
        sys.exit(1)


if __name__ == "__main__":
    main()
