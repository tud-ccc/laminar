//
// Created by tanneberger on 8/13/26.
//

#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRTypes.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/qsrir.hpp"
#include "rflow-analysis/elements/timer.hpp"

#include <mlir/InitAllDialects.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/LLVMIR/LLVMAttrs.h>
#include <mlir/Dialect/SCF/IR/SCF.h>

auto QSRIREmitter::phase_name(EmitterPhase phase) -> std::string {
  switch (phase) {
  case EmitterPhase::STARTUP:
    return "startup";
  case EmitterPhase::PERIODIC:
    return "periodic";
  case EmitterPhase::SHUTDOWN:
    return "shutdown";
  }
  llvm_unreachable("unknown EmitterPhase");
}

auto QSRIREmitter::get_rfg(EmitterPhase phase) -> ReactionFiringGraph& {
  switch (phase) {
  case EmitterPhase::STARTUP:
    return startup_rfg_;
  case EmitterPhase::PERIODIC:
    return periodic_rfg_;
  case EmitterPhase::SHUTDOWN:
    return shutdown_rfg_;
  }
  llvm_unreachable("unknown EmitterPhase");
}

void QSRIREmitter::emit_reactions() {
  mlir::Location loc = builder_.getUnknownLoc();

  for (EmitterPhase phase : {EmitterPhase::STARTUP, EmitterPhase::PERIODIC, EmitterPhase::SHUTDOWN}) {
    for (auto& node : get_rfg(phase).owned_nodes_) {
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

      if (!reactions_.contains(name)) {
        // TODO(reaction-bodies): Remove this block once the rflow dialect
        // supports inline reaction body regions.  If the source module already
        // defines this function (e.g. for testing with explicit MLIR bodies),
        // clone it (along with any private helpers it references) into the new
        // output module instead of generating an empty stub.
        bool cloned = false;
        if (source_module_ && !module_.lookupSymbol<mlir::func::FuncOp>(name)) {
          if (auto src_fn = source_module_.lookupSymbol<mlir::func::FuncOp>(name)) {
            // Clone the reaction body into the output module.
            mlir::OpBuilder::InsertionGuard guard(builder_);
            builder_.setInsertionPointToEnd(module_.getBody());
            auto cloned_fn = mlir::cast<mlir::func::FuncOp>(builder_.clone(*src_fn));
            reactions_[name] = cloned_fn;
            // Also clone any private func.func helpers referenced from this body
            // that haven't been copied yet (e.g. __rflow_print_* declarations).
            src_fn.walk([&](mlir::func::CallOp call) {
              auto callee = call.getCallee();
              if (!module_.lookupSymbol(callee)) {
                if (auto helper = source_module_.lookupSymbol<mlir::func::FuncOp>(callee)) {
                  builder_.setInsertionPointToStart(module_.getBody());
                  builder_.clone(*helper);
                }
              }
            });
            cloned = true;
          }
        }
        if (!cloned) {
          builder_.setInsertionPointToEnd(module_.getBody());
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
    }
  }
}

void QSRIREmitter::emit_sync_points() {
  mlir::Location loc = builder_.getUnknownLoc();
  builder_.setInsertionPointToEnd(module_.getBody());
  auto* ctx = builder_.getContext();

  for (EmitterPhase phase : {EmitterPhase::STARTUP, EmitterPhase::PERIODIC, EmitterPhase::SHUTDOWN}) {
    for (std::size_t src = 0; src < number_of_cores_; ++src) {
      for (std::size_t dst = 0; dst < number_of_cores_; ++dst) {
        std::string sym = "sp_" + phase_name(phase) + "_" + std::to_string(src) + "_" + std::to_string(dst);
        mlir::qsrir::SyncPointOp::create(builder_, loc, mlir::StringAttr::get(ctx, sym));
        sync_names_[{phase, src, dst}] = sym;
      }
    }
  }
}

auto QSRIREmitter::sync_sym(EmitterPhase phase, std::size_t src, std::size_t dst) -> mlir::FlatSymbolRefAttr {
  auto* ctx = builder_.getContext();
  const auto& sym = sync_names_.at({phase, src, dst});
  return mlir::FlatSymbolRefAttr::get(ctx, sym);
}

void QSRIREmitter::emit_container() {
  mlir::Location loc = builder_.getUnknownLoc();
  builder_.setInsertionPointToEnd(module_.getBody());
  auto* ctx = builder_.getContext();

  for (EmitterPhase phase : {EmitterPhase::STARTUP, EmitterPhase::PERIODIC, EmitterPhase::SHUTDOWN}) {
    for (auto& edge : get_rfg(phase).owned_edges_) {
      if (edge->get_type() == ReactionFiringEdgeType::DATA_DEP) {
        mlir::Type element_type = edge->get_mlir_type();
        std::string sym = "c" + std::to_string(container_counter_++);
        mlir::qsrir::ContainerOp::create(builder_, loc, mlir::StringAttr::get(ctx, sym),
                                         mlir::TypeAttr::get(element_type));
        ReactionFiringNode* upstream_node = edge->get_source();
        ReactionFiringNode* downstream_node = &edge->getTargetNode();
        container_info_[{upstream_node, downstream_node}] = {sym, element_type};
      }
    }
  }
}

auto QSRIREmitter::emit_get_container(ReactionFiringNode* upstream, ReactionFiringNode* downstream, mlir::OpBuilder& b)
    -> mlir::Value {
  mlir::Location loc = b.getUnknownLoc();
  auto* ctx = b.getContext();
  auto& [sym, element_type] = container_info_.at({upstream, downstream});
  auto ref = mlir::FlatSymbolRefAttr::get(ctx, sym);
  auto container_type = mlir::qsrir::ContainerType::get(ctx, element_type);
  return mlir::qsrir::GetContainerOp::create(b, loc, container_type, ref).getResult();
}

void QSRIREmitter::emit_single_reaction(ReactionFiringNode& current_node, EmitterPhase phase) {
  mlir::Location loc = builder_.getUnknownLoc();

  assert(current_node.get_type() == StaticScheduleNodeType::TASK);
  auto reaction_core = current_node.get_core();

  // Wait on cross-core upstream tasks before executing.
  // Only emit awaits for DATA_DEP upstreams (those with a container).
  // Ordering-only (SYNC_DEP) upstreams have no corresponding signal, so
  // generating an await for them causes deadlock in fan-out/full-mesh
  // topologies where the scheduler adds ordering edges without data flow.
  for (auto* upstream_node : current_node.get_upstreams()) {
    if (upstream_node->get_type() != StaticScheduleNodeType::TASK)
      continue;
    if (container_info_.find({upstream_node, &current_node}) == container_info_.end())
      continue;
    auto upstream_core = upstream_node->get_core();
    if (upstream_core != reaction_core) {
      mlir::qsrir::AwaitOp::create(builder_, loc, sync_sym(phase, upstream_core, reaction_core));
    }
  }

  // Check each upstream container for a value and collect the i1 results.
  llvm::SmallVector<mlir::Value> is_some_results;
  for (auto* upstream_node : current_node.get_upstreams()) {
    if (upstream_node->get_type() != StaticScheduleNodeType::TASK)
      continue;
    auto it = container_info_.find({upstream_node, &current_node});
    if (it == container_info_.end())
      continue;
    auto sym_ref = mlir::FlatSymbolRefAttr::get(&context_, it->second.first);
    auto is_some = mlir::qsrir::IsSomeOp::create(builder_, loc, builder_.getI1Type(), sym_ref);
    is_some_results.push_back(is_some->getResult(0));
  }

  // here we will check if the reaction needs execution if its triggered by a timer
  auto reaction_op = current_node.get_reaction().first;
  auto sources = reaction_op.getSources();
  auto source_types = reaction_op.getSourcetypes();
  for (auto [src_attr, src_val] : llvm::zip(sources, source_types)) {
    auto src_type = src_val.getType();
    if (isa<mlir::rflow::TimerType>(src_type)) {
      if (auto timer_op = llvm::dyn_cast<mlir::rflow::TimerOp>(src_val.getDefiningOp())) {
        auto& [react_op, reactor_inst] = current_node.get_reaction();
        const auto period = mlir::rflow::analysis::resolveTimerOperand(timer_op.getPeriod(), reactor_inst);
        const auto offset = mlir::rflow::analysis::resolveTimerOperand(timer_op.getOffset(), reactor_inst);
        auto current_logical_time = static_cast<long long>(current_node.get_logical_time().count());

        if ((current_logical_time - offset) % period == 0) {
          auto true_constant = mlir::arith::ConstantIntOp::create(builder_, loc, 1, 1);
          is_some_results.push_back(true_constant->getResult(0));
        }
      }
    }
  }

  auto needs_exec = mlir::qsrir::NeedsExecutionOp::create(builder_, loc, builder_.getI1Type(), is_some_results);

  mlir::scf::IfOp::create(builder_, loc, needs_exec, [&](mlir::OpBuilder& b, mlir::Location scoped_loc) {
    auto name = get_reaction_name(current_node);
    auto& function_op = reactions_.at(name);
    mlir::FlatSymbolRefAttr symbolRef = mlir::FlatSymbolRefAttr::get(function_op.getContext(), function_op.getName());
    llvm::SmallVector<mlir::Type> result_types(function_op.getResultTypes().begin(),
                                               function_op.getResultTypes().end());

    // Load values from upstream containers.
    llvm::SmallVector<mlir::Value> loaded_values;
    for (auto* upstream_node : current_node.get_upstreams()) {
      if (upstream_node->get_type() != StaticScheduleNodeType::TASK)
        continue;
      auto it = container_info_.find({upstream_node, &current_node});
      if (it == container_info_.end())
        continue;
      auto& [sym, elem_ty] = it->second;
      auto sym_ref = mlir::FlatSymbolRefAttr::get(&context_, sym);
      auto option_type = mlir::qsrir::OptionType::get(&context_, elem_ty);
      auto load_op = mlir::qsrir::LoadOp::create(b, scoped_loc, option_type, sym_ref);
      loaded_values.push_back(load_op.getResult());
    }

    // Pad with qsrir.none for any function arguments that have no upstream container
    // (e.g. input ports when the reaction fires due to a timer rather than upstream data).
    for (std::size_t i = loaded_values.size(); i < function_op.getNumArguments(); ++i) {
      mlir::Type arg_type = function_op.getFunctionType().getInput(i);
      loaded_values.push_back(mlir::qsrir::NoneOp::create(b, scoped_loc, arg_type).getResult());
    }

    auto execute_result = mlir::qsrir::ExecuteOp::create(b, scoped_loc, result_types, symbolRef, loaded_values);

    // Store each output into the corresponding downstream container.
    auto output_it = execute_result.getOutputs().begin();
    for (auto* edge : llvm::make_range(current_node.begin(), current_node.end())) {
      if (output_it == execute_result.getOutputs().end())
        break;
      if (edge->get_type() != ReactionFiringEdgeType::DATA_DEP)
        continue;
      auto* downstream_node = &edge->getTargetNode();
      auto it = container_info_.find({&current_node, downstream_node});
      if (it == container_info_.end())
        continue;
      auto sym_ref = mlir::FlatSymbolRefAttr::get(&context_, it->second.first);
      mlir::qsrir::StoreOp::create(b, scoped_loc, sym_ref, *output_it);
      ++output_it;
    }

    mlir::scf::YieldOp::create(b, scoped_loc);
  });

  // Signal each cross-core downstream node that this node's output is ready.
  // Protocol: producer signals consumer (not consumer back to producer).
  // This ensures bootstrap works: Sender signals sp_1_0 → f1 can start on iter 0.
  //
  // One signal is emitted PER DOWNSTREAM (not per downstream core), because each
  // downstream issues exactly one await and the counter must match exactly.
  // Example: if Source has two downstreams on core0 (w0 and w2), it emits
  // sp_1_0 twice so each worker's await can consume one independently.
  for (auto* edge : llvm::make_range(current_node.begin(), current_node.end())) {
    if (edge->get_type() != ReactionFiringEdgeType::DATA_DEP)
      continue;
    auto* downstream_node = &edge->getTargetNode();
    if (downstream_node->get_type() != StaticScheduleNodeType::TASK)
      continue;
    auto downstream_core = downstream_node->get_core();
    if (downstream_core == reaction_core)
      continue;
    mlir::qsrir::SignalOp::create(builder_, loc, sync_sym(phase, reaction_core, downstream_core));
  }
}

auto QSRIREmitter::emit_sync_node(ReactionFiringNode& current_node, mlir::Value current_time) -> mlir::Value {
  mlir::Location loc = builder_.getUnknownLoc();
  assert(current_node.get_type() == StaticScheduleNodeType::SYNC);

  int logical_time_of_sync_node = current_node.get_logical_time().count();
  auto logical_time_const = mlir::arith::ConstantIntOp::create(
      builder_, loc, mlir::IntegerType::get(builder_.getContext(), 64), logical_time_of_sync_node);
  mlir::qsrir::DelayUntilOp::create(builder_, loc, current_time, logical_time_const.getResult());
  auto increment_logical_time =
      mlir::arith::AddIOp::create(builder_, loc, current_time, logical_time_const.getResult());

  return increment_logical_time.getResult();
}

void QSRIREmitter::emit_schedule_for_core(std::size_t current_core, EmitterPhase phase) {
  mlir::Location loc = builder_.getUnknownLoc();
  auto* ctx = builder_.getContext();
  auto i64_ty = mlir::IntegerType::get(ctx, 64);

  auto schedule_func_type = builder_.getFunctionType(/*inputs=*/{}, /*results=*/{});
  builder_.setInsertionPointToEnd(module_.getBody());
  auto func_name = phase_name(phase) + "_" + std::to_string(current_core);
  auto funcOp = mlir::func::FuncOp::create(builder_, loc, func_name, schedule_func_type);

  auto* entryBlock = funcOp.addEntryBlock();
  builder_.setInsertionPointToEnd(entryBlock);

  auto& rfg = get_rfg(phase);

  if (phase == EmitterPhase::PERIODIC) {
    // Determine the phase offset (start of first hyperperiod) and hyperperiod
    // duration from the sync nodes so we can correctly advance logical time
    // across while-loop iterations.
    int64_t phase_offset = 0, phase_end = 0;
    bool first_sync = true;
    for (auto& node : rfg.owned_nodes_) {
      if (node->get_type() != StaticScheduleNodeType::SYNC)
        continue;
      auto t = node->get_logical_time().count();
      if (first_sync || t < phase_offset)
        phase_offset = t;
      if (first_sync || t > phase_end)
        phase_end = t;
      first_sync = false;
    }
    const int64_t hyperperiod_ns = phase_end - phase_offset;

    // Declare __rflow_get_physical_start() -> i64 once at module scope.
    // It returns the absolute CLOCK_MONOTONIC ns captured in main() before threads start,
    // so all cores share the exact same base time.
    if (!module_.lookupSymbol("__rflow_get_physical_start")) {
      mlir::OpBuilder::InsertionGuard guard(builder_);
      builder_.setInsertionPointToStart(module_.getBody());
      auto fn_type = builder_.getFunctionType({}, mlir::TypeRange{i64_ty});
      auto fn = mlir::func::FuncOp::create(builder_, module_.getLoc(), "__rflow_get_physical_start", fn_type);
      fn.setPrivate();
    }
    // Read the physical start time at the beginning of the periodic function (once per core).
    auto phys_start = mlir::func::CallOp::create(builder_, loc, llvm::StringRef("__rflow_get_physical_start"),
                                                 mlir::TypeRange{i64_ty}, mlir::ValueRange{})
                          .getResult(0);
    // initial_base is absolute: physical_start_ns + phase_offset.
    // delay_until(initial_base, relative_ns) then means "sleep until absolute time
    // (physical_start + phase_offset + relative_ns)", which clock_nanosleep handles
    // correctly — if the target is already past it returns immediately.
    auto initial_base =
        mlir::arith::AddIOp::create(builder_, loc, phys_start,
                                    mlir::arith::ConstantIntOp::create(builder_, loc, i64_ty, phase_offset).getResult())
            .getResult();
    auto hyperperiod_val = mlir::arith::ConstantIntOp::create(builder_, loc, i64_ty, hyperperiod_ns).getResult();

    // scf.while (%base_time = phase_offset) : (i64) -> i64
    //   before: body + scf.condition(true) %next_base
    //   after:  scf.yield %base_time  (do-while forward)
    //
    // Use the generic ODS builder (no callbacks), then create the before/after
    // blocks explicitly. The callback-based overload would require passing a
    // local OpBuilder into emit_single_reaction which uses builder_ directly.
    auto while_op = mlir::scf::WhileOp::create(builder_, loc, mlir::TypeRange{i64_ty}, mlir::ValueRange{initial_base});
    // builder_ is still at end of entryBlock (the generic build does not create blocks)

    // --- Before block: create, add i64 arg, then emit body + condition ---
    // createBlock sets builder_ to the new block.
    builder_.createBlock(&while_op.getBefore(), while_op.getBefore().end(), mlir::TypeRange{i64_ty},
                         llvm::SmallVector<mlir::Location>{loc});
    mlir::Value base_time = while_op.getBefore().front().getArgument(0);

    for (auto it = rfg.topo_begin(current_core); it != rfg.topo_end(); ++it) {
      auto& node = *it;
      if (node.get_type() == StaticScheduleNodeType::TASK) {
        emit_single_reaction(node, phase);
      } else if (node.get_type() == StaticScheduleNodeType::SYNC) {
        // delay_until(base_time, relative_ns) waits until:
        //   start_time + base_time + relative_ns
        // which advances correctly across iterations as base_time grows.
        int64_t relative_ns = node.get_logical_time().count() - phase_offset;
        auto rel_val = mlir::arith::ConstantIntOp::create(builder_, loc, i64_ty, relative_ns).getResult();
        mlir::qsrir::DelayUntilOp::create(builder_, loc, base_time, rel_val);
      }
    }

    auto next_base = mlir::arith::AddIOp::create(builder_, loc, base_time, hyperperiod_val).getResult();
    auto always_true = mlir::arith::ConstantIntOp::create(builder_, loc, 1, 1).getResult();
    mlir::scf::ConditionOp::create(builder_, loc, always_true, mlir::ValueRange{next_base});

    // --- After block: create, add i64 arg, then forward back into before ---
    // createBlock sets builder_ to the new block.
    builder_.createBlock(&while_op.getAfter(), while_op.getAfter().end(), mlir::TypeRange{i64_ty},
                         llvm::SmallVector<mlir::Location>{loc});
    mlir::scf::YieldOp::create(builder_, loc, while_op.getAfter().front().getArguments());

    // Restore builder to the function body (after the while op).
    builder_.setInsertionPointToEnd(entryBlock);

  } else {
    // Startup and shutdown: linear, single-pass schedule.
    mlir::Value current_logical_time = mlir::arith::ConstantIntOp::create(builder_, loc, i64_ty, 0).getResult();

    for (auto it = rfg.topo_begin(current_core); it != rfg.topo_end(); ++it) {
      auto& node = *it;
      if (node.get_type() == StaticScheduleNodeType::TASK) {
        emit_single_reaction(node, phase);
      } else if (node.get_type() == StaticScheduleNodeType::SYNC) {
        current_logical_time = emit_sync_node(node, current_logical_time);
      }
    }
  }

  // Chain to the next phase: startup -> periodic -> shutdown.
  if (phase == EmitterPhase::STARTUP) {
    auto next_name = "periodic_" + std::to_string(current_core);
    mlir::func::CallOp::create(builder_, loc, llvm::StringRef(next_name), mlir::TypeRange{}, mlir::ValueRange{});
  } else if (phase == EmitterPhase::PERIODIC) {
    auto next_name = "shutdown_" + std::to_string(current_core);
    mlir::func::CallOp::create(builder_, loc, llvm::StringRef(next_name), mlir::TypeRange{}, mlir::ValueRange{});
  }

  mlir::func::ReturnOp::create(builder_, loc, mlir::ValueRange{});
}

void QSRIREmitter::emit_schedule() {
  emit_reactions();
  emit_sync_points();
  emit_container();

  for (std::size_t core = 0; core < number_of_cores_; ++core) {
    emit_schedule_for_core(core, EmitterPhase::STARTUP);
    emit_schedule_for_core(core, EmitterPhase::PERIODIC);
    emit_schedule_for_core(core, EmitterPhase::SHUTDOWN);
  }
}

auto QSRIREmitter::emit_qsrir() -> mlir::ModuleOp {
  emit_schedule();
  return module_;
}
