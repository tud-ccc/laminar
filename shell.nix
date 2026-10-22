{ pkgs, mlir }:
let
  this_llvm = pkgs.llvmPackages_22;
  lib = pkgs.lib;
  stdenv = pkgs.stdenvAdapters.useMoldLinker this_llvm.stdenv;
  #stdenv = this_llvm.stdenv;
in
stdenv.mkDerivation {
  name = "rflow-env";
  nativeBuildInputs = with pkgs; [
    python3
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
    pkgs.cmake
    pkgs.gtest
  ];

  NIX_CFLAGS_COMPILE = [ "-U_FORTIFY_SOURCE" ];

  shellHook = ''
    export MLIR_DIR=${mlir.packages.x86_64-linux.mlir}/lib/cmake/mlir
    export LLVM_DIR=${mlir.packages.x86_64-linux.mlir}/lib/cmake/llvm
    export LLVM_INCLUDE_DIR=${mlir.packages.x86_64-linux.mlir}/include
    export RFLOW_INCLUDE_DIR=$(git rev-parse --show-toplevel)/include
    export LIBCLANG_PATH=${this_llvm.libclang.lib}/lib
    #export CC=clang
    #export CXX=clang++
  '';

  buildInputs = [
    this_llvm.libcxx
    pkgs.zlib
    pkgs.libxml2
    # Ensure your MLIR derivation is listed here if it isn't already

  ];

  CPATH = builtins.concatStringsSep ":" [
    (lib.makeSearchPathOutput "dev" "include" [ this_llvm.libcxx ])
    (lib.makeSearchPath "resource-root/include" [ this_llvm.clang ])
  ];
}
