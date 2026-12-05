fn main() {
    let manifest_dir = std::env::var("CARGO_MANIFEST_DIR").unwrap();
    let build_lib = std::env::var("RFLOW_BUILD_LIB").unwrap_or_else(|_| {
        let p = std::path::Path::new(&manifest_dir).join("../../../cmake-build-debug/lib");
        p.canonicalize().unwrap_or(p).display().to_string()
    });
    println!("cargo:rustc-link-search=native={build_lib}");
    println!("cargo:rustc-link-lib=dylib=RFlowCAPI");
    println!("cargo:rustc-link-arg=-Wl,-rpath,{build_lib}");
    println!("cargo:rerun-if-env-changed=RFLOW_BUILD_LIB");
}
