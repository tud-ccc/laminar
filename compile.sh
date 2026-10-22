#!/run/current-system/sw/bin/bash
set -euo pipefail

RFLOW_DIR=/home/tanneberger/workspace/reactor-uc/rflow-mlir/
MLIR_BIN=/nix/store/8si13wc0a0c906f3xclzjwhvxdq170i0-mlir-a255c1ed36a1d06f79bd2633ba9f8d900153007c/bin
RFLOW_OPT="$RFLOW_DIR/cmake-build-debug/bin/rflow-opt"
RFLOW_TRANSLATE="$RFLOW_DIR/cmake-build-debug/bin/rflow-translate"
ULF_PARSER="$RFLOW_DIR/tools/frontend/target/debug/ulf-parser"

INPUT=${1:?Usage: compile.sh <input.ulf> [output.o [runtime.c [cores]]]}
OUTPUT=${2:-program.o}
RUNTIME=${3:-$RFLOW_DIR/helper/runtime.c}
CORES=${4:-1}

RFLOW_INPUT="/tmp/rflow.mlir"
QSRIR_INPUT="/tmp/qsrir.mlir"
REACTION_BODIES="/tmp/bodies.c"
REACTION_BODIES_LL="/tmp/bodies.ll"
OBJECT="/tmp/object.o"

echo "Parsing $INPUT"
# Check if ulf file
if [[ "$INPUT" == *.ulf ]]; then
  $ULF_PARSER $INPUT > "$RFLOW_INPUT"
  echo $?
else
  exit 1
fi

#echo "reactor-uc code-generation $INPUT"
#$RFLOW_TRANSLATE --emit-reactor-uc $RFLOW_INPUT

echo "Emitting reaction bodies"
$RFLOW_TRANSLATE --emit-reaction-bodies $RFLOW_INPUT > $REACTION_BODIES

echo "Compiling Reaction Bodies to LLVM IR"
clang -O2 -S -emit-llvm -fPIC -DPLATFORM_POSIX \
  -I./src-gen/deployment/ \
  -o "$REACTION_BODIES_LL" "$REACTION_BODIES"
  #-I/home/tanneberger/workspace/reactor-uc/reactor-uc/include \

# Detect whether input is already QSRIR/MLIR or raw rflow source
if [[ "$RFLOW_INPUT" == *.mlir ]]; then
  $RFLOW_OPT --rflow-to-qsrir-optimized="cores=$CORES" $RFLOW_INPUT > "$QSRIR_INPUT"
else
  exit 1
fi

$RFLOW_OPT --qsrir-to-mlir --mlir-to-llvm \
  "--inject-reaction-bodies=file=$REACTION_BODIES_LL" \
  "$QSRIR_INPUT" > "/tmp/qsrir_bodies.mlir"

$MLIR_BIN/mlir-translate --mlir-to-llvmir "/tmp/qsrir_bodies.mlir" \
  | llc -filetype=obj -relocation-model=pic -o "$OBJECT"

echo "Object file written to $OBJECT"
echo "Link with: clang $OBJECT runtime.o -lpthread -o $OUTPUT"

clang -O2 -DCORES="$CORES" -c "$RUNTIME" -o runtime.o
clang "$OBJECT" runtime.o -lpthread -o $OUTPUT
