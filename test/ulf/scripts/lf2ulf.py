#!/usr/bin/env python3
"""Mechanical LF -> uLF conversion of the reactor-uc tests and benchmarks.

Only surface syntax that uLF spells differently is rewritten; every semantic
feature is left as written, so the frontend accepts or rejects it on its own:

- the `target` declaration and its properties are dropped,
- `main reactor` becomes `reactor Main` plus a deployment instantiating it,
- `x = new [w] R(args)` becomes `instance [w] x: R = R(args)`,
- reaction sources after the trigger list are marked with `=>`,
- imports are inlined and file-level preambles moved before all reactors.

    lf2ulf.py FILE.lf                 # print one converted file
    lf2ulf.py --import REACTOR_UC     # regenerate test/ulf/reactor-uc
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

CODE = re.compile(r"\{=.*?=\}", re.S)

# reactor-uc directories that hold runnable programs, and where they go inside
# each category.
# test/lf/src/failing does not pass with lfc either, and test/lf/src/lib only
# holds imported reactors, which are inlined.
SOURCES = {
    "test/lf/src": "",
    "test/lf/src/only_build": "only_build",
    "test/lf/src/legacy": "legacy",
    "benchmarks/src": "benchmarks",
}
CATEGORIES = ["basic", "federated", "logical-actions"]


def mask(text):
    blocks = []

    def keep(m):
        blocks.append(m.group(0))
        return f"\x00{len(blocks) - 1}\x00"

    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    text = CODE.sub(keep, text)
    text = re.sub(r"//[^\n]*|#[^\n]*", "", text)
    return text, blocks


def unmask(text, blocks):
    return re.sub(r"\x00(\d+)\x00", lambda m: blocks[int(m.group(1))], text)


def strip_target(text):
    m = re.search(r"\btarget\s+\w+\s*", text)
    if not m:
        return text
    end = m.end()
    if end < len(text) and text[end] == "{":
        depth = 0
        for i in range(end, len(text)):
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            if depth == 0:
                end = i + 1
                break
    if text[end:end + 1] == ";":
        end += 1
    return text[:m.start()] + text[end:]


def block_end(text, start):
    """Index after the brace block that opens at or after `start`."""
    depth = 0
    for i in range(text.index("{", start), len(text)):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        if depth == 0:
            return i + 1
    return len(text)


def top_level_preambles(text):
    """Removes file-level preambles (brace depth 0) and returns them."""
    found, depth, out, i = [], 0, [], 0
    while i < len(text):
        m = re.compile(r"preamble\s*\x00\d+\x00").match(text, i)
        if depth == 0 and m:
            found.append(m.group(0))
            i = m.end()
            continue
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        out.append(text[i])
        i += 1
    return "".join(out), found


def convert(path, seen, notes, imported_file=False):
    text, blocks = mask(Path(path).read_text())
    text = strip_target(text)
    imported = []
    for m in list(re.finditer(r"\bimport\s+([^;\n]*?)\s+from\s+\"([^\"]+)\"\s*;?", text)):
        dep = (Path(path).parent / m.group(2)).resolve()
        if dep.exists():
            if dep not in seen:
                seen.add(dep)
                imported.append(convert(dep, seen, notes, True))
            notes.add("import-inlined")
        else:
            notes.add("import-missing")
        text = text.replace(m.group(0), "")
    main = re.search(r"\b(main|federated)\s+reactor\b\s*(\w+)?\s*(\([^)]*\))?\s*\{", text)
    if main and imported_file:
        text = text[:main.start()] + text[block_end(text, main.start()):]
        main = None
    if main:
        notes.add(f"{main.group(1)}-reactor")
        params = main.group(3) or ""
        text = text[:main.start()] + f"reactor Main{params} {{" + text[main.end():]

    def instance(m):
        if m.group(4):
            notes.add("generic-instance")
        width = m.group(2) or ""
        return f"instance {width}{m.group(1)}:{m.group(3)}={m.group(3)}({m.group(5)})"
    text = re.sub(
        r"(\w+)\s*=\s*new\s*(\[[^\]]*\]\s*)?(\w+)\s*(<[^>]*>)?\s*\(([^)]*)\)(?:\s*;)?",
        instance, text)
    # LF lists reaction sources after the triggers; uLF marks them with `=>`.
    text = re.sub(
        r"(\breaction\s*\([^)]*\))\s*([\w.]+(?:\s*,\s*[\w.]+)*)(?=\s*(?:->|\x00|$))",
        lambda m: (notes.add("sources") or f"{m.group(1)} => {m.group(2)}"), text)
    text, preambles = top_level_preambles(text)
    if main:
        text += "\ndeployment { instance main:Main=Main() }\n"
    # Tidy what the removed comments, imports and preambles leave behind, while
    # the code bodies are still masked.
    text = re.sub(r"[ \t]+$", "", text, flags=re.M)
    text = re.sub(r"\n{3,}", "\n\n", text).strip("\n")
    pre = [unmask(p, blocks) for p in preambles]
    body = unmask(text, blocks)
    pres = [p for ps, _ in imported for p in ps] + pre
    bodies = [b for _, bs in imported for b in bs] + [body]
    return pres, bodies


def to_ulf(src, header=""):
    """The uLF text for one LF file and the notes on what was rewritten."""
    notes = set()
    src = Path(src).resolve()
    preambles, bodies = convert(src, {src}, notes)
    # File-level preambles must precede every reactor; the deployment stays last.
    # Imported files often repeat the same preamble; keep one of each.
    parts = list(dict.fromkeys(preambles)) + [b for b in bodies if b]
    return header + "\n\n".join(parts) + "\n", sorted(notes)


def category(ulf, notes):
    """The directory of a converted test: the feature that decides which flow can run it."""
    if "federated-reactor" in notes:
        return "federated"
    if re.search(r"\blogical\s+action\b", mask(ulf)[0]):
        return "logical-actions"
    return "basic"


def import_tree(reactor_uc):
    tests = Path(__file__).resolve().parent.parent / "reactor-uc"
    commit = subprocess.run(["git", "-C", str(reactor_uc), "rev-parse", "--short=12", "HEAD"],
                            capture_output=True, text=True).stdout.strip() or "unknown"
    for name in CATEGORIES:
        for old in (tests / name).rglob("*.ulf"):
            old.unlink()
    count = 0
    for source, target in SOURCES.items():
        for lf in sorted((reactor_uc / source).glob("*.lf")):
            header = (f"// Generated by lf2ulf.py from reactor-uc {source}/{lf.name}\n"
                      f"// (commit {commit}). Regenerate instead of editing.\n")
            text, notes = to_ulf(lf, header)
            out = tests / category(text, notes) / target
            out.mkdir(parents=True, exist_ok=True)
            (out / f"{lf.stem}.ulf").write_text(text)
            count += 1
    print(f"converted {count} files from reactor-uc {commit}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("file", nargs="?", type=Path)
    group.add_argument("--import", dest="reactor_uc", type=Path)
    args = parser.parse_args()
    if args.reactor_uc:
        import_tree(args.reactor_uc.resolve())
    else:
        text, notes = to_ulf(args.file)
        sys.stdout.write(text)
        print(" ".join(notes), file=sys.stderr)
