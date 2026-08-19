//
// Created by tanneberger on 8/13/26.
//

#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRTypes.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/qsrir_emitter.hpp"

#include <mlir/Dialect/ArmSME/IR/ArmSME.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/LLVMIR/BasicPtxBuilderInterface.h>

void QSRIREmitter::emit_reactions() {
  mlir::Location loc = builder_.getUnknownLoc();

  for (auto& node : this->schedule_.owned_nodes_) {
    if (node->get_type() != StaticScheduleNodeType::TASK) {
      continue;
    }

    auto& [reaction_op, reactor_instance] = node->get_reaction();

    llvm::SmallVector<mlir::Type> input_types;
    llvm::SmallVector<mlir::Type> result_types;

    auto* ctx = builder_.getContext();
    for (mlir::Type ty : reaction_op.getSourcetypes().getTypes()) {
      if (auto input_ty = mlir::dyn_cast<mlir::rflow::InputType>(ty))
        input_types.push_back(mlir::qsrir::OptionType::get(ctx, input_ty.getElementType()));
    }
    for (mlir::Type ty : reaction_op.getObservertypes().getTypes()) {
      if (auto input_ty = mlir::dyn_cast<mlir::rflow::InputType>(ty))
        input_types.push_back(mlir::qsrir::OptionType::get(ctx, input_ty.getElementType()));
    }
    for (mlir::Type ty : reaction_op.getEffecttypes().getTypes()) {
      if (auto output_ty = mlir::dyn_cast<mlir::rflow::OutputType>(ty))
        result_types.push_back(mlir::qsrir::OptionType::get(ctx, output_ty.getElementType()));
    }

    auto reaction_func_type = builder_.getFunctionType(input_types, result_types);
    builder_.setInsertionPointToEnd(module_.getBody());

    auto name = get_reaction_name(*node);
    auto funcOp = mlir::func::FuncOp::create(builder_, loc, name, reaction_func_type);

    auto* entryBlock = funcOp.addEntryBlock();
    builder_.setInsertionPointToEnd(entryBlock);

    llvm::SmallVector<mlir::Value> return_vals;
    for (mlir::Type result_type : result_types)
      return_vals.push_back(mlir::qsrir::NoneOp::create(builder_, loc, result_type).getResult());
    mlir::func::ReturnOp::create(builder_, loc, return_vals);

    reactions_[name] = funcOp;
  }
}

void QSRIREmitter::emit_sync_points() {
  mlir::Location loc = builder_.getUnknownLoc();
  builder_.setInsertionPointToEnd(module_.getBody());

  for (std::size_t src = 0; src < number_of_cores_; ++src) {
    for (std::size_t dst = 0; dst < number_of_cores_; ++dst) {
      auto sync_op =
          mlir::qsrir::SyncPointOp::create(builder_, loc, mlir::qsrir::SyncPointType::get(builder_.getContext()));
      sync_values_[{src, dst}] = sync_op.getOperation();
    }
  }
}

void QSRIREmitter::emit_container() {
  mlir::Location loc = builder_.getUnknownLoc();
  builder_.setInsertionPointToEnd(module_.getBody());

  for (auto& edge : schedule_.owned_edges_) {
    if (edge->get_type() == StaticScheduleEdgeType::DATA_DEP) {
      mlir::Type connection_type = edge->get_mlir_type();
      auto container = mlir::qsrir::ContainerOp::create(
          builder_, loc, mlir::qsrir::ContainerType::get(builder_.getContext(), connection_type), connection_type);
      StaticScheduleNode* upstream_node = edge->get_source();
      StaticScheduleNode* downstream_node = &edge->getTargetNode();
      containers_[{upstream_node, downstream_node}] = container;
    }
  }
}

void QSRIREmitter::emit_single_reaction(StaticScheduleNode& current_node) {
  mlir::Location loc = builder_.getUnknownLoc();
  auto current_reaction_op = current_node.get_reaction().first;

  assert(current_node.get_type() == StaticScheduleNodeType::TASK);
  auto reaction_core = current_node.get_core();

  // Wait on cross-core upstream tasks before executing, by utilizing the await op
  for (auto* upstream_node : current_node.get_upstreams()) {
    if (upstream_node->get_type() != StaticScheduleNodeType::TASK)
      continue;
    auto upstream_core = upstream_node->get_core();
    mlir::qsrir::AwaitOp::create(builder_, loc, get_sync_value(upstream_core, reaction_core));
  }

  // Check each upstream container for a value and collect the i1 results.
  llvm::SmallVector<mlir::Value> is_some_results;
  for (auto* upstream_node : current_node.get_upstreams()) {
    if (upstream_node->get_type() != StaticScheduleNodeType::TASK)
      continue;
    auto it = containers_.find({upstream_node, &current_node});
    if (it == containers_.end())
      continue; // no DATA_DEP edge between these two reactions
    auto is_some = mlir::qsrir::IsSomeOp::create(builder_, loc, builder_.getI1Type(), it->second->getResult(0));
    is_some_results.push_back(is_some->getResult(0));
  }

  auto needs_exec = mlir::qsrir::NeedsExecutionOp::create(builder_, loc, builder_.getI1Type(), is_some_results);

  mlir::scf::IfOp::create(builder_, loc, needs_exec, [&](mlir::OpBuilder& builder, mlir::Location scoped_loc) {
    // Load Values from Containers

    llvm::SmallVector<mlir::Value> loaded_values;
    for (auto* upstream_node : current_node.get_upstreams()) {
      if (upstream_node->get_type() != StaticScheduleNodeType::TASK)
        continue;
      auto it = containers_.find({upstream_node, &current_node});
      if (it == containers_.end())
        continue; // no DATA_DEP edge between these two reactions

      auto element_type = getElementTypeOrSelf(it->second->getResult(0));
      // auto element_type =
      // mlir::cast<mlir::qsrir::ContainerType>(it->second->getResult(0).getType()).getElementType();
      auto load_op = mlir::qsrir::LoadOp::create(
          builder, scoped_loc, mlir::qsrir::OptionType::get(&context_, element_type), it->second->getResult(0));
      loaded_values.push_back(load_op.getResult());
    }

    // Execute the reaction.
    auto name = get_reaction_name(current_node);
    auto& function_op = reactions_.at(name);
    mlir::FlatSymbolRefAttr symbolRef = mlir::FlatSymbolRefAttr::get(function_op.getContext(), function_op.getName());
    llvm::SmallVector<mlir::Type> result_types(function_op.getResultTypes().begin(),
                                               function_op.getResultTypes().end());
    auto execute_result = mlir::qsrir::ExecuteOp::create(builder, scoped_loc, result_types, symbolRef, loaded_values);

    // Store each output of the reaction into the corresponding downstream container.
    auto output_it = execute_result.getOutputs().begin();
    for (auto* edge : llvm::make_range(current_node.begin(), current_node.end())) {
      if (output_it == execute_result.getOutputs().end())
        break;
      if (edge->get_type() != StaticScheduleEdgeType::DATA_DEP)
        continue;
      auto* downstream_node = &edge->getTargetNode();
      auto it = containers_.find({&current_node, downstream_node});
      if (it == containers_.end())
        continue;
      mlir::qsrir::StoreOp::create(builder, scoped_loc, it->second->getResult(0), *output_it);
      ++output_it;
    }
  });

  // Reset cross-core upstream sync variables.
  for (auto* upstream_node : current_node.get_upstreams()) {
    if (upstream_node->get_type() != StaticScheduleNodeType::TASK)
      continue;
    auto upstream_core = upstream_node->get_core();

    mlir::qsrir::SignalOp::create(builder_, loc, get_sync_value(upstream_core, reaction_core));
  }
}
void QSRIREmitter::emit_schedule_for_core(std::size_t current_core) {
  mlir::Location loc = builder_.getUnknownLoc();

  auto schedule_func_type = builder_.getFunctionType(/*inputs=*/{}, /*results=*/{});
  builder_.setInsertionPointToEnd(module_.getBody());
  auto funcOp =
      mlir::func::FuncOp::create(builder_, loc, "schedule_" + std::to_string(current_core), schedule_func_type);

  auto* entryBlock = funcOp.addEntryBlock();
  builder_.setInsertionPointToEnd(entryBlock);

  for (auto topo_iterator = schedule_.topo_begin(current_core); topo_iterator != schedule_.topo_end();
       ++topo_iterator) {
    auto& current_node = *topo_iterator;
    if (current_node.get_type() == StaticScheduleNodeType::TASK) {
      emit_single_reaction(current_node);
    }
  }

  mlir::LLVM::ReturnOp::create(builder_, loc, mlir::ValueRange{});
}

void QSRIREmitter::emit_schedule() {
  emit_reactions();
  emit_sync_points();
  emit_container();

  for (std::size_t core = 0; core < number_of_cores_; ++core) {
    emit_schedule_for_core(core);
  }
}
auto QSRIREmitter::emit_qsrir() -> mlir::ModuleOp {
  emit_schedule();
  return module_;
}
