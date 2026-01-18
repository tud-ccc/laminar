#include "Dialect/lf/Transforms/Passes.h"
#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFOps.h"

#include "mlir/Pass/Pass.h"
#include "llvm/Support/raw_ostream.h"

namespace mlir {
namespace lf {

#define GEN_PASS_DEF_DUMPREACTORSPASS
#include "Dialect/lf/Transforms/Passes.h.inc"

//===----------------------------------------------------------------------===//
// DumpReactorsPass
//===----------------------------------------------------------------------===//

namespace {

class DumpReactorsPass 
    : public impl::DumpReactorsPassBase<DumpReactorsPass> {
public:
    void runOnOperation() override {
        auto moduleOp = getOperation();
        
        llvm::outs() << "=== LF Reactor Dump ===\n\n";
        
        //Traverse all ReactorOp
        moduleOp->walk([](ReactorOp reactor) {
            llvm::outs() << "Reactor: @" << reactor.getSymName() << "\n";
            
            // Traverse reactor internal operations
            for (auto &op : reactor.getBody().front()) {
                if (auto input = dyn_cast<InputOp>(&op)) {
                    llvm::outs() << "  Input:  @" << input.getSymName() 
                                 << " : " << input.getType() << "\n";
                }
                else if (auto output = dyn_cast<OutputOp>(&op)) {
                    llvm::outs() << "  Output: @" << output.getSymName() 
                                 << " : " << output.getType() << "\n";
                }
                else if (auto state = dyn_cast<StateOp>(&op)) {
                    llvm::outs() << "  State:  @" << state.getSymName() 
                                 << " : " << state.getType();
                    if (auto init = state.getInit()) {
                        llvm::outs() << " = " << init;
                    }
                    llvm::outs() << "\n";
                }
                else if (auto timer = dyn_cast<TimerOp>(&op)) {
                    llvm::outs() << "  Timer:  @" << timer.getSymName();
                    if (auto offset = timer.getOffset()) {
                        llvm::outs() << " offset=" << offset;
                    }
                    if (auto period = timer.getPeriod()) {
                        llvm::outs() << " period=" << period;
                    }
                    llvm::outs() << "\n";
                }
                else if (auto instance = dyn_cast<InstanceOp>(&op)) {
                    llvm::outs() << "  Instance: @" << instance.getSymName() 
                                 << " of @" << instance.getReactorType() << "\n";
                }
                else if (auto reaction = dyn_cast<ReactionOp>(&op)) {
                    llvm::outs() << "  Reaction: triggers=" << reaction.getTriggers();
                    if (auto effects = reaction.getEffects()) {
                        llvm::outs() << " effects=" << effects;
                    }
                    llvm::outs() << "\n";
                }
                else if (auto connection = dyn_cast<ConnectionOp>(&op)) {
                    llvm::outs() << "  Connection: " << connection.getSource() 
                                 << " -> " << connection.getDestination() << "\n";
                }
            }
            
            llvm::outs() << "\n";
        });
        
        llvm::outs() << "=== End of Dump ===\n";
    }
};

} // namespace

//===----------------------------------------------------------------------===//
// Pass Registration
//===----------------------------------------------------------------------===//

std::unique_ptr<Pass> createDumpReactorsPass() {
    return std::make_unique<DumpReactorsPass>();
}

} // namespace lf
} // namespace mlir