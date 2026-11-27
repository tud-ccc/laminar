#!/usr/bin/env bash
# Runs run.py on the checked-out commit and posts the result to GitHub as the
# commit status `ulf-tests (local)`, until CI can run on GitHub.
#
#   RFLOW_PARSER=... RFLOW_OPT=... RFLOW_TRANSLATE=... REACTOR_UC=... ci.sh
#   ci.sh --dry-run          # run, but do not post
#
# The tools must be built from the same commit. The working tree must be
# clean and the commit pushed, so that the status belongs to what GitHub shows.
set -euo pipefail

dry=0
[[ ${1:-} == --dry-run ]] && dry=1
here=$(cd "$(dirname "$0")" && pwd)
cd "$here"

for name in RFLOW_PARSER RFLOW_OPT; do
    [[ -n ${!name:-} ]] || { echo "$name is not set" >&2; exit 2; }
done
if [[ -n $(git status --porcelain --untracked-files=no) ]]; then
    echo "the working tree has changes; commit them first" >&2
    exit 2
fi
sha=$(git rev-parse HEAD)
if [[ $dry == 0 && -z $(git branch -r --contains "$sha") ]]; then
    echo "$sha is not pushed" >&2
    exit 2
fi

set +e
output=$(python3 run.py 2>&1)
code=$?
set -e
echo "$output"

# The first line of run.py's summary: "parse: 77 ... (184 tests, frontend only)"
summary=$(grep -m1 -E '^[a-z]+: [0-9]+.*tests' <<<"$output" || echo "run.py failed")
if [[ $code == 0 ]]; then state=success; else state=failure; fi
description="$summary"
[[ $code == 0 ]] || description="changed from expected.tsv; $summary"
description=${description:0:140}

echo
echo "status: $state - $description"
if [[ $dry == 1 ]]; then
    echo "(dry run, not posted)"
    exit $code
fi
repo=$(gh repo view --json nameWithOwner --jq .nameWithOwner)
gh api "repos/$repo/statuses/$sha" --silent \
    -f state="$state" -f context="ulf-tests (local)" -f description="$description"
echo "posted to $repo@${sha:0:7}"
exit $code
