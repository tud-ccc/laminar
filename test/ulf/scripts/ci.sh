#!/usr/bin/env bash
# Runs the uLF test suites on the checked-out commit and posts each result to
# GitHub as a commit status (CI in tests.yml runs only the frontend):
#
#   run_reactor_uc.py -> `ulf-tests (local)`     needs RFLOW_PARSER, RFLOW_OPT
#                                                (and LAMINAR, REACTOR_UC for C)
#   run_static.py     -> `static-tests (local)`  needs LAMINAR
#
#   ci.sh                    # every suite whose tools are set
#   ci.sh --dry-run          # run, but do not post
#
# The tools must be built from the same commit. The working tree must be
# clean and the commit pushed, so that the status belongs to what GitHub shows.
set -euo pipefail

dry=0
[[ ${1:-} == --dry-run ]] && dry=1
cd "$(dirname "$0")"

if [[ -n $(git status --porcelain --untracked-files=no) ]]; then
    echo "the working tree has changes; commit them first" >&2
    [[ $dry == 1 ]] || exit 2
fi
sha=$(git rev-parse HEAD)
if [[ $dry == 0 && -z $(git branch -r --contains "$sha") ]]; then
    echo "$sha is not pushed" >&2
    exit 2
fi
[[ $dry == 1 ]] || repo=$(gh repo view --json nameWithOwner --jq .nameWithOwner)

failed=0
suite() {  # suite <script> <status context>
    echo "== $1"
    set +e
    output=$(python3 "$1" 2>&1)
    code=$?
    set -e
    echo "$output"
    # The summary line of the script: "parse: 77 ... (184 tests ...)"
    summary=$(grep -m1 -E '^[a-z]+: [0-9]+.*tests' <<<"$output" || echo "$1 failed")
    if [[ $code == 0 ]]; then state=success; else state=failure; failed=1; fi
    description="$summary"
    [[ $code == 0 ]] || description="changed from expected.tsv; $summary"
    description=${description:0:140}
    echo "status: $2 $state - $description"
    if [[ $dry == 1 ]]; then
        echo "(dry run, not posted)"
    else
        gh api "repos/$repo/statuses/$sha" --silent \
            -f state="$state" -f context="$2" -f description="$description"
        echo "posted to $repo@${sha:0:7}"
    fi
    echo
}

ran=0
if [[ -n ${RFLOW_PARSER:-} && -n ${RFLOW_OPT:-} ]]; then
    suite run_reactor_uc.py "ulf-tests (local)"; ran=1
fi
if [[ -n ${LAMINAR:-} ]]; then
    suite run_static.py "static-tests (local)"; ran=1
fi
if [[ $ran == 0 ]]; then
    echo "set RFLOW_PARSER and RFLOW_OPT, or LAMINAR" >&2
    exit 2
fi
exit $failed
