//===- RFlow.cpp - C Interface for RFlow dialect --------------------------===//
//
// @author  Jiahong Bi (jiahong.bi@tu-dresden.de)
//===----------------------------------------------------------------------===//

#include "rflow-mlir-c/Dialect/RFlow.h"

#include "mlir-c/IR.h"
#include "mlir/CAPI/Registration.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

using namespace mlir;
using namespace mlir::rflow;

MLIR_DEFINE_CAPI_DIALECT_REGISTRATION(RFlow, rflow, RFlowDialect)

//===---------------------------------------------------------------------===//
// InputType
//===---------------------------------------------------------------------===//

bool mlirTypeIsAInputType(MlirType type)
{
    return isa<InputType>(unwrap(type));
}

MlirType mlirInputTypeGet(MlirType elementType)
{
    return wrap(
        InputType::get(unwrap(elementType).getContext(), unwrap(elementType)));
}

MlirType mlirInputTypeGetElementType(MlirType type)
{
    return wrap(llvm::cast<InputType>(unwrap(type)).getElementType());
}

//===---------------------------------------------------------------------===//
// OutputType
//===---------------------------------------------------------------------===//

bool mlirTypeIsAOutputType(MlirType type)
{
    return isa<OutputType>(unwrap(type));
}

MlirType mlirOutputTypeGet(MlirType elementType)
{
    return wrap(
        OutputType::get(unwrap(elementType).getContext(), unwrap(elementType)));
}

MlirType mlirOutputTypeGetElementType(MlirType type)
{
    return wrap(llvm::cast<OutputType>(unwrap(type)).getElementType());
}
