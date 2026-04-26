/// C API declarations for the rflow dialect.
///
/// @file
/// @author     Jiahong Bi (jiahong.bi@tu-dresden.de)
#ifndef DPE_MLIR_C_DIALECT_RFLOW_H
#define DPE_MLIR_C_DIALECT_RFLOW_H

#include "mlir-c/IR.h"
#include "mlir-c/Support.h"

#ifdef __cplusplus
extern "C" {
#endif

MLIR_DECLARE_CAPI_DIALECT_REGISTRATION(RFlow, rflow);

//===---------------------------------------------------------------------===//
// InputType
//===---------------------------------------------------------------------===//

/// Returns `true` if the given type is a rflow::InputType dialect type.
MLIR_CAPI_EXPORTED bool mlirTypeIsAInputType(MlirType type);

/// Creates an rflow.InputType type.
MLIR_CAPI_EXPORTED MlirType mlirInputTypeGet(MlirType elementType);

/// Get the element type of rflow::InputType
MLIR_CAPI_EXPORTED MlirType mlirInputTypeGetElementType(MlirType type);

//===---------------------------------------------------------------------===//
// OutputType
//===---------------------------------------------------------------------===//

/// Returns `true` if the given type is a rflow::OutputType dialect type.
MLIR_CAPI_EXPORTED bool mlirTypeIsAOutputType(MlirType type);

/// Creates an rflow.OutputType type.
MLIR_CAPI_EXPORTED MlirType mlirOutputTypeGet(MlirType elementType);

/// Get the element type of rflow::OutputType
MLIR_CAPI_EXPORTED MlirType mlirOutputTypeGetElementType(MlirType type);

#ifdef __cplusplus
}
#endif

#endif
