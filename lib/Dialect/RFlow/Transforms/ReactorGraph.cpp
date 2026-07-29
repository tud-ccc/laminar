/// Implements the reactor graph topology pass.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h"

#include "llvm/Support/raw_ostream.h"
#include <mlir/IR/Location.h>
#include <mlir/Support/LLVM.h>

namespace mlir {
namespace rflow {

#define GEN_PASS_DEF_RFLOWREACTORGRAPHPASS
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h.inc"

namespace {

/// Format a SymbolRefAttr as a readable string.
///   @out      => "@out"
///   @s::@out  => "@s::@out"
static std::string formatPortRef(SymbolRefAttr ref) {
  std::string result = "@";
  result += ref.getRootReference().getValue().str();
  auto nested = ref.getNestedReferences();
  if (!nested.empty()) {
    result += "::@";
    result += nested[0].getAttr().getValue().str();
  }
  return result;
}

/// Return the node name for use in the topology diagram.
///   @s::@out => "s"     (instance name)
///   @out     => "self"  (this reactor's own port)
static std::string getNodeName(SymbolRefAttr ref) {
  if (ref.getNestedReferences().empty())
    return "self";
  return ref.getRootReference().getValue().str();
}

class ReactorGraphPass : public impl::RFlowReactorGraphPassBase<ReactorGraphPass> {
public:
  /// @brief Entry point for the reactor graph pass. Walks all ReactorOps
  ///        in the module and prints their connection graphs.

  void runOnOperation() override {
    auto moduleOp = llvm::dyn_cast<mlir::ModuleOp>(getOperation());
    if (!moduleOp)
      return;

    moduleOp->walk([&](ReactorOp reactor) { printReactorGraph(reactor, moduleOp); });
  }

private:
  /// Print the full graph section for one reactor.
  /// @brief Prints the full connection graph for a single reactor in
  ///        DOT-like format.
  /// @param reactor The reactor to print.
  /// @param moduleOp The parent module (used to resolve instance types).
  void printReactorGraph(ReactorOp reactor, ModuleOp moduleOp) {
    // Collect instances and connections from the reactor body.
    llvm::SmallVector<InstanceOp> instances;
    llvm::SmallVector<ConnectOp> connections;
    for (auto& op : reactor.getBody().front()) {
      if (auto inst = dyn_cast<InstanceOp>(&op))
        instances.push_back(inst);
      if (auto conn = dyn_cast<ConnectOp>(&op))
        connections.push_back(conn);
    }

    // Skip leaf reactors that have no topology to display.
    if (instances.empty() && connections.empty())
      return;

    // Print a bordered section header.
    std::string header = "Reactor Graph: @" + reactor.getSymName().str();
    std::string border(header.size() + 6, '=');
    llvm::outs() << "\n"
                 << border << "\n"
                 << "== " << header << " ==\n"
                 << border << "\n\n";

    printSelfPorts(reactor);
    printInstances(reactor, instances, moduleOp);
    if (!connections.empty()) {
      printConnections(connections);
      printTopologyDiagram(reactor, instances, connections);
    }

    llvm::outs() << border << "\n\n";
  }

  /// Print the reactor's own (self) input and output ports.
  /// @brief Returns the graph node name for a port reference.
  ///        Nested refs like @s::@out return the instance name "s",
  ///        simple refs like @out return "self".
  /// @param ref The symbol reference to convert.
  /// @return A string node name.
  void printSelfPorts(ReactorOp reactor) {
    auto funcType = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
    auto inputTypes = funcType.getInputs();
    auto outputTypes = funcType.getResults();
    auto inputNames = reactor.getInputNames();
    auto outputNames = reactor.getOutputNames();

    if (inputTypes.empty() && outputTypes.empty())
      return;

    llvm::outs() << "Ports (self):\n";
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
      auto name = mlir::cast<mlir::StringAttr>(inputNames[i]).getValue();
      llvm::outs() << "  IN  @" << name << " : " << inputTypes[i] << "\n";
    }
    for (unsigned i = 0; i < outputTypes.size(); ++i) {
      auto name = mlir::cast<mlir::StringAttr>(outputNames[i]).getValue();
      llvm::outs() << "  OUT @" << name << " : " << outputTypes[i] << "\n";
    }
    llvm::outs() << "\n";
  }

  /// Print each instance together with its port signature (looked up from
  /// the reactor type definition in the module symbol table).
  void printInstances(ReactorOp, llvm::ArrayRef<InstanceOp> instances, ModuleOp moduleOp) {
    if (instances.empty())
      return;

    llvm::outs() << "Instances:\n";
    for (auto inst : instances) {
      auto instance_name = mlir::dyn_cast<mlir::NameLoc>(inst.getLoc()).getName().str();
      llvm::outs() << "  @" << instance_name << " : @" << inst.getReactorType();

      // Look up the reactor type to display port names and types.
      auto* reactorTypeOp = mlir::SymbolTable::lookupSymbolIn(moduleOp, inst.getReactorTypeAttr());
      if (auto reactorType = dyn_cast_or_null<ReactorOp>(reactorTypeOp)) {
        auto ft = mlir::cast<mlir::FunctionType>(reactorType.getFunctionType());
        auto inNames = reactorType.getInputNames();
        auto outNames = reactorType.getOutputNames();

        for (unsigned i = 0; i < ft.getNumInputs(); ++i) {
          auto pName = mlir::cast<mlir::StringAttr>(inNames[i]).getValue();
          llvm::outs() << "\n      IN  @" << pName << " : " << ft.getInput(i);
        }
        for (unsigned i = 0; i < ft.getNumResults(); ++i) {
          auto pName = mlir::cast<mlir::StringAttr>(outNames[i]).getValue();
          llvm::outs() << "\n      OUT @" << pName << " : " << ft.getResult(i);
        }
      }
      llvm::outs() << "\n";
    }
    llvm::outs() << "\n";
  }

  /// Print the list of symbolic connections.
  void printConnections(llvm::ArrayRef<ConnectOp> connections) {
    llvm::outs() << "Connections:\n";
    for (auto conn : connections)
      if (Operation* conn_source_defining_op = conn.getSource().getDefiningOp(),
          *conn_dest_defining_op = conn.getDest().getDefiningOp();
          conn_source_defining_op && conn_dest_defining_op)
        if (auto src_name_loc = mlir::dyn_cast<mlir::NameLoc>(conn_source_defining_op->getLoc()),
            dest_name_loc = mlir::dyn_cast<mlir::NameLoc>(conn_dest_defining_op->getLoc());
            src_name_loc && dest_name_loc) {
          llvm::outs() << "  @" << src_name_loc.getName().str() << "." << conn.getSourcePort() << " --> @"
                       << dest_name_loc.getName().str() << "." << conn.getDestPort() << "\n";
          llvm::outs() << "\n";
        }
  }
  /// Print an ASCII diagram showing data-flow direction between nodes.
  /// Nodes are either "self" (this reactor's own ports) or instance names.
  void printTopologyDiagram(ReactorOp reactor, llvm::ArrayRef<InstanceOp> instances,
                            llvm::ArrayRef<ConnectOp> connections) {
    llvm::outs() << "Topology:\n\n";

    // Determine whether any connection touches self (the parent reactor).
    bool hasSelf = false;
    for (auto conn : connections)
      if (Operation* conn_source_defining_op = conn.getSource().getDefiningOp(),
          *conn_dest_defining_op = conn.getDest().getDefiningOp();
          conn_source_defining_op && conn_dest_defining_op)
        if (auto src_name_loc = mlir::dyn_cast<mlir::NameLoc>(conn_source_defining_op->getLoc()),
            dest_name_loc = mlir::dyn_cast<mlir::NameLoc>(conn_dest_defining_op->getLoc());
            src_name_loc && dest_name_loc)
          if (src_name_loc.getName().str() == "self" || dest_name_loc.getName().str() == "self")
            hasSelf = true;

    // Build adjacency list: src node name -> list of dst node names.
    // Duplicate edges (multiple ports between the same pair) are merged.
    llvm::StringMap<llvm::SmallVector<std::string>> adjacency;
    for (auto conn : connections) {
      std::string src = "";
      std::string dst = "";
      if (Operation* conn_source_defining_op = conn.getSource().getDefiningOp(),
          *conn_dest_defining_op = conn.getDest().getDefiningOp();
          conn_source_defining_op && conn_dest_defining_op)
        if (auto src_name_loc = mlir::dyn_cast<mlir::NameLoc>(conn_source_defining_op->getLoc()),
            dest_name_loc = mlir::dyn_cast<mlir::NameLoc>(conn_dest_defining_op->getLoc());
            src_name_loc && dest_name_loc) {
          src = src_name_loc.getName().str();
          dst = dest_name_loc.getName().str();
        }
      auto& dsts = adjacency[src];
      if (llvm::find(dsts, dst) == dsts.end())
        dsts.push_back(dst);
    }

    // Print self node feeding into instances (reactor input forwarding).
    if (hasSelf) {
      llvm::outs() << "  [@ " << reactor.getSymName() << " (self)]\n";
      for (auto& entry : adjacency)
        if (entry.first() == "self")
          for (auto& dst : entry.second)
            llvm::outs() << "      |---> [@" << dst << "]\n";
      llvm::outs() << "\n";
    }

    // Print outgoing edges for each instance in declaration order.
    for (auto inst : instances) {
      auto instName = mlir::dyn_cast<mlir::NameLoc>(inst.getLoc()).getName().str();
      auto it = adjacency.find(instName);
      if (it != adjacency.end()) {
        llvm::outs() << "  [@" << instName << "]";
        bool first = true;
        for (auto& dst : it->second) {
          if (first) {
            llvm::outs() << " ---> ";
            first = false;
          } else {
            llvm::outs() << "\n      |---> ";
          }
          if (dst == "self")
            llvm::outs() << "[@ " << reactor.getSymName() << " (self)]";
          else
            llvm::outs() << "[@" << dst << "]";
        }
        llvm::outs() << "\n";
      } else {
        // Instance has no outgoing connections (sink node).
        llvm::outs() << "  [@" << instName << "] (no outgoing)\n";
      }
    }

    llvm::outs() << "\n";
  }
};

} // namespace

std::unique_ptr<Pass> createReactorGraphPass() { return std::make_unique<ReactorGraphPass>(); }

} // namespace rflow
} // namespace mlir

// Pass registration for all rflow transforms.
// Placed here after Passes.cpp was removed; must be at namespace scope.
namespace mlir {
namespace rflow {
#define GEN_PASS_REGISTRATION
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h.inc"
} // namespace rflow
} // namespace mlir
