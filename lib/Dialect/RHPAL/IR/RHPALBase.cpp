#include "laminar/Dialect/RHPAL/IR/RHPALBase.h"

#include "laminar/Dialect/RHPAL/IR/RHPALOps.h"

using namespace mlir;
using namespace mlir::rhpal;

#include "laminar/Dialect/RHPAL/IR/RHPALBase.cpp.inc"

void RHPALDialect::initialize() { registerOps(); }
