#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFOps.h"

using namespace mlir;
using namespace mlir::lf;

// 包含 TableGen 生成的方言定义
#include "Dialect/lf/IR/LFDialect.cpp.inc"

void LFDialect::initialize() { registerOps(); }