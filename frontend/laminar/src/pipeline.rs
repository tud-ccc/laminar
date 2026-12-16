use crate::ffi;
use std::ffi::{CStr, CString};
use std::fmt;
use std::path::Path;

#[derive(Debug)]
pub enum Error {
    PassFailed(&'static str),
    NullResult(&'static str),
    BadPath,
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Error::PassFailed(step) => write!(f, "pipeline step failed: {step}"),
            Error::NullResult(step) => write!(f, "null result from: {step}"),
            Error::BadPath => write!(f, "path contains interior NUL byte"),
        }
    }
}

impl std::error::Error for Error {}

fn check(result: mlir_sys::MlirLogicalResult, step: &'static str) -> Result<(), Error> {
    if result.value != 0 {
        Ok(())
    } else {
        Err(Error::PassFailed(step))
    }
}

pub fn run_rflow_to_qsrir(module: &melior::ir::Module, cores: usize, scheduler: &str, external_scheduler: &str) -> Result<(), Error> {
    let raw = unsafe { module.to_raw() };
    let sched_c = std::ffi::CString::new(scheduler).map_err(|_| Error::BadPath)?;
    let ext_c = std::ffi::CString::new(external_scheduler).map_err(|_| Error::BadPath)?;
    check(unsafe { ffi::runRFlowToQSRIR(raw, cores, sched_c.as_ptr(), ext_c.as_ptr()) }, "rflow-to-qsrir")
}

pub fn run_qsrir_to_mlir(module: &melior::ir::Module) -> Result<(), Error> {
    let raw = unsafe { module.to_raw() };
    check(unsafe { ffi::runQSRIRToMLIR(raw) }, "qsrir-to-mlir")
}

pub fn run_mlir_to_llvm(module: &melior::ir::Module) -> Result<(), Error> {
    let raw = unsafe { module.to_raw() };
    check(unsafe { ffi::runMLIRToLLVM(raw) }, "mlir-to-llvm")
}

pub fn emit_reaction_bodies(module: &melior::ir::Module) -> Result<String, Error> {
    let raw = unsafe { module.to_raw() };
    let ptr = unsafe { ffi::emitReactionBodies(raw) };
    if ptr.is_null() {
        return Err(Error::NullResult("emit-reaction-bodies"));
    }
    let s = unsafe { CStr::from_ptr(ptr) }.to_string_lossy().into_owned();
    unsafe { ffi::freeString(ptr) };
    Ok(s)
}

/// Writes reactor-uc C code to src-gen/<deployment>/ in the current directory.
pub fn emit_reactor_uc(module: &melior::ir::Module) -> Result<(), Error> {
    let raw = unsafe { module.to_raw() };
    check(unsafe { ffi::emitReactorUC(raw) }, "emit-reactor-uc")
}

pub fn inject_reaction_bodies(module: &melior::ir::Module, ll_path: &Path) -> Result<(), Error> {
    let raw = unsafe { module.to_raw() };
    let path_c = CString::new(ll_path.as_os_str().as_encoded_bytes()).map_err(|_| Error::BadPath)?;
    check(
        unsafe { ffi::injectReactionBodies(raw, path_c.as_ptr()) },
        "inject-reaction-bodies",
    )
}

pub fn emit_to_object_file(module: &melior::ir::Module, out_path: &Path) -> Result<(), Error> {
    let raw = unsafe { module.to_raw() };
    let path_c = CString::new(out_path.as_os_str().as_encoded_bytes()).map_err(|_| Error::BadPath)?;
    check(
        unsafe { ffi::emitToObjectFile(raw, path_c.as_ptr()) },
        "emit-to-object-file",
    )
}
