/// Implements reactor-uc C code generation from rflow IR.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)
#include "rflow-mlir/Target/ReactorUC/ReactorUC.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"
#include "mlir/IR/BuiltinOps.h"
#include "llvm/Support/raw_ostream.h"

namespace mlir {
namespace rflow {

//===----------------------------------------------------------------------===//
// Helper: map MLIR type to C type string
//===----------------------------------------------------------------------===//

static std::string toCType(mlir::Type type)
{
    if (type.isInteger(1))  return "bool";
    if (type.isInteger(8))  return "int8_t";
    if (type.isInteger(16)) return "int16_t";
    if (type.isInteger(32)) return "int32_t";
    if (type.isInteger(64)) return "int64_t";
    if (type.isF32())       return "float";
    if (type.isF64())       return "double";
    if (auto inp = dyn_cast<InputType>(type))
        return toCType(inp.getElementType());
    if (auto out = dyn_cast<OutputType>(type))
        return toCType(out.getElementType());
    return "void";
}

//===----------------------------------------------------------------------===//
// Emit Ping.h / Pong.h style header for each ReactorOp
//===----------------------------------------------------------------------===//

static void emitReactorHeader(ReactorOp reactor, llvm::raw_ostream &os)
{
    std::string name = "Reactor_" + reactor.getSymName().str();
    auto funcType = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
    auto inputTypes  = funcType.getInputs();
    auto outputTypes = funcType.getResults();
    auto inputNames  = reactor.getInputNames();
    auto outputNames = reactor.getOutputNames();

    os << "#ifndef LFC_GEN_" << reactor.getSymName().upper() << "_H\n";
    os << "#define LFC_GEN_" << reactor.getSymName().upper() << "_H\n\n";
    os << "#include \"reactor-uc/reactor-uc.h\"\n\n";

    // Collect components from reactor body
    llvm::SmallVector<ReactionOp> reactions;
    llvm::SmallVector<StateOp>    states;
    llvm::SmallVector<ActionOp>   actions;
    llvm::SmallVector<TimerOp>    timers;

    for (auto &op : reactor.getBody().front()) {
        if (auto r = dyn_cast<ReactionOp>(&op)) reactions.push_back(r);
        else if (auto s = dyn_cast<StateOp>(&op)) states.push_back(s);
        else if (auto a = dyn_cast<ActionOp>(&op)) actions.push_back(a);
        else if (auto t = dyn_cast<TimerOp>(&op)) timers.push_back(t);
    }

    // Count triggers per reaction (operands that are timer/action/trigger)
    os << "// Reaction structs\n";
    for (unsigned i = 0; i < reactions.size(); ++i) {
        int numTriggers = 0;
        for (auto operand : reactions[i].getOperands()) {
            auto t = operand.getType();
            if (isa<TimerType, TriggerType, ActionType>(t)) numTriggers++;
        }
        os << "LF_DEFINE_REACTION_STRUCT(" << name << ", reaction" << i
           << ", " << numTriggers << ");\n";
    }
    os << "\n";

    // Timer structs
    if (!timers.empty()) {
        os << "// Timer structs\n";
        for (unsigned i = 0; i < timers.size(); ++i) {
            os << "LF_DEFINE_TIMER_STRUCT(" << name << ", timer" << i
               << ", 1, 0);\n";
        }
        os << "\n";
    }

    // Action structs
    if (!actions.empty()) {
        os << "// Action structs\n";
        for (unsigned i = 0; i < actions.size(); ++i) {
            os << "LF_DEFINE_ACTION_STRUCT_VOID(" << name << ", "
               << actions[i].getSymName()
               << ", LogicalAction, 1, 1, 0, 1);\n";
        }
        os << "\n";
    }

    // Input port structs
    os << "// Port structs\n";
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
        auto elemType = toCType(inputTypes[i]);
        os << "LF_DEFINE_INPUT_STRUCT(" << name << ", " << portName
           << ", 1, 0, " << elemType << ", 0);\n";
    }
    // Output port structs
    for (unsigned i = 0; i < outputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
        auto elemType = toCType(outputTypes[i]);
        os << "LF_DEFINE_OUTPUT_STRUCT(" << name << ", " << portName
           << ", 1, " << elemType << ");\n";
    }
    os << "\n";

    // Self struct
    int numTriggers = (int)timers.size() + (int)actions.size()
                    + (int)inputTypes.size() + (int)outputTypes.size();
    os << "typedef struct {\n";
    os << "  Reactor super;\n";
    for (unsigned i = 0; i < reactions.size(); ++i)
        os << "  LF_REACTION_INSTANCE(" << name << ", reaction" << i << ");\n";
    for (unsigned i = 0; i < timers.size(); ++i)
        os << "  LF_TIMER_INSTANCE(" << name << ", timer" << i << ");\n";
    for (auto action : actions)
        os << "  LF_ACTION_INSTANCE(" << name << ", " << action.getSymName() << ");\n";
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
        os << "  LF_PORT_INSTANCE(" << name << ", " << portName << ", 1);\n";
    }
    for (unsigned i = 0; i < outputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
        os << "  LF_PORT_INSTANCE(" << name << ", " << portName << ", 1);\n";
    }
    // State variables
    for (auto state : states) {
        os << "  " << toCType(state.getStateType()) << " " << state.getSymName() << ";\n";
    }
    os << "  LF_REACTOR_BOOKKEEPING_INSTANCES("
       << reactions.size() << ", " << numTriggers << ", 0);\n";
    os << "} " << name << ";\n\n";

    // Constructor signature
    if (inputTypes.empty() && outputTypes.empty()) {
        os << "LF_REACTOR_CTOR_SIGNATURE(" << name << ");\n";
    } else {
        os << "LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(" << name;
        for (unsigned i = 0; i < outputTypes.size(); ++i) {
            auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
            os << ", OutputExternalCtorArgs *_" << portName << "_external";
        }
        for (unsigned i = 0; i < inputTypes.size(); ++i) {
            auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
            os << ", InputExternalCtorArgs *_" << portName << "_external";
        }
        os << ");\n";
    }

    os << "\n#endif\n";
}

//===----------------------------------------------------------------------===//
// Top-level entry point
//===----------------------------------------------------------------------===//

mlir::LogicalResult emitReactorUC(mlir::Operation* op, llvm::raw_ostream &output)
{
    auto moduleOp = dyn_cast<mlir::ModuleOp>(op);
    if (!moduleOp) return mlir::failure();

    output << "// Generated by rflow-mlir emit-reactor-uc\n";
    output << "// WARNING: Do not edit manually\n\n";

    moduleOp->walk([&](ReactorOp reactor) {
        output << "//===--- " << reactor.getSymName() << ".h ---===//\n";
        emitReactorHeader(reactor, output);
        output << "\n";
    });

    return mlir::success();
}

} // namespace rflow
} // namespace mlir