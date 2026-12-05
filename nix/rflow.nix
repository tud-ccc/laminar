{stdenvAdapters, llvmPackages_22, mlir, ninja, cmake, lit, mold}:
let 
  this_llvm = llvmPackages_22;
  stdenv = stdenvAdapters.useMoldLinker this_llvm.stdenv;
in stdenv.mkDerivation {
  name = "laminar";
  version = "v0.1";

  src = ../.;

  nativeBuildInputs = [
    ninja
    cmake
    this_llvm.clang-tools
    this_llvm.bintools
    this_llvm.openmp
    this_llvm.lldb
    this_llvm.clang
    this_llvm.libclang
    mlir.packages.x86_64-linux.mlir
    lit
    mold
    cmake
    #gtest
  ];
  configurePhase = ''
  cmake -S . -B build -G Ninja \
        -DCMAKE_C_COMPILER=clang \
        -DCMAKE_CXX_COMPILER=clang++ \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DCMAKE_CXX_STANDARD=20 \
        -DLLVM_USE_LINKER=mold \
        -DMLIR_DIR=$LLVM_DIR/build/lib/cmake/mlir \
        -DLLVM_DIR=$LLVM_DIR/build/lib/cmake/llvm \
        -DLLVM_EXTERNAL_LIT=$LLVM_DIR/build/bin/llvm-lit \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  '';
  buildPhase = ''
    cmake --build build
  '';
  installPhase = ''
    mkdir -p $out/bin $out/lib
    cp ./build/bin/* $out/bin
    find ./build/lib -maxdepth 2 -name "libRFlowCAPI*" -exec cp {} $out/lib/ \;
  '';
}
