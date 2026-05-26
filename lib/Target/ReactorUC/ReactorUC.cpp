/// Implements reactor-uc C code generation from rflow IR.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)
#include "rflow-mlir/Target/ReactorUC/ReactorUC.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"
#include "rflow-code-gen/elements/federate_instance.hpp"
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
    if (type.isIndex())     return "size_t";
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
    llvm::SmallVector<ReactionOp>  reactions;
    llvm::SmallVector<StateOp>     states;
    llvm::SmallVector<ActionOp>    actions;
    llvm::SmallVector<TimerOp>     timers;
    llvm::SmallVector<ParameterOp> parameters;
    bool hasStartup = false;
    for (auto &op : reactor.getBody().front()) {
        if (auto r = dyn_cast<ReactionOp>(&op))       reactions.push_back(r);
        else if (auto s = dyn_cast<StateOp>(&op))     states.push_back(s);
        else if (auto a = dyn_cast<ActionOp>(&op))    actions.push_back(a);
        else if (auto t = dyn_cast<TimerOp>(&op))     timers.push_back(t);
        else if (auto p = dyn_cast<ParameterOp>(&op)) parameters.push_back(p);
        else if (isa<StartupOp>(&op))                 hasStartup = true;
    }
    // Count triggers per reaction (operands that are timer/action/trigger)
    os << "// Reaction structs\n";
    for (unsigned i = 0; i < reactions.size(); ++i) {
        os << "LF_DEFINE_REACTION_STRUCT(" << name << ", reaction" << i
           << ", " << analysis::countSources(reactions[i]) << ");\n";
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
            unsigned effects = analysis::countActionEffects(
                actions[i].getResult(), reactor);
            os << "LF_DEFINE_ACTION_STRUCT_VOID(" << name << ", "
               << actions[i].getSymName()
               << ", LogicalAction, " << effects << ", "
               << analysis::countActionSources(actions[i].getResult(), reactor)
               << ", 0, "
               << actions[i].getMaxPendingEvents().value_or(1) << ");\n";
        }
        os << "\n";
    }

    // Startup struct
    if (hasStartup) {
        os << "// Startup struct\n";
        // Count reactions triggered by startup
        unsigned startupEffects = 0;
        for (auto &op : reactor.getBody().front()) {
            auto reaction = dyn_cast<ReactionOp>(&op);
            if (!reaction) continue;
            for (auto operand : reaction.getOperands())
                if (isa<TriggerType>(operand.getType())) { startupEffects++; break; }
        }
        os << "LF_DEFINE_STARTUP_STRUCT(" << name << ", " << startupEffects << ", 0);\n\n";
    }

    // Input port structs
    os << "// Port structs\n";
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
        auto elemType = toCType(inputTypes[i]);
        auto inputVal = reactor.getBody().getArgument(i);
        unsigned effects = analysis::countInputEffects(inputVal, reactor);
        os << "LF_DEFINE_INPUT_STRUCT(" << name << ", " << portName
           << ", " << effects << ", 0, " << elemType << ", 0);\n";
    }
    // Output port structs
    for (unsigned i = 0; i < outputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
        auto elemType = toCType(outputTypes[i]);
        auto outputVal = reactor.getBody().getArgument(inputTypes.size() + i);
        unsigned sources = analysis::countOutputSources(outputVal, reactor);
        os << "LF_DEFINE_OUTPUT_STRUCT(" << name << ", " << portName
           << ", " << sources << ", " << elemType << ");\n";
    }
    os << "\n";

    // Self struct
    int numTriggers = (int)timers.size() + (int)actions.size()
                    + (int)inputTypes.size() + (int)outputTypes.size()+ (hasStartup ? 1 : 0);
    os << "typedef struct {\n";
    os << "  Reactor super;\n";
    for (unsigned i = 0; i < reactions.size(); ++i)
        os << "  LF_REACTION_INSTANCE(" << name << ", reaction" << i << ");\n";
    for (unsigned i = 0; i < timers.size(); ++i)
        os << "  LF_TIMER_INSTANCE(" << name << ", timer" << i << ");\n";
    for (auto action : actions)
        os << "  LF_ACTION_INSTANCE(" << name << ", " << action.getSymName() << ");\n";
    if (hasStartup)
        os << "  LF_STARTUP_INSTANCE(" << name << ");\n";
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
        os << "  LF_PORT_INSTANCE(" << name << ", " << portName << ", 1);\n";
    }
    for (unsigned i = 0; i < outputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
        os << "  LF_PORT_INSTANCE(" << name << ", " << portName << ", 1);\n";
    }
    // Parameter fields
    for (auto param : parameters)
        os << "  " << toCType(param.getResult().getType())
           << " " << param.getSymName() << ";\n";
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
        for (auto param : parameters)
            os << ", " << toCType(param.getResult().getType())
               << " " << param.getSymName();
        os << ");\n";
    }

    os << "\n#endif\n";
}

//===----------------------------------------------------------------------===//
// Emit Ping.c / Pong.c style source for each ReactorOp
//===----------------------------------------------------------------------===//

static void emitReactorSource(ReactorOp reactor, llvm::raw_ostream &os)
{
    std::string name = "Reactor_" + reactor.getSymName().str();
    auto funcType = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
    auto inputTypes  = funcType.getInputs();
    auto outputTypes = funcType.getResults();
    auto inputNames  = reactor.getInputNames();
    auto outputNames = reactor.getOutputNames();

    os << "#include \"" << reactor.getSymName() << ".h\"\n\n";

    // Collect components
    llvm::SmallVector<ReactionOp>  reactions;
    llvm::SmallVector<StateOp>     states;
    llvm::SmallVector<ActionOp>    actions;
    llvm::SmallVector<ParameterOp> parameters;
    bool hasStartup = false;
    for (auto &op : reactor.getBody().front()) {
        if (auto r = dyn_cast<ReactionOp>(&op))       reactions.push_back(r);
        else if (auto s = dyn_cast<StateOp>(&op))     states.push_back(s);
        else if (auto a = dyn_cast<ActionOp>(&op))    actions.push_back(a);
        else if (auto p = dyn_cast<ParameterOp>(&op)) parameters.push_back(p);
        else if (isa<StartupOp>(&op))                 hasStartup = true;
    }

    // 1. Reaction bodies
    os << "// Reaction bodies\n";
    for (unsigned i = 0; i < reactions.size(); ++i) {
        auto reaction = reactions[i];
        os << "LF_DEFINE_REACTION_BODY(" << name << ", reaction" << i << ") {\n";
        os << "  LF_SCOPE_SELF(" << name << ");\n";
        os << "  LF_SCOPE_ENV();\n";
        // Scope each operand
        for (auto operand : reaction.getOperands()) {
            auto type = operand.getType();
            if (isa<InputType>(type) || isa<OutputType>(type)) {
                // find port name from reactor inputs/outputs
                for (unsigned j = 0; j < inputTypes.size(); ++j) {
                    if (operand == reactor.getBody().getArgument(j)) {
                        auto portName = mlir::cast<StringAttr>(inputNames[j]).getValue();
                        os << "  LF_SCOPE_PORT(" << name << ", " << portName << ");\n";
                    }
                }
                for (unsigned j = 0; j < outputTypes.size(); ++j) {
                    if (operand == reactor.getBody().getArgument(inputTypes.size() + j)) {
                        auto portName = mlir::cast<StringAttr>(outputNames[j]).getValue();
                        os << "  LF_SCOPE_PORT(" << name << ", " << portName << ");\n";
                    }
                }
            } else if (isa<ActionType>(type)) {
                // find action name
                for (auto action : actions) {
                    if (operand == action.getResult())
                        os << "  LF_SCOPE_ACTION(" << name << ", "
                           << action.getSymName() << ");\n";
                }
            }
        }
        os << "  // TODO: reaction body\n";
        os << "}\n\n";
    }

    // 2. CTORs
    os << "// Reaction CTORs\n";
    for (unsigned i = 0; i < reactions.size(); ++i)
        os << "LF_DEFINE_REACTION_CTOR(" << name << ", reaction" << i
           << ", " << i << ", NULL, NULL);\n";
    os << "\n";

    if (!actions.empty()) {
        os << "// Action CTORs\n";
        for (auto action : actions) {
            unsigned effects = analysis::countActionEffects(
                action.getResult(), reactor);
            os << "LF_DEFINE_ACTION_CTOR_VOID(" << name << ", "
               << action.getSymName()
               << ", LogicalAction, " << effects << ", "
               << analysis::countActionSources(action.getResult(), reactor)
               << ", 0, "
               << action.getMaxPendingEvents().value_or(1) << ");\n";
        }
        os << "\n";
    }

    if (hasStartup)
        os << "LF_DEFINE_STARTUP_CTOR(" << name << ");\n\n";

    os << "// Port CTORs\n";
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
        auto inputVal = reactor.getBody().getArgument(i);
        unsigned effects = analysis::countInputEffects(inputVal, reactor);
        os << "LF_DEFINE_INPUT_CTOR(" << name << ", " << portName
           << ", " << effects << ", 0, " << toCType(inputTypes[i]) << ", 0);\n";
    }
    for (unsigned i = 0; i < outputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
        auto outputVal = reactor.getBody().getArgument(inputTypes.size() + i);
        unsigned sources = analysis::countOutputSources(outputVal, reactor);
        os << "LF_DEFINE_OUTPUT_CTOR(" << name << ", " << portName
           << ", " << sources << ");\n";
    }
    os << "\n";

    // 3. Reactor constructor
    if (inputTypes.empty() && outputTypes.empty()) {
        os << "LF_REACTOR_CTOR_SIGNATURE(" << name << ") {\n";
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
        // parameters
        for (auto param : parameters)
            os << ", " << toCType(param.getResult().getType())
               << " " << param.getSymName();
        os << ") {\n";
    }
    os << "  LF_REACTOR_CTOR_PREAMBLE();\n";
    os << "  LF_REACTOR_CTOR(" << name << ");\n";

    // Initialize parameters and state
    for (auto param : parameters)
        os << "  self->" << param.getSymName() << " = " << param.getSymName() << ";\n";
    for (auto state : states) {
        if (!state.getInitValue().empty())
            os << "  self->" << state.getSymName() << " = self->"
               << /* find param name */ "count" << ";\n";
        else if (auto init = state.getInit()) {
            os << "  self->" << state.getSymName() << " = ";
            if (auto intAttr = mlir::dyn_cast<mlir::IntegerAttr>(*init))
                os << intAttr.getValue();
            else
                os << *init;
            os << ";\n";
        }
    }

    // Initialize actions
    for (auto action : actions) {
        int64_t minDelay   = action.getMinDelay().value_or(0);
        int64_t minSpacing = action.getMinSpacing().value_or(0);
        os << "  LF_INITIALIZE_ACTION(" << name << ", "
           << action.getSymName() << ", " << minDelay << ", " << minSpacing << ");\n";
    }

    // Initialize startup
    if (hasStartup)
        os << "  LF_INITIALIZE_STARTUP(" << name << ");\n";

    // Initialize ports
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
        os << "  LF_INITIALIZE_INPUT(" << name << ", " << portName
           << ", 1, _" << portName << "_external);\n";
    }
    for (unsigned i = 0; i < outputTypes.size(); ++i) {
        auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
        os << "  LF_INITIALIZE_OUTPUT(" << name << ", " << portName
           << ", 1, _" << portName << "_external);\n";
    }

    // Initialize reactions and register effects
    for (unsigned i = 0; i < reactions.size(); ++i) {
        os << "  LF_INITIALIZE_REACTION(" << name << ", reaction" << i << ", NEVER);\n";
        for (auto operand : reactions[i].getOperands()) {
            auto type = operand.getType();
            if (isa<InputType>(type)) {
                for (unsigned j = 0; j < inputTypes.size(); ++j) {
                    if (operand == reactor.getBody().getArgument(j)) {
                        auto portName = mlir::cast<StringAttr>(inputNames[j]).getValue();
                        os << "  LF_PORT_REGISTER_EFFECT(self->" << portName
                           << ", self->reaction" << i << ", 1);\n";
                    }
                }
            } else if (isa<ActionType>(type)) {
                for (auto action : actions) {
                    if (operand == action.getResult()) {
                        // Check if this action is scheduled inside the reaction body
                        bool isScheduled = false;
                        reactions[i].getBody().walk([&](ScheduleOp schedule) {
                            if (schedule.getAction() == action.getResult())
                                isScheduled = true;
                        });
                        if (isScheduled)
                            os << "  LF_ACTION_REGISTER_SOURCE(self->"
                               << action.getSymName()
                               << ", self->reaction" << i << ");\n";
                        else
                            os << "  LF_ACTION_REGISTER_EFFECT(self->"
                               << action.getSymName()
                               << ", self->reaction" << i << ");\n";
                    }
                }
            } else if (isa<TriggerType>(type)) {
                // startup trigger
                os << "  LF_STARTUP_REGISTER_EFFECT(self->reaction" << i << ");\n";
            } else if (isa<OutputType>(type)) {
                for (unsigned j = 0; j < outputTypes.size(); ++j) {
                    if (operand == reactor.getBody().getArgument(inputTypes.size() + j)) {
                        auto portName = mlir::cast<StringAttr>(outputNames[j]).getValue();
                        os << "  LF_PORT_REGISTER_SOURCE(self->" << portName
                           << ", self->reaction" << i << ", 1);\n";
                    }
                }
            }
        }
        // Register output port sources from rflow.output ops
        for (auto &bodyOp : reactor.getBody().front()) {
            auto outputOp = dyn_cast<OutputOp>(&bodyOp);
            if (!outputOp) continue;
            if (outputOp.getValue().getDefiningOp() != reactions[i].getOperation())
                continue;
            for (unsigned j = 0; j < outputTypes.size(); ++j) {
                if (outputOp.getPort() == reactor.getBody().getArgument(
                        inputTypes.size() + j)) {
                    auto portName = mlir::cast<StringAttr>(outputNames[j]).getValue();
                    os << "  LF_PORT_REGISTER_SOURCE(self->" << portName
                       << ", self->reaction" << i << ", 1);\n";
                }
            }
        }
    }
    os << "}\n";
}
   

//===----------------------------------------------------------------------===//
// Emit DeploymentOp header 
//===----------------------------------------------------------------------===//

static void emitDeploymentHeader(DeploymentOp deployment,
                                 mlir::ModuleOp moduleOp,
                                 llvm::raw_ostream &os)
{
    std::string name = "Reactor_" + deployment.getSymName().str();

    os << "#ifndef LFC_GEN_" << deployment.getSymName().upper() << "_H\n";
    os << "#define LFC_GEN_" << deployment.getSymName().upper() << "_H\n\n";
    os << "#include \"reactor-uc/reactor-uc.h\"\n\n";

    // Collect instances and connections
    llvm::SmallVector<InstanceOp> instances;
    llvm::SmallVector<ConnectOp>  connections;
    for (auto &op : deployment.getBody().front()) {
        if (auto inst = dyn_cast<InstanceOp>(&op))   instances.push_back(inst);
        if (auto conn = dyn_cast<ConnectOp>(&op))    connections.push_back(conn);
    }

    // Include instantiated reactor headers
    os << "// Include instantiated reactors\n";
    for (auto inst : instances)
        os << "#include \"" << inst.getReactorType() << ".h\"\n";
    os << "\n";

    // Connection structs
    os << "// Connection structs\n";
    for (unsigned i = 0; i < connections.size(); ++i) {
        auto conn = connections[i];
        os << "LF_DEFINE_LOGICAL_CONNECTION_STRUCT(" << name
           << ", conn_" << conn.getSourceInstance()
           << "_" << conn.getSourcePort() << "_" << i << ", 1);\n";
    }
    os << "\n";

    // Self struct
    os << "typedef struct {\n";
    os << "  Reactor super;\n";

    for (auto inst : instances) {
        std::string instName = inst.getSymName().str();
        std::string reactorType = "Reactor_" + inst.getReactorType().str();

        // Find the reactor type
        auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(
            moduleOp, inst.getReactorTypeAttr());
        if (!reactorOp) continue;
        auto reactor = dyn_cast<ReactorOp>(reactorOp);
        if (!reactor) continue;

        auto funcType = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
        auto inputTypes  = funcType.getInputs();
        auto outputTypes = funcType.getResults();
        auto inputNames  = reactor.getInputNames();
        auto outputNames = reactor.getOutputNames();

        os << "\n  LF_CHILD_REACTOR_INSTANCE(" << reactorType
           << ", " << instName << ", 1);\n";

        // Output connections
        for (unsigned i = 0; i < outputTypes.size(); ++i) {
            auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
            unsigned numConns = analysis::countInstanceOutputConnections(
                instName, i, deployment);
            os << "  LF_CHILD_OUTPUT_CONNECTIONS("
               << instName << ", " << portName << ", 1, 1, " << numConns << ");\n";
            os << "  LF_CHILD_OUTPUT_EFFECTS("
               << instName << ", " << portName << ", 1, 1, 0);\n";
            os << "  LF_CHILD_OUTPUT_OBSERVERS("
               << instName << ", " << portName << ", 1, 1, 0);\n";
        }

        // Input sources
        for (unsigned i = 0; i < inputTypes.size(); ++i) {
            auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
            unsigned numSrcs = analysis::countInstanceInputSources(
                instName, i, deployment);
            os << "  LF_CHILD_INPUT_SOURCES("
               << instName << ", " << portName << ", 1, 1, 0);\n";
        }
    }

    // Connection instances
    os << "\n  // Connections\n";
    for (unsigned i = 0; i < connections.size(); ++i) {
        auto conn = connections[i];
        os << "  LF_LOGICAL_CONNECTION_INSTANCE(" << name
           << ", conn_" << conn.getSourceInstance()
           << "_" << conn.getSourcePort() << "_" << i << ", 1, 1);\n";
    }

    os << "\n  LF_REACTOR_BOOKKEEPING_INSTANCES(0, 0, "
       << instances.size() << ");\n";
    os << "} " << name << ";\n\n";
    os << "LF_REACTOR_CTOR_SIGNATURE(" << name << ");\n";
    os << "\n#endif\n";
}

//===----------------------------------------------------------------------===//
// Emit DeploymentOp source 
//===----------------------------------------------------------------------===//

static void emitDeploymentSource(DeploymentOp deployment,
                                 mlir::ModuleOp moduleOp,
                                 llvm::raw_ostream &os)
{
    std::string name = "Reactor_" + deployment.getSymName().str();

    os << "#include \"" << deployment.getSymName() << ".h\"\n\n";

    // Collect instances and connections
    llvm::SmallVector<InstanceOp> instances;
    llvm::SmallVector<ConnectOp>  connections;
    for (auto &op : deployment.getBody().front()) {
        if (auto inst = dyn_cast<InstanceOp>(&op))  instances.push_back(inst);
        if (auto conn = dyn_cast<ConnectOp>(&op))   connections.push_back(conn);
    }

    // Connection CTORs
    os << "// Connection CTORs\n";
    for (unsigned i = 0; i < connections.size(); ++i) {
        auto conn = connections[i];
        os << "LF_DEFINE_LOGICAL_CONNECTION_CTOR(" << name
           << ", conn_" << conn.getSourceInstance()
           << "_" << conn.getSourcePort() << "_" << i << ", 1);\n";
    }
    os << "\n";

    // Reactor constructor
    os << "LF_REACTOR_CTOR_SIGNATURE(" << name << ") {\n";
    os << "  LF_REACTOR_CTOR_PREAMBLE();\n";
    os << "  LF_REACTOR_CTOR(" << name << ");\n\n";

    // Initialize child reactors
    for (auto inst : instances) {
        std::string instName = inst.getSymName().str();
        std::string reactorType = "Reactor_" + inst.getReactorType().str();

        auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(
            moduleOp, inst.getReactorTypeAttr());
        if (!reactorOp) continue;
        auto reactor = dyn_cast<ReactorOp>(reactorOp);
        if (!reactor) continue;

        auto funcType = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
        auto inputTypes  = funcType.getInputs();
        auto outputTypes = funcType.getResults();
        auto inputNames  = reactor.getInputNames();
        auto outputNames = reactor.getOutputNames();

        // Output args
        for (unsigned i = 0; i < outputTypes.size(); ++i) {
            auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
            os << "  LF_DEFINE_CHILD_OUTPUT_ARGS("
               << instName << ", " << portName << ", 1, 1);\n";
        }
        // Input args
        for (unsigned i = 0; i < inputTypes.size(); ++i) {
            auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
            os << "  LF_DEFINE_CHILD_INPUT_ARGS("
               << instName << ", " << portName << ", 1, 1);\n";
        }

        // Initialize child reactor
        // Collect parameters
        llvm::SmallVector<ParameterOp> params;
        for (auto &op : reactor.getBody().front())
            if (auto p = dyn_cast<ParameterOp>(&op)) params.push_back(p);

        if (params.empty()) {
            os << "  LF_INITIALIZE_CHILD_REACTOR(" << reactorType
               << ", " << instName << ", 1";
        } else {
            os << "  LF_INITIALIZE_CHILD_REACTOR_WITH_PARAMETERS("
               << reactorType << ", " << instName << ", 1";
            // Output args
            for (unsigned i = 0; i < outputTypes.size(); ++i) {
                auto portName = mlir::cast<StringAttr>(outputNames[i]).getValue();
                os << ", _" << instName << "_" << portName << "_args[i]";
            }
            // Input args
            for (unsigned i = 0; i < inputTypes.size(); ++i) {
                auto portName = mlir::cast<StringAttr>(inputNames[i]).getValue();
                os << ", _" << instName << "_" << portName << "_args[i]";
            }
            // Parameter values
            for (auto param : params) {
                if (auto defVal = param.getDefaultValue()) {
                    if (auto intAttr = mlir::dyn_cast<mlir::IntegerAttr>(*defVal))
                        os << ", " << intAttr.getValue();
                }
            }
        }
        os << ");\n\n";
    }

    // Initialize connections
    os << "  // Initialize connections\n";
    for (unsigned i = 0; i < connections.size(); ++i) {
        auto conn = connections[i];
        os << "  LF_INITIALIZE_LOGICAL_CONNECTION(" << name
           << ", conn_" << conn.getSourceInstance()
           << "_" << conn.getSourcePort() << "_" << i << ", 1, 1);\n";
    }

    // lf_connect calls
    os << "\n  // Do connections\n";
    for (unsigned i = 0; i < connections.size(); ++i) {
        auto conn = connections[i];
        
        // Get source port name
        auto* srcInstOp = mlir::SymbolTable::lookupSymbolIn(
            deployment, conn.getSourceInstanceAttr());
        std::string srcPortName = "unknown";
        if (auto srcInst = dyn_cast_or_null<InstanceOp>(srcInstOp)) {
            auto* srcReactorOp = mlir::SymbolTable::lookupSymbolIn(
                moduleOp, srcInst.getReactorTypeAttr());
            if (auto srcReactor = dyn_cast_or_null<ReactorOp>(srcReactorOp)) {
                auto outputNames = srcReactor.getOutputNames();
                unsigned idx = static_cast<unsigned>(conn.getSourcePort());
                if (idx < outputNames.size())
                    srcPortName = mlir::cast<StringAttr>(outputNames[idx]).getValue().str();
            }
        }

        // Get dest port name
        auto* dstInstOp = mlir::SymbolTable::lookupSymbolIn(
            deployment, conn.getDestInstanceAttr());
        std::string dstPortName = "unknown";
        if (auto dstInst = dyn_cast_or_null<InstanceOp>(dstInstOp)) {
            auto* dstReactorOp = mlir::SymbolTable::lookupSymbolIn(
                moduleOp, dstInst.getReactorTypeAttr());
            if (auto dstReactor = dyn_cast_or_null<ReactorOp>(dstReactorOp)) {
                auto inputNames = dstReactor.getInputNames();
                unsigned idx = static_cast<unsigned>(conn.getDestPort());
                if (idx < inputNames.size())
                    dstPortName = mlir::cast<StringAttr>(inputNames[idx]).getValue().str();
            }
        }

        os << "  lf_connect("
           << "(Connection *) &self->conn_" << conn.getSourceInstance()
           << "_" << conn.getSourcePort() << "_" << i << "[0][0], "
           << "(Port *) &self->" << conn.getSourceInstance()
           << "[0]." << srcPortName << "[0], "
           << "(Port *) &self->" << conn.getDestInstance()
           << "[0]." << dstPortName << "[0]);\n";
    }

    os << "}\n";
}

//===----------------------------------------------------------------------===//
// Emit lf_start.c
//===----------------------------------------------------------------------===//

static void emitLFStart(DeploymentOp deployment,
                        mlir::ModuleOp moduleOp,
                        llvm::raw_ostream &os)
{
    std::string name = "Reactor_" + deployment.getSymName().str();

    // Count total reactions and max pending events across all instances
    unsigned totalReactions = 0;
    unsigned totalEvents = 0;
    for (auto &op : deployment.getBody().front()) {
        auto inst = dyn_cast<InstanceOp>(&op);
        if (!inst) continue;
        auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(
            moduleOp, inst.getReactorTypeAttr());
        auto reactor = dyn_cast_or_null<ReactorOp>(reactorOp);
        if (!reactor) continue;
        for (auto &bodyOp : reactor.getBody().front()) {
            if (isa<ReactionOp>(&bodyOp)) totalReactions++;
            if (auto action = dyn_cast<ActionOp>(&bodyOp)) {
                if (auto mpe = action.getMaxPendingEvents())
                    totalEvents += static_cast<unsigned>(*mpe);
                else
                    totalEvents += 1;
            }
            if (isa<StartupOp>(&bodyOp)) totalEvents++;
        }
    }

    // Get deployment attributes
    bool fast      = deployment.getFast().value_or(false);
    bool keepalive = deployment.getKeepalive().value_or(false);
    std::string timeout = "FOREVER";
    if (auto t = deployment.getTimeout())
        timeout = std::to_string(*t);

    unsigned numEvents = totalEvents;
    unsigned numReactions = totalReactions;

    os << "#include \"reactor-uc/reactor-uc.h\"\n";
    os << "#include \"reactor-uc/schedulers/dynamic/scheduler.h\"\n";
    os << "#include \"" << deployment.getSymName() << ".h\"\n\n";

    os << "static " << name << " main_reactor;\n";
    os << "static Environment lf_environment;\n";
    os << "Environment *_lf_environment = &lf_environment;\n\n";

    os << "LF_DEFINE_EVENT_QUEUE(Main_EventQueue, " << numEvents << ")\n";
    os << "LF_DEFINE_EVENT_QUEUE(Main_SystemEventQueue, 0)\n";
    os << "LF_DEFINE_REACTION_QUEUE(Main_ReactionQueue, " << numReactions << ")\n";
    os << "static DynamicScheduler _scheduler;\n";
    os << "static Scheduler* scheduler = &_scheduler.super;\n\n";

    os << "void lf_exit(void) {\n";
    os << "  Environment_free(&lf_environment);\n";
    os << "}\n\n";

    os << "void lf_start(void) {\n";
    os << "  LF_INITIALIZE_EVENT_QUEUE(Main_EventQueue, " << numEvents << ")\n";
    os << "  LF_INITIALIZE_EVENT_QUEUE(Main_SystemEventQueue, 0)\n";
    os << "  LF_INITIALIZE_REACTION_QUEUE(Main_ReactionQueue, " << numReactions << ")\n";
    os << "  DynamicScheduler_ctor(&_scheduler, _lf_environment, "
       << "&Main_EventQueue.super, &Main_SystemEventQueue.super, "
       << "&Main_ReactionQueue.super, " << timeout << ", "
       << (keepalive ? "true" : "false") << ");\n";
    os << "  Environment_ctor(&lf_environment, (Reactor *)&main_reactor, "
       << "scheduler, " << (fast ? "true" : "false") << ");\n";
    os << "  " << name << "_ctor(&main_reactor, NULL, _lf_environment);\n";
    os << "  _lf_environment->assemble(_lf_environment);\n";
    os << "  _lf_environment->start(_lf_environment);\n";
    os << "  lf_exit();\n";
    os << "}\n";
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
        output << "//===--- " << reactor.getSymName() << ".c ---===//\n";
        emitReactorSource(reactor, output);
        output << "\n";
    });

    moduleOp->walk([&](DeploymentOp deployment) {
        output << "//===--- " << deployment.getSymName() << ".h ---===//\n";
        emitDeploymentHeader(deployment, moduleOp, output);
        output << "\n";
        output << "//===--- " << deployment.getSymName() << ".c ---===//\n";
        emitDeploymentSource(deployment, moduleOp, output);
        output << "\n";
        output << "//===--- lf_start.c ---===//\n";
        emitLFStart(deployment, moduleOp, output);
        output << "\n";
    });

    return mlir::success();
}

} // namespace rflow
} // namespace mlir