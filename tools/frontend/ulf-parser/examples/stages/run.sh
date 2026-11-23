#!/usr/bin/env bash
# Walks one LF program through every stage of the frontend and down to C.
#
#   source .cache/frontend-env.sh          # from the repository root
#   tools/frontend/ulf-parser/examples/stages/run.sh [stages|c|groups|all]
#
# stages  ulf-parser --stages Workers.ulf: AST, elaborate() calls, MLIR
# c       Workers.ulf through rflow-opt, rflow-translate, CMake, and run it
# groups  Groups.ulf: one C connection object per rflow.connect, and run it
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
: "${RFLOW_PARSER:?source .cache/frontend-env.sh first}"
: "${RFLOW_OPT:?}" "${RFLOW_TRANSLATE:?}" "${REACTOR_UC:?}"
work=$(mktemp -d "${TMPDIR:-/tmp}/ulf-stages.XXXXXX")
trap 'rm -rf "$work"' EXIT

step() { printf '\n\033[1m$ %s\033[0m\n' "$*"; }

# MLIR and C for one program in $work/$1.
lower() {
  mkdir -p "$work/$1" && cd "$work/$1"
  "$RFLOW_PARSER" "$here/$1.ulf" 2>/dev/null > input.mlir
  "$RFLOW_OPT" --mlir-print-debuginfo input.mlir -o checked.mlir
  "$RFLOW_TRANSLATE" checked.mlir --emit-reactor-uc > /dev/null
}

stages() {
  step "ulf-parser --stages Workers.ulf"
  "$RFLOW_PARSER" --stages "$here/Workers.ulf" 2>/dev/null
}

c() {
  step "ulf-parser Workers.ulf | rflow-opt | rflow-translate --emit-reactor-uc"
  lower Workers
  ls src-gen/deployment/Main
  step "grep lf_connect src-gen/deployment/Main/Main.c"
  grep lf_connect src-gen/deployment/Main/Main.c | sed 's/^ *//'
  build_and_run
}

# Build the C in the current directory against reactor-uc and run it.
build_and_run() {
  step "cmake --build build && ./build/Main"
  ln -s "$(cd "$REACTOR_UC" && pwd)" src-gen/deployment/reactor-uc
  # As in test/Target/ReactorUC: the runtime's Connection_register_downstream
  # DEBUG message has more placeholders than arguments, so keep it off.
  cmake -S src-gen/deployment -B build -G Ninja -DBUILD_LF_TESTS=OFF \
    -DCMAKE_C_FLAGS=-DLF_LOG_LEVEL_CONN=LF_LOG_LEVEL_INFO > /dev/null
  cmake --build build > /dev/null
  ./build/Main 2>&1 | grep -v -E 'DEBUG|INFO|WARN'
}

groups() {
  step "ulf-parser --stages Groups.ulf   (MLIR: four rflow.connect)"
  "$RFLOW_PARSER" --stages "$here/Groups.ulf" 2>/dev/null | sed -n '/== 7/,$p'
  lower Groups
  step "grep CONNECTION src-gen/deployment/Main/Main.h   (C: one object per connect, two slots on a.out)"
  grep -E 'CONNECTION_STRUCT|CHILD_OUTPUT_CONNECTIONS' src-gen/deployment/Main/Main.h | sed 's/^ *//'
  step "grep lf_connect src-gen/deployment/Main/Main.c"
  grep lf_connect src-gen/deployment/Main/Main.c | sed 's/^ *//'
  build_and_run
}

case "${1:-all}" in
  stages) stages ;;
  c) c ;;
  groups) groups ;;
  all) stages; c; groups ;;
  *) echo "usage: $0 [stages|c|groups|all]" >&2; exit 2 ;;
esac
