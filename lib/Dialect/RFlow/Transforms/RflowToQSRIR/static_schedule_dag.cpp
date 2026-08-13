//
// Created by tanneberger on 7/30/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/static_schedule_dag.hpp"
#include "llvm/Support/GraphWriter.h"

#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/LLVMIR/LLVMTypes.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/Location.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"

#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/ssfa.hpp"

#include <mlir/Dialect/Func/IR/FuncOps.h.inc>

void StaticSchedule::assign_cores(std::size_t max_cores) {
  std::function<void(StaticScheduleNode*, std::size_t)> greed_assigned_decent = [&](StaticScheduleNode* node,
                                                                                    std::size_t core) {
    for (auto edge : node->getEdges()) {
      auto downstream_node = edge->getTargetNode();

      if (downstream_node.get_core() == -1 && downstream_node.get_type() == StaticScheduleNodeType::TASK) {
        auto reaction_name = downstream_node.get_reaction().second.to_string("_") +
                             downstream_node.get_reaction().first.getSymName()->str();
        llvm::errs() << "assigning core:" << reaction_name << " = " << core << "\n";
        downstream_node.assign_core(core);
        greed_assigned_decent(&downstream_node, core);
        break;
      }
    }
  };

  std::size_t current_core = 0;
  for (auto node : *this) {
    if (node->get_core() == -1) {
      // greed_assigned_decent(node, current_core);
      current_core = (current_core + 1) % max_cores;
      if (node->get_type() == StaticScheduleNodeType::TASK) {
        node->assign_core(current_core);
      }
    }
  }
}
auto StaticSchedule::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "Static Schedule");
  return out;
}

auto StaticSchedule::emit_qsrir(mlir::MLIRContext& context) -> mlir::ModuleOp {
  constexpr std::size_t number_of_cores = 2;

  mlir::OpBuilder builder(&context);
  mlir::Location loc = builder.getUnknownLoc();
  mlir::ModuleOp module = mlir::ModuleOp::create(loc);

  mlir::Type i32Type = mlir::IntegerType::get(&context, 32);
  mlir::Type i64Type = mlir::IntegerType::get(&context, 64);

  auto reaction_name = [](StaticScheduleNode& node) -> std::string {
    auto& [reaction_op, reactor_instance] = node.get_reaction();
    return reactor_instance.to_string("_") + reaction_op.getSymName()->str();
  };
  for (auto& edge : owned_edges_) {
    auto target_node = edge->getTargetNode();
  }

  std::map<std::pair<std::size_t, std::size_t>, mlir::Operation*> sync_values{};
  auto get_sync_value = [&](std::size_t src, std::size_t dst) -> mlir::Value {
    return sync_values.at({src, dst})->getResult(0);
  };
  for (std::size_t src = 0; src < number_of_cores; ++src) {
    for (std::size_t dst = 0; dst < number_of_cores; ++dst) {
      if (src == dst)
        continue;
      auto synchronization = builder.create<mlir::LLVM::ConstantOp>(loc, i32Type, 0);
      module.push_back(synchronization.getOperation());
      sync_values[{src, dst}] = synchronization.getOperation();
    }
  }

  std::map<std::string, mlir::func::FuncOp> reactions_{};
  for (auto& node : this->owned_nodes_) {
    if (node->get_type() != StaticScheduleNodeType::TASK)
      continue;

    auto reaction_op = node->get_reaction().first;
    auto block = reaction_op->getBlock();

    llvm::SmallVector<mlir::Type, 4> inputs;
    for (auto arg = block->args_begin(); arg != block->args_end(); ++arg) {
      auto src_type = arg->getType();
      if (isa<mlir::rflow::InputType>(src_type) || isa<mlir::rflow::OutputType>(src_type)) {
        inputs.push_back(src_type);
      }
    }

    auto reaction_func_type = builder.getFunctionType(inputs, /*results=*/{});
    builder.setInsertionPointToEnd(module.getBody());

    auto name = reaction_name(*node);
    auto funcOp = builder.create<mlir::func::FuncOp>(loc, name, reaction_func_type);

    auto* entryBlock = new mlir::Block();
    funcOp.getBody().push_back(entryBlock);
    builder.setInsertionPointToEnd(entryBlock);
    mlir::LLVM::ReturnOp::create(builder, loc, mlir::ValueRange{});

    reactions_[name] = funcOp;
  }

  auto schedule_func_type = builder.getFunctionType(/*inputs=*/{}, /*results=*/{});
  for (auto core = 0; core < number_of_cores; ++core) {
    builder.setInsertionPointToEnd(module.getBody());
    auto funcOp = builder.create<mlir::func::FuncOp>(loc, "schedule_" + std::to_string(core), schedule_func_type);

    auto* entryBlock = new mlir::Block();
    funcOp.getBody().push_back(entryBlock);
    builder.setInsertionPointToEnd(entryBlock);

    for (auto topo_iterator = this->topo_begin(core); topo_iterator != this->topo_end(); ++topo_iterator) {
      auto& current_node = *topo_iterator;

      if (current_node.get_type() == StaticScheduleNodeType::SYNC) {
        continue;
      }

      auto reaction_core = current_node.get_core();

      // Wait on cross-core upstream tasks before executing.
      for (auto* upstream_node : current_node.get_upstreams()) {
        if (upstream_node->get_type() != StaticScheduleNodeType::TASK)
          continue;
        auto upstream_core = upstream_node->get_core();
        if (upstream_core == reaction_core)
          continue;
        auto compared = mlir::LLVM::ConstantOp::create(builder, loc, i64Type, 1);
        // mlir::qsrir::AwaitOp::create(
        //     builder, loc, get_sync_value(upstream_core, reaction_core), compared.getResult());
      }

      // Execute the reaction.
      auto name = reaction_name(current_node);
      auto& function_op = reactions_.at(name);
      mlir::FlatSymbolRefAttr symbolRef = mlir::FlatSymbolRefAttr::get(function_op.getContext(), function_op.getName());
      mlir::qsrir::ExecuteOp::create(builder, loc, symbolRef);

      // Reset cross-core upstream sync variables.
      for (auto* upstream_node : current_node.get_upstreams()) {
        if (upstream_node->get_type() != StaticScheduleNodeType::TASK)
          continue;
        auto upstream_core = upstream_node->get_core();
        if (upstream_core == reaction_core)
          continue;
        mlir::Type llvmPtrType = mlir::LLVM::LLVMPointerType::get(builder.getContext());
        mlir::Value nullPtr = mlir::LLVM::ZeroOp::create(builder, loc, llvmPtrType);
        mlir::LLVM::StoreOp::create(builder, loc, get_sync_value(upstream_core, reaction_core), nullPtr);
      }

      // Signal cross-core downstream tasks.
      for (auto* downstream_edge : current_node.getEdges()) {
        auto& downstream_node = downstream_edge->getTargetNode();
        if (downstream_node.get_type() != StaticScheduleNodeType::TASK)
          continue;
        auto downstream_core = downstream_node.get_core();
        if (downstream_core == reaction_core)
          continue;
        auto store_value = mlir::LLVM::ConstantOp::create(builder, loc, i64Type, 1);
        mlir::LLVM::StoreOp::create(builder, loc, get_sync_value(reaction_core, downstream_core), store_value);
      }
    }

    mlir::LLVM::ReturnOp::create(builder, loc, mlir::ValueRange{});
  }

  return module;
}
