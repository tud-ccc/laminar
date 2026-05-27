{ pkgs, mlir}:
let 
  llvm = pkgs.llvmPackages_latest;
  lib = pkgs.lib;
  stdenv = pkgs.clangStdenv;
in
  #stdenv.mkShell
  stdenv.mkDerivation {
    name = "xx";
  nativeBuildInputs = with pkgs; [
    python3
    ninja
    cmake
    clang-tools
    llvm.bintools
    llvm.openmp
    llvm.clang-tools
    mlir.packages.x86_64-linux.mlir
    lit
    mold
    pkgs.cmake
    llvm.lldb
    pkgs.clang-tools
    llvm.clang 
    pkgs.gtest
  ];

  shellHook = ''
    export MLIR_DIR=${mlir.packages.x86_64-linux.mlir}/lib/cmake/mlir
    export LLVM_DIR=${mlir.packages.x86_64-linux.mlir}/lib/cmake/llvm
    #export CC=clang
    #export CXX=clang++
  '';

  buildInputs = [
    llvm.libcxx
  ];

  CPATH = builtins.concatStringsSep ":" [
    (lib.makeSearchPathOutput "dev" "include" [ llvm.libcxx ])
    (lib.makeSearchPath "resource-root/include" [ llvm.clang ])
  ];
}
