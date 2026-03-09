#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h"

#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "reactorflow-mlir/Dialect/rflow/Enums.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Ops.h"

#include "llvm/ADT/StringSet.h"
#include "llvm/Support/raw_ostream.h"

#define DEBUG_TYPE "rflow-dump"

namespace mlir {
namespace rflow {

#define GEN_PASS_DEF_RFLOWDUMPREACTORSPASS
#define GEN_PASS_DEF_RFLOWREACTORGRAPHPASS
#define GEN_PASS_DEF_RFLOWCONNECTIONTYPECHECKPASS
#define GEN_PASS_DEF_RFLOWCYCLICDEPENDENCYCHECKPASS
#define GEN_PASS_DEF_RFLOWDEADCODEELIMINATIONPASS
#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h.inc"

//===----------------------------------------------------------------------===//
// DumpReactorsPass
//===----------------------------------------------------------------------===//

namespace {

class DumpReactorsPass
        : public impl::RflowDumpReactorsPassBase<DumpReactorsPass> {
public:
    void runOnOperation() override
    {
        auto moduleOp = getOperation();

        llvm::outs() << "=== LF Reactor Dump ===\n\n";

        // Traverse all ReactorOp
        moduleOp->walk([](ReactorOp reactor) {
            // Print reactor signature
            llvm::outs() << "Reactor: @" << reactor.getSymName();

            // Print function signature
            llvm::outs() << "(";
            auto funcType =
                mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
            auto inputTypes = funcType.getInputs();
            auto outputTypes = funcType.getResults();
            for (unsigned i = 0; i < inputTypes.size(); ++i) {
                if (i > 0) llvm::outs() << ", ";
                llvm::outs() << inputTypes[i];
            }
            llvm::outs() << ") -> (";
            for (unsigned i = 0; i < outputTypes.size(); ++i) {
                if (i > 0) llvm::outs() << ", ";
                llvm::outs() << outputTypes[i];
            }
            llvm::outs() << ")\n";

            // Print block arguments
            auto args = reactor.getBody().getArguments();
            unsigned numInputs = funcType.getNumInputs();
            if (!args.empty()) {
                llvm::outs() << "  Block arguments:\n";
                for (unsigned i = 0; i < args.size(); ++i) {
                    llvm::outs() << "    %" << i << ": " << args[i].getType();
                    if (i < numInputs)
                        llvm::outs() << " (input)";
                    else
                        llvm::outs() << " (output)";
                    llvm::outs() << "\n";
                }
            }

            // Traverse reactor internal operations
            for (auto &op : reactor.getBody().front()) {
                if (auto input = dyn_cast<InputOp>(&op)) {
                    llvm::outs() << "  Input:  @" << input.getSymName() << " : "
                                 << input.getType() << "\n";
                } else if (auto output = dyn_cast<OutputOp>(&op)) {
                    llvm::outs() << "  Output: @" << output.getSymName()
                                 << " : " << output.getType() << "\n";
                } else if (auto state = dyn_cast<StateOp>(&op)) {
                    llvm::outs() << "  State:  @" << state.getSymName() << " : "
                                 << state.getType();
                    if (auto init = state.getInit())
                        llvm::outs() << " = " << init;
                    llvm::outs() << "\n";
                } else if (auto timer = dyn_cast<TimerOp>(&op)) {
                    llvm::outs() << "  Timer: @" << timer.getSymName() << "(";
                    llvm::outs() << timer.getOffset();
                    if (timer.getOffsetUnit() != TimeUnit::nsec)
                        llvm::outs() << " " << timer.getOffsetUnit();
                    llvm::outs() << ", ";
                    llvm::outs() << timer.getPeriod();
                    if (timer.getPeriodUnit() != TimeUnit::nsec)
                        llvm::outs() << " " << timer.getPeriodUnit();
                    llvm::outs() << ")\n";
                } else if (auto action = dyn_cast<ActionOp>(&op)) {
                    llvm::outs() << "  Action: @" << action.getSymName();
                    llvm::outs() << " " << action.getKind();
                    if (auto type = action.getType())
                        llvm::outs() << " : " << *type;
                    llvm::outs() << "\n";
                } else if (auto instance = dyn_cast<InstanceOp>(&op)) {
                    llvm::outs()
                        << "  Instance: @" << instance.getSymName() << " of @"
                        << instance.getReactorType() << "\n";
                } else if (auto reactionOp = dyn_cast<ReactionOp>(op)) {
                    llvm::outs() << "  Reaction:\n";
                    llvm::outs() << "    triggers: [";
                    auto triggers = reactionOp.getTriggers();
                    for (unsigned i = 0; i < triggers.size(); ++i) {
                        if (i > 0) llvm::outs() << ", ";
                        llvm::outs() << triggers[i];
                    }
                    llvm::outs() << "]\n";

                    if (auto sources = reactionOp.getSources()) {
                        llvm::outs() << "    sources: [";
                        for (unsigned i = 0; i < sources->size(); ++i) {
                            if (i > 0) llvm::outs() << ", ";
                            llvm::outs() << (*sources)[i];
                        }
                        llvm::outs() << "]\n";
                    }

                    if (auto effects = reactionOp.getEffects()) {
                        llvm::outs() << "    effects: [";
                        for (unsigned i = 0; i < effects->size(); ++i) {
                            if (i > 0) llvm::outs() << ", ";
                            llvm::outs() << (*effects)[i];
                        }
                        llvm::outs() << "]\n";
                    }
                } else if (auto connection = dyn_cast<ConnectionOp>(&op)) {
                    llvm::outs()
                        << "  Connection: " << connection.getSource() << " -> "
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
// ReactorGraphPass
//===----------------------------------------------------------------------===//

namespace {

/// Helper to format a SymbolRefAttr as a readable string.
/// Simple ref @out => "@out (self)"
/// Nested ref @s::@out => "@s::@out"
static std::string formatPortRef(SymbolRefAttr ref)
{
    std::string result = "@";
    result += ref.getRootReference().getValue().str();
    auto nested = ref.getNestedReferences();
    if (!nested.empty()) {
        result += "::@";
        result += nested[0].getAttr().getValue().str();
    }
    return result;
}

/// Helper to extract the "node" name from a SymbolRefAttr.
/// @s::@out => "s"  (instance name)
/// @out     => "self" (reactor's own port)
static std::string getNodeName(SymbolRefAttr ref)
{
    auto nested = ref.getNestedReferences();
    if (nested.empty()) return "self";
    return ref.getRootReference().getValue().str();
}

/// Helper to extract the port name from a SymbolRefAttr.
/// @s::@out => "out"
/// @out     => "out"
static std::string getPortName(SymbolRefAttr ref)
{
    auto nested = ref.getNestedReferences();
    if (nested.empty()) return ref.getRootReference().getValue().str();
    return nested[0].getAttr().getValue().str();
}

class ReactorGraphPass
        : public impl::RflowReactorGraphPassBase<ReactorGraphPass> {
public:
    void runOnOperation() override
    {
        auto moduleOp = llvm::dyn_cast<mlir::ModuleOp>(getOperation());
        if (!moduleOp) return;

        moduleOp->walk(
            [&](ReactorOp reactor) { printReactorGraph(reactor, moduleOp); });
    }

private:
    void printReactorGraph(ReactorOp reactor, ModuleOp moduleOp)
    {
        llvm::StringRef name = reactor.getSymName();

        // Collect instances
        llvm::SmallVector<InstanceOp> instances;
        for (auto &op : reactor.getBody().front())
            if (auto inst = dyn_cast<InstanceOp>(&op))
                instances.push_back(inst);

        // Collect connections
        llvm::SmallVector<ConnectionOp> connections;
        for (auto &op : reactor.getBody().front())
            if (auto conn = dyn_cast<ConnectionOp>(&op))
                connections.push_back(conn);

        // Skip reactors with no instances and no connections (leaf reactors)
        if (instances.empty() && connections.empty()) return;

        // Print header
        std::string header = "Reactor Graph: @" + name.str();
        std::string border(header.size() + 6, '=');
        llvm::outs() << "\n" << border << "\n";
        llvm::outs() << "== " << header << " ==\n";
        llvm::outs() << border << "\n\n";

        // Print reactor's own ports
        auto funcType =
            mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
        auto inputTypes = funcType.getInputs();
        auto outputTypes = funcType.getResults();
        auto inputNames = reactor.getInputNames();
        auto outputNames = reactor.getOutputNames();

        if (!inputTypes.empty() || !outputTypes.empty()) {
            llvm::outs() << "Ports (self):\n";
            for (unsigned i = 0; i < inputTypes.size(); ++i) {
                auto portName =
                    mlir::cast<mlir::StringAttr>(inputNames[i]).getValue();
                llvm::outs()
                    << "  IN  @" << portName << " : " << inputTypes[i] << "\n";
            }
            for (unsigned i = 0; i < outputTypes.size(); ++i) {
                auto portName =
                    mlir::cast<mlir::StringAttr>(outputNames[i]).getValue();
                llvm::outs()
                    << "  OUT @" << portName << " : " << outputTypes[i] << "\n";
            }
            llvm::outs() << "\n";
        }

        // Print instances with their port info
        if (!instances.empty()) {
            llvm::outs() << "Instances:\n";
            for (auto inst : instances) {
                llvm::outs() << "  @" << inst.getSymName() << " : @"
                             << inst.getReactorType();

                // Look up the reactor type to show its ports
                auto reactorTypeName = inst.getReactorTypeAttr();
                auto* reactorTypeOp = mlir::SymbolTable::lookupSymbolIn(
                    moduleOp,
                    reactorTypeName);
                if (auto reactorType =
                        dyn_cast_or_null<ReactorOp>(reactorTypeOp)) {
                    auto ft = mlir::cast<mlir::FunctionType>(
                        reactorType.getFunctionType());
                    auto inNames = reactorType.getInputNames();
                    auto outNames = reactorType.getOutputNames();

                    // Show input ports
                    for (unsigned i = 0; i < ft.getNumInputs(); ++i) {
                        auto pName =
                            mlir::cast<mlir::StringAttr>(inNames[i]).getValue();
                        llvm::outs() << "\n      IN  @" << pName << " : "
                                     << ft.getInput(i);
                    }
                    // Show output ports
                    for (unsigned i = 0; i < ft.getNumResults(); ++i) {
                        auto pName = mlir::cast<mlir::StringAttr>(outNames[i])
                                         .getValue();
                        llvm::outs() << "\n      OUT @" << pName << " : "
                                     << ft.getResult(i);
                    }
                }
                llvm::outs() << "\n";
            }
            llvm::outs() << "\n";
        }

        // Print connections
        if (!connections.empty()) {
            llvm::outs() << "Connections:\n";
            for (auto conn : connections) {
                auto srcRef = conn.getSourceAttr();
                auto dstRef = conn.getDestinationAttr();

                std::string srcNode = getNodeName(srcRef);
                std::string srcPort = getPortName(srcRef);
                std::string dstNode = getNodeName(dstRef);
                std::string dstPort = getPortName(dstRef);

                llvm::outs() << "  " << formatPortRef(srcRef) << " --> "
                             << formatPortRef(dstRef) << "\n";
            }
            llvm::outs() << "\n";

            // Print ASCII topology diagram
            printTopologyDiagram(reactor, instances, connections);
        }

        llvm::outs() << border << "\n\n";
    }

    void printTopologyDiagram(
        ReactorOp reactor,
        llvm::ArrayRef<InstanceOp> instances,
        llvm::ArrayRef<ConnectionOp> connections)
    {

        llvm::outs() << "Topology:\n\n";

        // Collect unique node names (including "self" for reactor ports)
        llvm::StringMap<llvm::SmallVector<std::string>>
            nodeOutputs; // node -> outgoing edges
        bool hasSelf = false;

        for (auto conn : connections) {
            auto srcRef = conn.getSourceAttr();
            auto dstRef = conn.getDestinationAttr();
            std::string srcNode = getNodeName(srcRef);
            std::string dstNode = getNodeName(dstRef);

            if (srcNode == "self" || dstNode == "self") hasSelf = true;

            std::string edge =
                formatPortRef(srcRef) + " --> " + formatPortRef(dstRef);
            nodeOutputs[srcNode].push_back(edge);
        }

        // Print each instance as a box
        // Connections going: left [src] ----> [dst] right

        // Build adjacency: src_instance -> list of dst_instances
        llvm::StringMap<llvm::SmallVector<std::string>> adjacency;
        for (auto conn : connections) {
            std::string src = getNodeName(conn.getSourceAttr());
            std::string dst = getNodeName(conn.getDestinationAttr());
            // Avoid duplicates
            auto &dsts = adjacency[src];
            if (llvm::find(dsts, dst) == dsts.end()) dsts.push_back(dst);
        }

        // Print reactor's own input ports feeding into instances
        if (hasSelf) {
            llvm::outs() << "  [@ " << reactor.getSymName() << " (self)]\n";
            for (auto &entry : adjacency) {
                if (entry.first() == "self")
                    for (auto &dst : entry.second)
                        llvm::outs() << "      |---> [@" << dst << "]\n";
            }
            llvm::outs() << "\n";
        }

        // Print instance-to-instance connections
        for (auto inst : instances) {
            llvm::StringRef instName = inst.getSymName();
            auto it = adjacency.find(instName);
            if (it != adjacency.end()) {
                llvm::outs() << "  [@" << instName << "]";
                bool first = true;
                for (auto &dst : it->second) {
                    if (first) {
                        llvm::outs() << " ---> ";
                        first = false;
                    } else {
                        llvm::outs() << "\n      |---> ";
                    }
                    if (dst == "self") {
                        llvm::outs()
                            << "[@ " << reactor.getSymName() << " (self)]";
                    } else {
                        llvm::outs() << "[@" << dst << "]";
                    }
                }
                llvm::outs() << "\n";
            } else {
                // Instance with no outgoing connections
                llvm::outs() << "  [@" << instName << "] (no outgoing)\n";
            }
        }

        llvm::outs() << "\n";
    }
};

} // namespace

//===----------------------------------------------------------------------===//
// ConnectionTypeCheckPass
//===----------------------------------------------------------------------===//

namespace {

class ConnectionTypeCheckPass : public impl::RflowConnectionTypeCheckPassBase<
                                    ConnectionTypeCheckPass> {
public:
    void runOnOperation() override
    {
        auto* op = getOperation();
        auto moduleOp = llvm::dyn_cast<mlir::ModuleOp>(op);
        if (!moduleOp) return;

        bool hasError = false;

        moduleOp->walk([&](ReactorOp reactor) {
            for (auto &bodyOp : reactor.getBody().front()) {
                auto conn = dyn_cast<ConnectionOp>(&bodyOp);
                if (!conn) continue;

                auto srcType = resolvePortType(
                    conn.getSourceAttr(),
                    reactor,
                    moduleOp,
                    /*isSource=*/true);
                auto dstType = resolvePortType(
                    conn.getDestinationAttr(),
                    reactor,
                    moduleOp,
                    /*isSource=*/false);

                if (!srcType || !dstType)
                    continue; // Could not resolve; skip (verifier handles
                              // existence)

                if (srcType != dstType) {
                    conn.emitError(
                        "connection type mismatch: source port has type ")
                        << srcType << " but destination port has type "
                        << dstType;
                    hasError = true;
                }
            }
        });

        if (hasError) signalPassFailure();
    }

private:
    /// Resolve the MLIR type of a port referenced by a SymbolRefAttr.
    ///
    /// For source ports:
    ///   @inst::@port  -> output port of inst's reactor type
    ///   @port         -> input port of current reactor (forwarding in)
    ///
    /// For destination ports:
    ///   @inst::@port  -> input port of inst's reactor type
    ///   @port         -> output port of current reactor (forwarding out)
    ///
    mlir::Type resolvePortType(
        SymbolRefAttr ref,
        ReactorOp reactor,
        mlir::ModuleOp moduleOp,
        bool isSource)
    {
        auto nested = ref.getNestedReferences();

        if (nested.empty()) {
            // Serflow-port: @port
            llvm::StringRef portName = ref.getRootReference().getValue();
            auto funcType =
                mlir::cast<mlir::FunctionType>(reactor.getFunctionType());

            if (isSource) {
                // Source serflow-port = reactor input being forwarded to child
                auto inputNames = reactor.getInputNames();
                for (unsigned i = 0; i < inputNames.size(); ++i)
                    if (mlir::cast<mlir::StringAttr>(inputNames[i]).getValue()
                        == portName)
                        return funcType.getInput(i);
            } else {
                // Dest serflow-port = reactor output receiving from child
                auto outputNames = reactor.getOutputNames();
                for (unsigned i = 0; i < outputNames.size(); ++i)
                    if (mlir::cast<mlir::StringAttr>(outputNames[i]).getValue()
                        == portName)
                        return funcType.getResult(i);
            }
            return nullptr;
        }

        // Instance port: @inst::@port
        llvm::StringRef instName = ref.getRootReference().getValue();
        llvm::StringRef portName = nested[0].getAttr().getValue();

        // Find the InstanceOp
        InstanceOp targetInst = nullptr;
        for (auto &bodyOp : reactor.getBody().front()) {
            if (auto inst = dyn_cast<InstanceOp>(&bodyOp)) {
                if (inst.getSymName() == instName) {
                    targetInst = inst;
                    break;
                }
            }
        }
        if (!targetInst) return nullptr;

        // Look up the reactor type
        auto* reactorTypeOp = mlir::SymbolTable::lookupSymbolIn(
            moduleOp,
            targetInst.getReactorTypeAttr());
        auto reactorType = dyn_cast_or_null<ReactorOp>(reactorTypeOp);
        if (!reactorType) return nullptr;

        auto ft = mlir::cast<mlir::FunctionType>(reactorType.getFunctionType());

        if (isSource) {
            // Source instance port = output of that reactor
            auto outNames = reactorType.getOutputNames();
            for (unsigned i = 0; i < outNames.size(); ++i)
                if (mlir::cast<mlir::StringAttr>(outNames[i]).getValue()
                    == portName)
                    return ft.getResult(i);
        } else {
            // Dest instance port = input of that reactor
            auto inNames = reactorType.getInputNames();
            for (unsigned i = 0; i < inNames.size(); ++i)
                if (mlir::cast<mlir::StringAttr>(inNames[i]).getValue()
                    == portName)
                    return ft.getInput(i);
        }

        return nullptr;
    }
};

} // namespace

//===----------------------------------------------------------------------===//
// CyclicDependencyCheckPass
//===----------------------------------------------------------------------===//

namespace {

class CyclicDependencyCheckPass
        : public impl::RflowCyclicDependencyCheckPassBase<
              CyclicDependencyCheckPass> {
public:
    void runOnOperation() override
    {
        auto moduleOp = llvm::dyn_cast<mlir::ModuleOp>(getOperation());
        if (!moduleOp) return;

        bool hasError = false;

        moduleOp->walk([&](ReactorOp reactor) {
            // Build adjacency list: instance name -> set of destination
            // instance names
            llvm::StringMap<llvm::SmallVector<std::string>> adj;

            // Collect all instance names
            llvm::SmallVector<std::string> instanceNames;
            for (auto &op : reactor.getBody().front())
                if (auto inst = dyn_cast<InstanceOp>(&op))
                    instanceNames.push_back(inst.getSymName().str());

            // Build edges from connections
            for (auto &op : reactor.getBody().front()) {
                auto conn = dyn_cast<ConnectionOp>(&op);
                if (!conn) continue;

                auto srcRef = conn.getSourceAttr();
                auto dstRef = conn.getDestinationAttr();

                // Only instance-to-instance edges (both nested refs)
                if (srcRef.getNestedReferences().empty()
                    || dstRef.getNestedReferences().empty())
                    continue;

                std::string srcInst =
                    srcRef.getRootReference().getValue().str();
                std::string dstInst =
                    dstRef.getRootReference().getValue().str();

                if (srcInst != dstInst) {
                    auto &dsts = adj[srcInst];
                    if (llvm::find(dsts, dstInst) == dsts.end())
                        dsts.push_back(dstInst);
                }
            }

            // DFS cycle detection
            // 0 = unvisited, 1 = in stack, 2 = done
            llvm::StringMap<int> state;
            for (auto &name : instanceNames) state[name] = 0;

            llvm::SmallVector<std::string> path;

            std::function<bool(llvm::StringRef)> dfs =
                [&](llvm::StringRef node) -> bool {
                state[node] = 1;
                path.push_back(node.str());

                auto it = adj.find(node);
                if (it != adj.end()) {
                    for (auto &next : it->second) {
                        if (state[next] == 1) {
                            // Found cycle — build cycle string from path
                            std::string cycle;
                            bool inCycle = false;
                            for (auto &p : path) {
                                if (p == next) inCycle = true;
                                if (inCycle) {
                                    if (!cycle.empty()) cycle += " -> ";
                                    cycle += "@" + p;
                                }
                            }
                            cycle += " -> @" + next;

                            reactor.emitError(
                                "cyclic dependency detected: " + cycle);
                            hasError = true;
                            path.pop_back();
                            return true;
                        }
                        if (state[next] == 0) {
                            if (dfs(next)) return true;
                        }
                    }
                }

                state[node] = 2;
                path.pop_back();
                return false;
            };

            for (auto &name : instanceNames)
                if (state[name] == 0) dfs(name);
        });

        if (hasError) signalPassFailure();
    }
};

} // namespace

//===----------------------------------------------------------------------===//
// DeadCodeEliminationPass
//===----------------------------------------------------------------------===//

namespace {

class DeadCodeEliminationPass : public impl::RflowDeadCodeEliminationPassBase<
                                    DeadCodeEliminationPass> {
public:
    void runOnOperation() override
    {
        auto moduleOp = llvm::dyn_cast<mlir::ModuleOp>(getOperation());
        if (!moduleOp) return;

        bool changed = true;
        // Iterate until no more changes (removing a reactor may make others
        // dead)
        while (changed) {
            changed = false;
            changed |= removeDeadStates(moduleOp);
            changed |= removeDeadActions(moduleOp);
            changed |= removeDeadReactors(moduleOp);
        }
    }

private:
    /// Check if a symbol name appears in any reaction's triggers, sources,
    /// effects, or body within the given reactor.
    bool isReferencedInReactions(ReactorOp reactor, llvm::StringRef symName)
    {
        for (auto &op : reactor.getBody().front()) {
            auto reaction = dyn_cast<ReactionOp>(&op);
            if (!reaction) continue;

            // Check triggers
            for (auto trigger : reaction.getTriggers()) {
                auto ref = mlir::cast<mlir::FlatSymbolRefAttr>(trigger);
                if (ref.getValue() == symName) return true;
            }

            // Check sources
            if (auto sources = reaction.getSources()) {
                for (auto src : *sources) {
                    auto ref = mlir::cast<mlir::FlatSymbolRefAttr>(src);
                    if (ref.getValue() == symName) return true;
                }
            }

            // Check effects
            if (auto effects = reaction.getEffects()) {
                for (auto eff : *effects) {
                    auto ref = mlir::cast<mlir::FlatSymbolRefAttr>(eff);
                    if (ref.getValue() == symName) return true;
                }
            }

            // Check body for load/store/schedule referencing this symbol
            bool foundInBody = false;
            reaction.getBody().walk([&](Operation* bodyOp) {
                if (auto load = dyn_cast<LoadOp>(bodyOp)) {
                    if (load.getRef() == symName) foundInBody = true;
                } else if (auto store = dyn_cast<StoreOp>(bodyOp)) {
                    if (store.getRef() == symName) foundInBody = true;
                } else if (auto sched = dyn_cast<ScheduleOp>(bodyOp)) {
                    if (sched.getAction() == symName) foundInBody = true;
                }
            });
            if (foundInBody) return true;
        }
        return false;
    }

    /// Remove StateOps not referenced by any reaction.
    bool removeDeadStates(mlir::ModuleOp moduleOp)
    {
        bool changed = false;
        moduleOp->walk([&](ReactorOp reactor) {
            llvm::SmallVector<StateOp> toRemove;
            for (auto &op : reactor.getBody().front()) {
                auto state = dyn_cast<StateOp>(&op);
                if (!state) continue;
                if (!isReferencedInReactions(reactor, state.getSymName()))
                    toRemove.push_back(state);
            }
            for (auto state : toRemove) {
                llvm::outs()
                    << "DCE: removing unused state @" << state.getSymName()
                    << " from @" << reactor.getSymName() << "\n";
                state.erase();
                changed = true;
            }
        });
        return changed;
    }

    /// Remove ActionOps not referenced by any reaction.
    bool removeDeadActions(mlir::ModuleOp moduleOp)
    {
        bool changed = false;
        moduleOp->walk([&](ReactorOp reactor) {
            llvm::SmallVector<ActionOp> toRemove;
            for (auto &op : reactor.getBody().front()) {
                auto action = dyn_cast<ActionOp>(&op);
                if (!action) continue;
                if (!isReferencedInReactions(reactor, action.getSymName()))
                    toRemove.push_back(action);
            }
            for (auto action : toRemove) {
                llvm::outs()
                    << "DCE: removing unused action @" << action.getSymName()
                    << " from @" << reactor.getSymName() << "\n";
                action.erase();
                changed = true;
            }
        });
        return changed;
    }

    /// Remove ReactorOps not instantiated by any other reactor.
    bool removeDeadReactors(mlir::ModuleOp moduleOp)
    {
        // Collect all instantiated reactor type names
        llvm::StringSet<> instantiated;
        moduleOp->walk([&](InstanceOp inst) {
            instantiated.insert(inst.getReactorType());
        });

        llvm::SmallVector<ReactorOp> toRemove;
        moduleOp->walk([&](ReactorOp reactor) {
            llvm::StringRef name = reactor.getSymName();

            // Keep if instantiated
            if (instantiated.contains(name)) return;

            // Keep top-level reactors (no inputs and no outputs = likely main)
            auto funcType =
                mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
            if (funcType.getNumInputs() == 0 && funcType.getNumResults() == 0)
                return;

            toRemove.push_back(reactor);
        });

        bool changed = false;
        for (auto reactor : toRemove) {
            llvm::outs() << "DCE: removing unused reactor @"
                         << reactor.getSymName() << "\n";
            reactor.erase();
            changed = true;
        }
        return changed;
    }
};

} // namespace

//===----------------------------------------------------------------------===//
// Pass Registration
//===----------------------------------------------------------------------===//

std::unique_ptr<Pass> createDumpReactorsPass()
{
    return std::make_unique<DumpReactorsPass>();
}

std::unique_ptr<Pass> createReactorGraphPass()
{
    return std::make_unique<ReactorGraphPass>();
}

std::unique_ptr<Pass> createConnectionTypeCheckPass()
{
    return std::make_unique<ConnectionTypeCheckPass>();
}

std::unique_ptr<Pass> createCyclicDependencyCheckPass()
{
    return std::make_unique<CyclicDependencyCheckPass>();
}

std::unique_ptr<Pass> createDeadCodeEliminationPass()
{
    return std::make_unique<DeadCodeEliminationPass>();
}

} // namespace rflow
} // namespace mlir