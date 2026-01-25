#include "Dialect/lf/Transforms/Passes.h"
#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFOps.h"

#include "mlir/Pass/Pass.h"
#include "llvm/Support/Debug.h"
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
      llvm::outs() << "Reactor: @" << reactor.getSymName() << "\n";

      // Traverse reactor internal operations
      for (auto &op : reactor.getBody().front()) {

        if (auto input = dyn_cast<InputOp>(&op)) {
          llvm::outs() << "  Input:      @" << input.getSymName() << " : "
                       << input.getType() << "\n";
        } else if (auto output = dyn_cast<OutputOp>(&op)) {
          llvm::outs() << "  Output:     @" << output.getSymName() << " : "
                       << output.getType() << "\n";
        } else if (auto state = dyn_cast<StateOp>(&op)) {
          llvm::outs() << "  State:      @" << state.getSymName() << " : "
                       << state.getType();
          if (auto init = state.getInit()) {
            llvm::outs() << " = " << init;
          }
          llvm::outs() << "\n";
        } else if (auto timer = dyn_cast<TimerOp>(&op)) {
          llvm::outs() << "  Timer:      @" << timer.getSymName();
          if (auto offset = timer.getOffset()) {
            llvm::outs() << " offset=" << offset;
          }
          if (auto period = timer.getPeriod()) {
            llvm::outs() << " period=" << period;
          }
          llvm::outs() << "\n";
        } else if (auto instance = dyn_cast<InstanceOp>(&op)) {
          llvm::outs() << "  Instance:   @" << instance.getSymName() << " of @"
                       << instance.getReactorType() << "\n";
        } else if (auto reaction = dyn_cast<ReactionOp>(&op)) {
          llvm::outs() << "  Reaction:   triggers=" << reaction.getTriggers();
          if (auto effects = reaction.getEffects()) {
            llvm::outs() << " effects=" << effects;
          }
          llvm::outs() << "\n";

          // print reaction body
          if (!reaction.getBody().empty()) {
            for (auto &bodyOp : reaction.getBody().front()) {
              if (auto get = dyn_cast<GetOp>(&bodyOp)) {
                llvm::outs() << "    - get @" << get.getPort() << " : "
                             << get.getResult().getType() << "\n";
              } else if (auto set = dyn_cast<SetOp>(&bodyOp)) {
                llvm::outs() << "    - set @" << set.getPort() << " : "
                             << set.getValue().getType() << "\n";
              } else if (auto schedule = dyn_cast<ScheduleOp>(&bodyOp)) {
                llvm::outs() << "    - schedule @" << schedule.getAction();
                if (auto delay = schedule.getDelay()) {
                  llvm::outs() << " delay=" << delay;
                }
                llvm::outs() << "\n";
              } else if (auto getTime = dyn_cast<GetTimeOp>(&bodyOp)) {
                llvm::outs()
                    << "    - get_time " << getTime.getTimeKind() << "\n";
              } else if (isa<ReturnOp>(&bodyOp)) {
                llvm::outs() << "    - return\n";
              } else if (auto print = dyn_cast<PrintOp>(&bodyOp)) {
                llvm::outs() << "    - print";
                if (auto fmt = print.getFormat()) {
                  llvm::outs() << " \"" << fmt.value() << "\"";
                }
                llvm::outs()
                    << " (" << print.getValues().size() << " values)\n";
              } else if (auto assert_ = dyn_cast<AssertOp>(&bodyOp)) {
                llvm::outs() << "    - assert";
                if (auto msg = assert_.getMessage()) {
                  llvm::outs() << " \"" << msg.value() << "\"";
                }
                llvm::outs() << "\n";
              } else if (auto log = dyn_cast<LogOp>(&bodyOp)) {
                llvm::outs() << "    - log [" << log.getLevel() << "] \""
                             << log.getMessage() << "\"\n";
              } else if (auto present = dyn_cast<PresentOp>(&bodyOp)) {
                llvm::outs() << "    - present @" << present.getPort() << "\n";
              } else if (auto cast = dyn_cast<CastOp>(&bodyOp)) {
                llvm::outs() << "    - cast " << cast.getInput().getType()
                             << " to " << cast.getResult().getType() << "\n";
              } else if (isa<RequestStopOp>(&bodyOp)) {
                llvm::outs() << "    - request_stop\n";
              } else if (auto tag = dyn_cast<TagOp>(&bodyOp)) {
                llvm::outs() << "    - tag -> (time: i64, microstep: i32)\n";
              } else if (isa<ElapsedLogicalOp>(&bodyOp)) {
                llvm::outs() << "    - elapsed_logical -> i64\n";
              } else if (isa<ElapsedPhysicalOp>(&bodyOp)) {
                llvm::outs() << "    - elapsed_physical -> i64\n";
              }
            }
          }
        } else if (auto connection = dyn_cast<ConnectionOp>(&op)) {
          llvm::outs() << "  Connection: " << connection.getSource() << " -> "
                       << connection.getDestination() << "\n";
        } else if (auto action = dyn_cast<ActionOp>(&op)) {
          llvm::outs() << "  Action:     @" << action.getSymName()
                       << " {kind=" << action.getKind();
          if (auto type = action.getType()) {
            llvm::outs() << ", type=" << type;
          }
          if (auto minDelay = action.getMinDelay()) {
            llvm::outs() << ", min_delay=" << minDelay;
          }
          llvm::outs() << "}\n";
        } else if (auto startup = dyn_cast<StartupOp>(&op)) {
          llvm::outs() << "  Startup:    @" << startup.getSymName() << "\n";
        } else if (auto shutdown = dyn_cast<ShutdownOp>(&op)) {
          llvm::outs() << "  Shutdown:   @" << shutdown.getSymName() << "\n";
        } else if (auto param = dyn_cast<ParameterOp>(&op)) {
          llvm::outs() << "  Parameter:  @" << param.getSymName() << " : "
                       << param.getType();
          if (auto defaultVal = param.getDefaultValue()) {
            llvm::outs() << " = " << defaultVal;
          }
          llvm::outs() << "\n";
        } else if (auto delay = dyn_cast<DelayOp>(&op)) {
          llvm::outs() << "  Delay:      " << delay.getSource() << " -> "
                       << delay.getDestination()
                       << " after=" << delay.getAfter() << "\n";
        }
      }

      llvm::outs() << "\n";
    });
    LLVM_DEBUG(llvm::dbgs() << "=== DumpReactorsPass finished ===\n");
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