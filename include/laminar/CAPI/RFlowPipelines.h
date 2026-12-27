/// C API for driving the rflow compilation pipeline in-process.
///
/// All pipeline functions operate on an MlirModule and modify it in place.
/// They return an MlirLogicalResult that can be tested with
/// mlirLogicalResultIsSuccess / mlirLogicalResultIsFailure.
///
/// Intended use from Rust (via mlir-sys):
///   1. registerDialects(ctx)        -- load rflow + standard dialects
///   2. emitReactionBodies(mod)       -- extract C stubs while still in RFlow dialect
///   3. <compile reaction bodies .c to .ll with clang>
///   4. runRFlowToQSRIR(mod, cores, scheduler) -- RFlow→QSRIR (discards rflow ops)
///   5. runQSRIRToMLIR(mod)
///   6. runMLIRToLLVM(mod)
///   7. injectReactionBodies(mod, bodies_ll_path)
///   8. emitToObjectFile(mod, output_path)
///
/// @file

#pragma once

#include "mlir-c/IR.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Register all rflow and standard dialects into the given context and load
/// them so they are available to the pass manager.
void registerDialects(MlirContext ctx);

/// Run the rflow-to-qsrir-optimized pipeline (RFlowToQSRIR + QSRIR
/// optimisation passes + standard cleanup passes).
/// scheduler: "greedy" | "load-filling" | "external"
/// external_scheduler: path to external scheduler binary (only used when scheduler="external")
MlirLogicalResult runRFlowToQSRIR(MlirModule module, size_t cores, const char* scheduler,
                                   const char* external_scheduler);

/// Run the qsrir-to-mlir pipeline (QSRIRToMLIR + canonicalize + CSE + DCE).
MlirLogicalResult runQSRIRToMLIR(MlirModule module);

/// Run the mlir-to-llvm pipeline (SCF→CF, arith/memref/func/cf→LLVM,
/// reconcile casts).
MlirLogicalResult runMLIRToLLVM(MlirModule module);

/// Inject compiled reaction-body definitions from a .ll file into the module.
/// Must be called after rflowRunMLIRToLLVM so both modules are in LLVM dialect.
MlirLogicalResult injectReactionBodies(MlirModule module,
                                            const char* bodies_ll_path);

/// Emit reaction-body stubs as a NUL-terminated C source string.
/// Returns a malloc'd string on success, or NULL on failure.
/// The caller must free the result with rflowFreeString.
char* emitReactionBodies(MlirModule module);

/// Emit reactor-uc C code for every deployment in the module (which must still
/// be in the RFlow dialect). Writes src-gen/<deployment>/ in the current
/// directory, as `rflow-translate --emit-reactor-uc` does.
MlirLogicalResult emitReactorUC(MlirModule module);

/// Free a string returned by rflowEmitReactionBodies.
void freeString(char* s);

/// Translate the module (which must already be in LLVM dialect after
/// runMLIRToLLVM + injectReactionBodies) to native machine code and write an
/// ELF object file to output_path.
MlirLogicalResult emitToObjectFile(MlirModule module, const char* output_path);

#ifdef __cplusplus
}
#endif
