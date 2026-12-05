#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "laminar/Dialect/QSRIR/IR/QSRIROps.h"
#include "laminar/Dialect/QSRIR/Transforms/Passes.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_STOREBEFORELOAD
#include "laminar/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {
class StoreBeforeLoadPass : public impl::StoreBeforeLoadBase<StoreBeforeLoadPass> {
public:
  void runOnOperation() override {}
};
} // namespace

std::unique_ptr<Pass> createStoreBeforeLoad() { return std::make_unique<StoreBeforeLoadPass>(); }

} // namespace qsrir
} // namespace mlir
