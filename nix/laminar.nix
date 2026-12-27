{lib, rustPlatform, stdenv, mlir, llvmPackages_22, mold, rflow, zlib, libxml2, makeWrapper}:
let
  this_llvm = llvmPackages_22;
  mlirPkg = mlir.packages.x86_64-linux.mlir;

  # The mlir package ships libMLIRCAPI*.a (static) but not a combined
  # libMLIR-C.so.  mlir-sys in shared mode requires libMLIR-C, so we build
  # it by bundling the individual C-API archives into one shared library.
  # This ensures mlir-sys and libRFlowCAPI.so both resolve LLVM through the
  # same libLLVM-22.so, preventing the "Option 'default' already exists" crash
  # caused by two LLVM instances initialising in the same process.
  mlirCShared = stdenv.mkDerivation {
    name = "libMLIR-C";
    nativeBuildInputs = [ this_llvm.clang ];
    phases = [ "buildPhase" "installPhase" ];
    buildPhase = ''
      clang -shared -fPIC \
        -Wl,--whole-archive \
        $(ls ${mlirPkg}/lib/libMLIRCAPI*.a) \
        -Wl,--no-whole-archive \
        -Wl,--allow-multiple-definition \
        -L${mlirPkg}/lib -lMLIR -lMLIRExecutionEngineShared -lLLVM-22 \
        -Wl,-soname,libMLIR-C.so \
        -o libMLIR-C.so
    '';
    installPhase = ''
      mkdir -p $out/lib
      cp libMLIR-C.so $out/lib/
    '';
  };
in rustPlatform.buildRustPackage {
  pname = "laminar";
  version = "0.1.0";
  src = ../frontend;

  cargoHash = "sha256-FcAM/jQuKyV5fw+JBsZXAlx40b3ReQ0wWYwNiOVsFLM=";

  nativeBuildInputs = [
    this_llvm.clang
    this_llvm.libclang
    mlirPkg
    mold
    makeWrapper
  ];

  buildInputs = [
    rflow
    zlib
    libxml2
    mlirCShared
    mlirPkg
  ];

  RFLOW_BUILD_LIB = "${rflow}/lib";
  RFLOW_INCLUDE_DIR = "${../include}";
  LIBCLANG_PATH = "${this_llvm.libclang.lib}/lib";
  LLVM_INCLUDE_DIR = "${mlirPkg}/include";
  NIX_CFLAGS_COMPILE = "-U_FORTIFY_SOURCE";
  # Force shared LLVM so mlir-sys and libRFlowCAPI.so use the same libLLVM-22.so.
  MLIR_SYS_LINK_SHARED = "1";

  # laminar runs clang to compile the reaction bodies and to link; use the clang
  # of the same LLVM, whose IR it reads.
  postFixup = ''
    wrapProgram $out/bin/laminar --prefix PATH : ${lib.makeBinPath [ this_llvm.clang ]}
  '';
}
