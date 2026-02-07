#include "Dialect/lf/Transforms/Passes.h"
#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFOps.h"

#include "mlir/Pass/Pass.h"
#include "llvm/Support/raw_ostream.h"

#define DEBUG_TYPE "lf-dump"

namespace mlir {
namespace lf {

#define GEN_PASS_DEF_DUMPREACTORSPASS
#include "Dialect/lf/Transforms/Passes.h.inc"

//===----------------------------------------------------------------------===//
// DumpReactorsPass
//===----------------------------------------------------------------------===//

namespace {

class DumpReactorsPass : public impl::DumpReactorsPassBase<DumpReactorsPass> {
public:
  void runOnOperation() override {
    auto moduleOp = getOperation();

    llvm::outs() << "=== LF Reactor Dump ===\n\n";

    // Traverse all ReactorOp
    moduleOp->walk([](ReactorOp reactor) {
      // Print reactor signature
      llvm::outs() << "Reactor: @" << reactor.getSymName();

      // Print function signature
      auto funcType = reactor.getFunctionType();
      llvm::outs() << "(";
      auto inputTypes = funcType.getInputs();
      for (unsigned i = 0; i < inputTypes.size(); ++i) {
        if (i > 0)
          llvm::outs() << ", ";
        llvm::outs() << inputTypes[i];
      }
      llvm::outs() << ") -> (";
      auto outputTypes = funcType.getResults();
      for (unsigned i = 0; i < outputTypes.size(); ++i) {
        if (i > 0)
          llvm::outs() << ", ";
        llvm::outs() << outputTypes[i];
      }
      llvm::outs() << ")\n";

      // Print block arguments
      auto args = reactor.getBody().getArguments();
      unsigned numInputs = reactor.getNumInputs();
      if (!args.empty()) {
        llvm::outs() << "  Block arguments:\n";
        for (unsigned i = 0; i < args.size(); ++i) {
          llvm::outs() << "    %" << i << ": " << args[i].getType();
          if (i < numInputs) {
            llvm::outs() << " (input)";
          } else {
            llvm::outs() << " (output)";
          }
          llvm::outs() << "\n";
        }
      }

      // Traverse reactor internal operations
      for (auto &op : reactor.getBody().front()) {
        if (auto input = dyn_cast<InputOp>(&op)) {
          llvm::outs() << "  Input:  @" << input.getSymName() << " : "
                       << input.getType() << "\n";
        } else if (auto output = dyn_cast<OutputOp>(&op)) {
          llvm::outs() << "  Output: @" << output.getSymName() << " : "
                       << output.getType() << "\n";
        } else if (auto state = dyn_cast<StateOp>(&op)) {
          llvm::outs() << "  State:  @" << state.getSymName() << " : "
                       << state.getType();
          if (auto init = state.getInit()) {
            llvm::outs() << " = " << init;
          }
          llvm::outs() << "\n";
        } else if (auto timer = dyn_cast<TimerOp>(&op)) {
          llvm::outs() << "  Timer: @" << timer.getSymName() << "(";
          llvm::outs() << timer.getOffset();
          if (timer.getOffsetUnit() != "nsec") {
            llvm::outs() << " " << timer.getOffsetUnit();
          }
          llvm::outs() << ", ";
          llvm::outs() << timer.getPeriod();
          if (timer.getPeriodUnit() != "nsec") {
            llvm::outs() << " " << timer.getPeriodUnit();
          }
          llvm::outs() << ")\n";
        } else if (auto action = dyn_cast<ActionOp>(&op)) {
          llvm::outs() << "  Action: @" << action.getSymName();
          llvm::outs() << " " << action.getKind();
          if (auto type = action.getType()) {
            llvm::outs() << " : " << *type;
          }
          llvm::outs() << "\n";
        } else if (auto instance = dyn_cast<InstanceOp>(&op)) {
          llvm::outs() << "  Instance: @" << instance.getSymName() << " of @"
                       << instance.getReactorType() << "\n";
        } else if (auto reactionOp = dyn_cast<ReactionOp>(op)) {
          llvm::outs() << "  Reaction:\n";
          llvm::outs() << "    triggers: [";
          auto triggers = reactionOp.getTriggers();
          for (unsigned i = 0; i < triggers.size(); ++i) {
            if (i > 0)
              llvm::outs() << ", ";
            llvm::outs() << triggers[i];
          }
          llvm::outs() << "]\n";

          if (auto sources = reactionOp.getSources()) {
            llvm::outs() << "    sources: [";
            for (unsigned i = 0; i < sources->size(); ++i) {
              if (i > 0)
                llvm::outs() << ", ";
              llvm::outs() << (*sources)[i];
            }
            llvm::outs() << "]\n";
          }

          if (auto effects = reactionOp.getEffects()) {
            llvm::outs() << "    effects: [";
            for (unsigned i = 0; i < effects->size(); ++i) {
              if (i > 0)
                llvm::outs() << ", ";
              llvm::outs() << (*effects)[i];
            }
            llvm::outs() << "]\n";
          }
        } else if (auto connection = dyn_cast<ConnectionOp>(&op)) {
          llvm::outs() << "  Connection: " << connection.getSource() << " -> "
                       << connection.getDestination() << "\n";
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