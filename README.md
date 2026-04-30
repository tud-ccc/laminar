
## About the project

This repo is the central compiler infrastructure for the reactor dataflow compilation.
All analysis, optimization, and backend code generation through the dialects and passes
are defined here.

The compiler is built on top of [MLIR](https://mlir.llvm.org/), which allows each
stage of the pipeline to be expressed as a dialect lowering — from high-level
reactor dataflow graph descriptions down to target-specific output.

## Prerequisites

Built and tested against
[`llvm-21.1.8`](https://github.com/llvm/llvm-project/tree/llvmorg-21.1.8).
Python tooling is managed with [uv](https://github.com/astral-sh/uv).

**Toolchain**

| Tool | Version |
|---|---|
| `clang` / `clang++` | ≥ 18 |
| `ninja` | any recent |
| `lld` or `mold` | any recent |
| `uv` | any recent |

**Building LLVM/MLIR**

The Python bindings require MLIR to be built with Python support enabled.
Set `$LLVM_DIR` to the llvm-project source root and `$VENV_DIR` to where you
want the virtual environment to live.

```bash
# Set up the Python virtual environment
uv venv $VENV_DIR -p 3.12
uv pip install -r $LLVM_DIR/mlir/python/requirements.txt -p $VENV_DIR/bin/python

# Configure and build LLVM/MLIR
cmake -S $LLVM_DIR/llvm -B $LLVM_DIR/build -G Ninja \
      -DCMAKE_C_COMPILER=clang \
      -DCMAKE_CXX_COMPILER=clang++ \
      -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_CXX_STANDARD=17 \
      -DLLVM_TARGETS_TO_BUILD="host" \
      -DLLVM_ENABLE_PROJECTS="mlir" \
      -DLLVM_USE_LINKER=mold \
      -DBUILD_SHARED_LIBS=1 \
      -DLLVM_INSTALL_UTILS=ON \
      -DLLVM_ENABLE_ASSERTIONS=ON \
      -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
      -DPython_EXECUTABLE="$VENV_DIR/bin/python" \
      -DPython3_EXECUTABLE="$VENV_DIR/bin/python3" \
      -DMLIR_ENABLE_BINDINGS_PYTHON=ON \
      -DMLIR_ENABLE_EXECUTION_ENGINE=ON \
      -DLLVM_BUILD_TOOLS=ON \
      -DMLIR_BUILD_MLIR_C_DYLIB=ON \
      -DLLVM_OPTIMIZED_TABLEGEN=ON
cmake --build $LLVM_DIR/build

# Configure the Python package
cat >> $VENV_DIR$/bin/activate << 'EOF'

export PYTHONPATH=$LLVM_DIR/build/tools/mlir/python_packages/mlir_core:$PYTHONPATH
export LD_LIBRARY_PATH=$LLVM_DIR/build/lib:$LD_LIBRARY_PATH
EOF
```

> Swap `-DLLVM_USE_LINKER=mold` for `lld` if mold is unavailable.

## Build the Project

Assumes `$LLVM_DIR` and `$VENV_DIR` are set as described above.

Then configure and build:

```bash
cmake -S . -B build -G Ninja \
      -DCMAKE_C_COMPILER=clang \
      -DCMAKE_CXX_COMPILER=clang++ \
      -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_CXX_STANDARD=20 \
      -DLLVM_USE_LINKER=mold \
      -DMLIR_DIR=$LLVM_DIR/build/lib/cmake/mlir \
      -DLLVM_DIR=$LLVM_DIR/build/lib/cmake/llvm \
      -DLLVM_EXTERNAL_LIT=$LLVM_DIR/build/bin/llvm-lit \
      -DPython_EXECUTABLE="$VENV_DIR/bin/python" \
      -DPython3_EXECUTABLE="$VENV_DIR/bin/python3" \
      -DMLIR_ENABLE_BINDINGS_PYTHON=ON \
      -DMLIR_PYTHON_PACKAGE_PREFIX=mlir_rflow \
      -DMLIR_BINDINGS_PYTHON_INSTALL_PREFIX=mlir_rflow \
      -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build

# Configure the Python package
cat >> $VENV_DIR$/bin/activate << 'EOF'

export PYTHONPATH=$PWD$/build:$PYTHONPATH
EOF
```

To build the `Doxygen` and `Sphinx` documentation:
```bash
cmake --build build --target rflow-mlir-doc
```
