use mlir_sys::{MlirContext, MlirLogicalResult, MlirModule};
use std::ffi::c_char;

unsafe extern "C" {
    pub fn registerDialects(ctx: MlirContext);
    pub fn runRFlowToQSRIR(module: MlirModule, cores: usize, scheduler: *const c_char, external_scheduler: *const c_char) -> MlirLogicalResult;
    pub fn runQSRIRToMLIR(module: MlirModule) -> MlirLogicalResult;
    pub fn runMLIRToLLVM(module: MlirModule) -> MlirLogicalResult;
    pub fn emitReactionBodies(module: MlirModule) -> *mut c_char;
    pub fn freeString(s: *mut c_char);
    pub fn emitReactorUC(module: MlirModule) -> MlirLogicalResult;
    pub fn injectReactionBodies(module: MlirModule, path: *const c_char) -> MlirLogicalResult;
    pub fn emitToObjectFile(module: MlirModule, output_path: *const c_char) -> MlirLogicalResult;
}
