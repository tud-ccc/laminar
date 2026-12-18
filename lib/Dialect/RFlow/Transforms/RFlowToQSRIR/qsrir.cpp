//
// Created by tanneberger on 8/13/26.
//

#include "laminar/Dialect/QSRIR/IR/QSRIROps.h"
#include "laminar/Dialect/QSRIR/IR/QSRIRTypes.h"
#include "laminar/Dialect/QSRIR/Transforms/Passes.h"
#include "laminar/Dialect/RFlow/IR/RFlowTypes.h"
#include "laminar/Dialect/RFlow/Transforms/RFlowToQSRIR/qsrir.hpp"
#include "laminar/Analysis/elements/state.hpp"
#include "laminar/Analysis/elements/timer.hpp"

#include <mlir/InitAllDialects.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/LLVMIR/LLVMDialect.h>
#include <mlir/Dialect/MemRef/IR/MemRefOps.h.inc>
#include <mlir/Dialect/SCF/IR/SCF.h>

// The alloc function of a reactor type takes the initial value of each passed
// field (see stateFields) and returns the struct.
static auto alloc_function_type(mlir::OpBuilder& builder, mlir::rflow::ReactorOp reactor_op, mlir::Type ptr_ty)
    -> mlir::FunctionType {
  llvm::SmallVector<mlir::Type> inputs;
  for (auto& field : mlir::rflow::analysis::stateFields(reactor_op))
    if (field.passed)
      inputs.push_back(field.type);
  return builder.getFunctionType(inputs, {ptr_ty});
}

auto QSRIREmitter::phase_name(EmitterPhase phase) -> std::string {
  switch (phase) {
  case EmitterPhase::INIT:
    return "init";
  case EmitterPhase::STARTUP:
    return "startup";
  case EmitterPhase::PERIODIC:
    return "periodic";
  case EmitterPhase::SHUTDOWN:
    return "shutdown";
  }
  llvm_unreachable("unknown EmitterPhase");
}

auto QSRIREmitter::get_rfg(EmitterPhase phase) const -> ReactionFiringGraph& {
  switch (phase) {
  case EmitterPhase::INIT:
    return init_rfg_;
  case EmitterPhase::STARTUP:
    return startup_rfg_;
  case EmitterPhase::PERIODIC:
    return periodic_rfg_;
  case EmitterPhase::SHUTDOWN:
    return shutdown_rfg_;
  }
  llvm_unreachable("unknown EmitterPhase");
}

void QSRIREmitter::emit_declarations() {
  mlir::Location loc = builder_.getUnknownLoc();
  auto* ctx = builder_.getContext();
  auto ptr_ty = mlir::LLVM::LLVMPointerType::get(ctx);
  auto i1_ty = mlir::IntegerType::get(ctx, 1);
  auto option_i1_ty = mlir::qsrir::OptionType::get(ctx, i1_ty);

  // This block emits all necessary declarations for all initialization and reaction bodies for all phases
  for (EmitterPhase phase : {EmitterPhase::STARTUP, EmitterPhase::PERIODIC, EmitterPhase::SHUTDOWN}) {
    for (auto& node : get_rfg(phase).owned_nodes_) {
      if (node->get_type() != RFGNodeType::FIRING)
        continue;

      auto& [reaction_op, reactor_instance] = node->get_reaction();

      // Declare a per-instance state container (unique symbol) and the per-type
      // alloc function (shared across all instances of the same reactor type).
      auto type_name = reactor_instance.current_reactor().getSymName().str();
      auto state_sym = "Reactor_" + reactor_instance.instance_path() + "state";
      if (self_globals_.insert(state_sym).second) {
        mlir::OpBuilder::InsertionGuard guard(builder_);
        builder_.setInsertionPointToStart(module_.getBody());
        mlir::qsrir::ContainerOp::create(builder_, loc, mlir::StringAttr::get(ctx, state_sym),
                                         mlir::TypeAttr::get(ptr_ty));
        // External C function that allocates and returns the reactor state struct pointer.
        auto alloc_sym = "Reactor_" + type_name + "_alloc";
        if (!module_.lookupSymbol(alloc_sym)) {
          auto fn = mlir::func::FuncOp::create(
              builder_, loc, alloc_sym, alloc_function_type(builder_, reactor_instance.current_reactor(), ptr_ty));
          fn.setPrivate();
        }
      }

      auto name = get_reaction_name(*node);
      if (reactions_.contains(name))
        continue;

      // Reaction Body Signature
      // Calling convention:
      //   param 0:   self             (!llvm.ptr  — from state container)
      //   params 1..K: sources        (InputType -> !qsrir.option<T>;
      //                                Timer/Startup/Shutdown -> !qsrir.option<i1>)
      //   params K+1..M: effects      (!llvm.ptr — pre-allocated out-buffer)
      //   params M+1..N: observers    (same rules as sources)
      //   return: void
      llvm::SmallVector<mlir::Type> param_types;
      param_types.push_back(ptr_ty);

      // Put all sources into the param_types list
      for (mlir::Type ty : reaction_op.getSourcetypes().getTypes()) {
        if (auto input_ty = mlir::dyn_cast<mlir::rflow::InputType>(ty))
          param_types.push_back(mlir::qsrir::OptionType::get(ctx, input_ty.getElementType()));
        else if (auto output_ty = mlir::dyn_cast<mlir::rflow::OutputType>(ty))
          param_types.push_back(mlir::qsrir::OptionType::get(ctx, output_ty.getElementType()));
        else if (mlir::isa<mlir::rflow::TimerType, mlir::rflow::StartupType, mlir::rflow::ShutdownType>(ty))
          param_types.push_back(option_i1_ty);
      }

      // Put all effects into the param_types list.
      // Each effect gets a preceding i1* present-flag pointer followed by the T* value pointer.
      for (mlir::Type ty : reaction_op.getEffecttypes().getTypes()) {
        if (mlir::isa<mlir::rflow::OutputType, mlir::rflow::InputType>(ty)) {
          param_types.push_back(ptr_ty); // bool* _name_present
          param_types.push_back(ptr_ty); // T*    name
        }
      }

      // Put all observers into the param_types list
      for (mlir::Type ty : reaction_op.getObservertypes().getTypes()) {
        if (auto input_ty = mlir::dyn_cast<mlir::rflow::InputType>(ty))
          param_types.push_back(mlir::qsrir::OptionType::get(ctx, input_ty.getElementType()));
        else if (auto output_ty = mlir::dyn_cast<mlir::rflow::OutputType>(ty))
          param_types.push_back(mlir::qsrir::OptionType::get(ctx, output_ty.getElementType()));
        else if (mlir::isa<mlir::rflow::TimerType, mlir::rflow::StartupType, mlir::rflow::ShutdownType>(ty))
          param_types.push_back(option_i1_ty);
      }

      // Create function signature
      builder_.setInsertionPointToEnd(module_.getBody());
      auto funcOp = mlir::func::FuncOp::create(builder_, loc, name, builder_.getFunctionType(param_types, {}));
      funcOp.setPrivate();
      reactions_[name] = funcOp;
    }
  }
}

void QSRIREmitter::emit_sync_points() {
  mlir::Location loc = builder_.getUnknownLoc();
  builder_.setInsertionPointToEnd(module_.getBody());
  auto* ctx = builder_.getContext();

  // in the future we can move it to a model, where it per reactor instance, that every instance has a sync-point
  // signaling that the initialization is finished and reaction of that reactor instance can be executed
  for (std::size_t core = 1; core < number_of_cores_; ++core) {
    std::string sym = "sp_init_done_" + std::to_string(core);
    mlir::qsrir::SyncPointOp::create(builder_, loc, mlir::StringAttr::get(ctx, sym));
  }

  std::size_t edge_counter = 0;
  for (EmitterPhase phase : {EmitterPhase::STARTUP, EmitterPhase::PERIODIC, EmitterPhase::SHUTDOWN}) {
    auto& rfg = get_rfg(phase);
    for (auto& edge : rfg.owned_edges_) {
      if (edge->get_type() != ReactionFiringEdgeType::DATA_DEP &&
          edge->get_type() != ReactionFiringEdgeType::ORDERING_DEP)
        continue;
      auto* src_node = edge->get_source();
      auto* dst_node = &edge->getTargetNode();
      if (src_node->get_type() != RFGNodeType::FIRING || dst_node->get_type() != RFGNodeType::FIRING)
        continue;
      if (src_node->get_core() == dst_node->get_core())
        continue;
      std::string sym = "sp_" + phase_name(phase) + "_e" + std::to_string(edge_counter++);
      mlir::qsrir::SyncPointOp::create(builder_, loc, mlir::StringAttr::get(ctx, sym));
      edge_sync_names_[{phase, edge.get()}] = sym;
    }
  }

  // Backward sync points: one per cross-core loop-back pair (last_reaction signals, first_reaction awaits).
  // last_reaction(iter N) must complete before first_reaction(iter N+1) reads shared reactor state.
  // Seeded to 1 during INIT so the first periodic iteration is not blocked.
  for (auto& [last_node, first_node] : periodic_rfg_.loop_back_edges_) {
    if (last_node->get_core() == first_node->get_core())
      continue;
    std::string sym = "sp_periodic_e" + std::to_string(edge_counter++) + std::string(mlir::qsrir::kBackwardSyncSuffix);
    mlir::qsrir::SyncPointOp::create(builder_, loc, mlir::StringAttr::get(ctx, sym));
    backward_sync_names_[last_node] = sym;
  }
}

auto QSRIREmitter::edge_sync_sym(EmitterPhase phase, ReactionFiringEdge* edge) const -> mlir::FlatSymbolRefAttr {
  auto* ctx = builder_.getContext();
  const auto& sym = edge_sync_names_.at({phase, edge});
  return mlir::FlatSymbolRefAttr::get(ctx, sym);
}

void QSRIREmitter::emit_container() {
  mlir::Location loc = builder_.getUnknownLoc();
  builder_.setInsertionPointToEnd(module_.getBody());
  auto* ctx = builder_.getContext();

  // (downstream_node, port_index) → (sym, type): deduplicate containers for
  // multiple upstream reactions writing to the same port.
  std::map<std::pair<ReactionFiringNode*, std::size_t>, std::pair<std::string, mlir::Type>> port_to_container;

  for (EmitterPhase phase : {EmitterPhase::STARTUP, EmitterPhase::PERIODIC, EmitterPhase::SHUTDOWN}) {
    for (auto& edge : get_rfg(phase).owned_edges_) {
      if (edge->get_type() != ReactionFiringEdgeType::DATA_DEP)
        continue;
      mlir::Type element_type = edge->get_mlir_type();
      ReactionFiringNode* upstream_node = edge->get_source();
      ReactionFiringNode* downstream_node = &edge->getTargetNode();
      auto port_idx_opt = edge->get_downstream_port_index();

      if (port_idx_opt) {
        auto port_key = std::make_pair(downstream_node, *port_idx_opt);
        auto [it, inserted] = port_to_container.try_emplace(port_key);
        if (inserted) {
          std::string sym = "c" + std::to_string(container_counter_++);
          mlir::qsrir::ContainerOp::create(builder_, loc, mlir::StringAttr::get(ctx, sym),
                                           mlir::TypeAttr::get(element_type));
          it->second = {sym, element_type};
        }
        container_info_[{upstream_node, downstream_node}] = it->second;
      } else {
        std::string sym = "c" + std::to_string(container_counter_++);
        mlir::qsrir::ContainerOp::create(builder_, loc, mlir::StringAttr::get(ctx, sym),
                                         mlir::TypeAttr::get(element_type));
        container_info_[{upstream_node, downstream_node}] = {sym, element_type};
      }
    }
  }
}

void QSRIREmitter::emit_reaction_firing(ReactionFiringNode& current_node, EmitterPhase phase) {
  mlir::Location loc = builder_.getUnknownLoc();

  assert(current_node.get_type() == RFGNodeType::FIRING);
  auto reaction_core = current_node.get_core();

  // Wait on cross-core upstream tasks before executing.
  // Each cross-core DATA_DEP or ORDERING_DEP edge has its own dedicated sync
  // point, so each await is satisfied only by the specific producer this node
  // depends on — not by any other reaction that happens to be on the same core.
  // SYNC_DEP upstreams carry no signal and are skipped.
  for (auto* upstream_node : current_node.get_upstreams()) {
    if (upstream_node->get_type() != RFGNodeType::FIRING)
      continue;
    if (upstream_node->get_core() == reaction_core)
      continue;
    for (auto* edge : llvm::make_range(upstream_node->begin(), upstream_node->end())) {
      if (&edge->getTargetNode() != &current_node)
        continue;
      auto it = edge_sync_names_.find({phase, edge});
      if (it == edge_sync_names_.end())
        continue;
      mlir::qsrir::AwaitOp::create(builder_, loc, mlir::FlatSymbolRefAttr::get(builder_.getContext(), it->second));
    }
  }

  // Check each upstream container for a value and collect the i1 results.
  // Deduplicate: multiple upstreams sharing a container (same source port) emit
  // only one IsSome check.
  llvm::SmallVector<mlir::Value> is_some_results;
  std::set<std::string> seen_is_some_syms;
  for (auto* upstream_node : current_node.get_upstreams()) {
    if (upstream_node->get_type() != RFGNodeType::FIRING)
      continue;
    auto it = container_info_.find({upstream_node, &current_node});
    if (it == container_info_.end())
      continue;
    const auto& sym = it->second.first;
    if (!seen_is_some_syms.insert(sym).second)
      continue;
    auto sym_ref = mlir::FlatSymbolRefAttr::get(&context_, sym);
    auto is_some = mlir::qsrir::IsSomeOp::create(builder_, loc, builder_.getI1Type(), sym_ref);
    is_some_results.push_back(is_some->getResult(0));
  }

  // Check if the reaction needs execution based on its non-port triggers.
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

        if (mlir::rflow::analysis::timerFiresAt(current_logical_time, offset, period)) {
          auto true_constant = mlir::arith::ConstantIntOp::create(builder_, loc, 1, 1);
          is_some_results.push_back(true_constant->getResult(0));
        }
      }
    } else if (mlir::isa<mlir::rflow::StartupType>(src_type) && phase == EmitterPhase::STARTUP) {
      // startup trigger fires unconditionally in the STARTUP phase.
      auto true_constant = mlir::arith::ConstantIntOp::create(builder_, loc, 1, 1);
      is_some_results.push_back(true_constant->getResult(0));
    } else if (mlir::isa<mlir::rflow::ShutdownType>(src_type) && phase == EmitterPhase::SHUTDOWN) {
      // shutdown trigger fires unconditionally in the SHUTDOWN phase.
      auto true_constant = mlir::arith::ConstantIntOp::create(builder_, loc, 1, 1);
      is_some_results.push_back(true_constant->getResult(0));
    }
  }

  auto needs_exec = mlir::qsrir::NeedsExecutionOp::create(builder_, loc, builder_.getI1Type(), is_some_results);

  // Hoist output buffer allocas to the enclosing function entry block so they
  // are not re-created on every loop iteration (1 ns timers overflow the stack).
  // Each effect gets a value buffer alloca AND a present-flag (i1) alloca.
  llvm::SmallVector<mlir::Value> output_bufs;
  llvm::SmallVector<mlir::Value> output_flags;
  {
    auto* ctx = &context_;
    auto ptr_ty = mlir::LLVM::LLVMPointerType::get(ctx);
    auto i64_ty = mlir::IntegerType::get(ctx, 64);
    auto i1_ty = mlir::IntegerType::get(ctx, 1);
    auto& [r_op, r_inst] = current_node.get_reaction();

    mlir::Block* fn_entry = nullptr;
    for (mlir::Operation* p = builder_.getBlock()->getParentOp(); p; p = p->getParentOp()) {
      if (auto fn = mlir::dyn_cast<mlir::func::FuncOp>(p)) {
        if (!fn.getBody().empty())
          fn_entry = &fn.getBody().front();
        break;
      }
    }
    mlir::OpBuilder::InsertionGuard guard(builder_);
    if (fn_entry && !fn_entry->empty())
      builder_.setInsertionPoint(&fn_entry->front());

    for (auto [eff_attr, eff_val] : llvm::zip(r_op.getEffects(), r_op.getEffecttypes())) {
      mlir::Type elem_ty;
      if (auto out_ty = mlir::dyn_cast<mlir::rflow::OutputType>(eff_val.getType()))
        elem_ty = out_ty.getElementType();
      else if (auto in_ty = mlir::dyn_cast<mlir::rflow::InputType>(eff_val.getType()))
        elem_ty = in_ty.getElementType();
      if (elem_ty) {
        auto one = mlir::LLVM::ConstantOp::create(builder_, loc, i64_ty, (int64_t)1);
        auto buf = mlir::LLVM::AllocaOp::create(builder_, loc, ptr_ty, elem_ty, one.getResult());
        output_bufs.push_back(buf.getResult());
        auto flag = mlir::LLVM::AllocaOp::create(builder_, loc, ptr_ty, i1_ty, one.getResult());
        output_flags.push_back(flag.getResult());
      }
    }
  }

  mlir::scf::IfOp::create(builder_, loc, needs_exec, [&](mlir::OpBuilder& b, mlir::Location scoped_loc) {
    auto name = get_reaction_name(current_node);
    auto& function_op = reactions_.at(name);
    mlir::FlatSymbolRefAttr symbolRef = mlir::FlatSymbolRefAttr::get(function_op.getContext(), function_op.getName());

    auto* ctx = &context_;
    auto ptr_ty = mlir::LLVM::LLVMPointerType::get(ctx);
    auto i1_ty = mlir::IntegerType::get(ctx, 1);
    auto& [r_op, r_inst] = current_node.get_reaction();

    // Reset all output present-flags to 0 before the reaction executes so
    // only ports explicitly set via lf_set are forwarded to containers.
    for (auto flag_ptr : output_flags) {
      auto zero = mlir::arith::ConstantIntOp::create(b, scoped_loc, 0, 1);
      mlir::LLVM::StoreOp::create(b, scoped_loc, zero.getResult(), flag_ptr);
    }

    llvm::SmallVector<mlir::Value> call_args;

    // Arg 0: self — load option from per-instance state container, then unwrap to raw !llvm.ptr.
    // The state is always initialised in the init phase so the unwrap is safe.
    auto state_sym = "Reactor_" + r_inst.instance_path() + "state";
    auto state_sym_ref = mlir::FlatSymbolRefAttr::get(ctx, state_sym);
    auto option_ptr_ty = mlir::qsrir::OptionType::get(ctx, ptr_ty);
    auto self_opt = mlir::qsrir::LoadOp::create(b, scoped_loc, option_ptr_ty, state_sym_ref).getResult();
    auto self_val = mlir::qsrir::UnwrapOp::create(b, scoped_loc, ptr_ty, self_opt).getResult();
    call_args.push_back(self_val);

    // Load upstream input containers in order (matched to InputType sources below).
    // After reading, immediately clear to absent so stale values don't persist
    // into the next hyperperiod iteration if the upstream reaction is skipped.
    // Deduplicate: multiple upstreams sharing a container emit only one load.
    llvm::SmallVector<mlir::Value> input_loads;
    std::set<std::string> seen_load_syms;
    for (auto* upstream_node : current_node.get_upstreams()) {
      if (upstream_node->get_type() != RFGNodeType::FIRING)
        continue;
      auto it = container_info_.find({upstream_node, &current_node});
      if (it == container_info_.end())
        continue;
      auto& [sym, elem_ty] = it->second;
      if (!seen_load_syms.insert(sym).second)
        continue;
      auto sym_ref = mlir::FlatSymbolRefAttr::get(ctx, sym);
      auto option_type = mlir::qsrir::OptionType::get(ctx, elem_ty);
      input_loads.push_back(mlir::qsrir::LoadOp::create(b, scoped_loc, option_type, sym_ref).getResult());
      auto null_ptr = mlir::LLVM::ZeroOp::create(b, scoped_loc, ptr_ty);
      mlir::qsrir::StoreOp::create(b, scoped_loc, sym_ref, null_ptr.getResult());
    }

    // Emit qsrir.some(1:i1) for a firing trigger, qsrir.none for a non-firing one.
    auto emit_trigger = [&](bool fires) -> mlir::Value {
      auto opt_i1_ty = mlir::qsrir::OptionType::get(ctx, i1_ty);
      if (fires) {
        auto one = mlir::arith::ConstantIntOp::create(b, scoped_loc, 1, 1);
        return mlir::qsrir::SomeOp::create(b, scoped_loc, opt_i1_ty, one.getResult()).getResult();
      }
      return mlir::qsrir::NoneOp::create(b, scoped_loc, opt_i1_ty).getResult();
    };

    // input_idx, tracks how many real upstream data-sources (values loaded from container there are)
    int input_idx = 0;

    // here a lambda function is declared, that pupulates the call_args, list which tracks the arguments to the reaction
    // body, and is translated into a list of arguments.
    auto emit_source_arg = [&](mlir::Type src_type, mlir::Value src_val) {
      if (auto timer_op = (mlir::isa<mlir::rflow::TimerType>(src_type)
                               ? llvm::dyn_cast_or_null<mlir::rflow::TimerOp>(src_val.getDefiningOp())
                               : nullptr)) {
        const auto period = mlir::rflow::analysis::resolveTimerOperand(timer_op.getPeriod(), r_inst);
        const auto offset = mlir::rflow::analysis::resolveTimerOperand(timer_op.getOffset(), r_inst);
        auto current_logical_time = static_cast<long long>(current_node.get_logical_time().count());
        bool fires = mlir::rflow::analysis::timerFiresAt(current_logical_time, offset, period);
        call_args.push_back(emit_trigger(fires));
      } else if (mlir::isa<mlir::rflow::StartupType>(src_type)) {
        call_args.push_back(emit_trigger(phase == EmitterPhase::STARTUP));
      } else if (mlir::isa<mlir::rflow::ShutdownType>(src_type)) {
        call_args.push_back(emit_trigger(phase == EmitterPhase::SHUTDOWN));
      } else if (auto input_ty = mlir::dyn_cast<mlir::rflow::InputType>(src_type)) {
        if (input_idx < (int)input_loads.size()) {
          call_args.push_back(input_loads[input_idx++]);
        } else {
          auto option_type = mlir::qsrir::OptionType::get(ctx, input_ty.getElementType());
          call_args.push_back(mlir::qsrir::NoneOp::create(b, scoped_loc, option_type).getResult());
        }
      } else if (auto output_ty = mlir::dyn_cast<mlir::rflow::OutputType>(src_type)) {
        if (input_idx < (int)input_loads.size()) {
          call_args.push_back(input_loads[input_idx++]);
        } else {
          auto option_type = mlir::qsrir::OptionType::get(ctx, output_ty.getElementType());
          call_args.push_back(mlir::qsrir::NoneOp::create(b, scoped_loc, option_type).getResult());
        }
      }
    };

    for (auto [src_attr, src_val] : llvm::zip(r_op.getSources(), r_op.getSourcetypes())) {
      emit_source_arg(src_val.getType(), src_val);
    }

    // Args K+1..M: effects — interleave present-flag pointer then value pointer.
    // Matches the C signature: "bool* _name_present, T* name" per effect.
    for (auto [flag, buf] : llvm::zip(output_flags, output_bufs)) {
      call_args.push_back(flag);
      call_args.push_back(buf);
    }

    // Args M+1..N: observers
    for (auto [obs_attr, obs_val] : llvm::zip(r_op.getObservers(), r_op.getObservertypes())) {
      emit_source_arg(obs_val.getType(), obs_val);
    }

    // Execute — void return.
    mlir::qsrir::ExecuteOp::create(b, scoped_loc, mlir::TypeRange{}, symbolRef, call_args);

    // Store each output to its downstream container — but only if lf_set was
    // called (flag == 1).  Uses upstream_port_index on each edge to select the
    // correct flag/buf for the effect, independent of edge iteration order.
    for (auto* edge : llvm::make_range(current_node.begin(), current_node.end())) {
      if (edge->get_type() != ReactionFiringEdgeType::DATA_DEP)
        continue;
      auto upstream_idx_opt = edge->get_upstream_port_index();
      if (!upstream_idx_opt || *upstream_idx_opt >= output_bufs.size())
        continue;
      std::size_t effect_idx = *upstream_idx_opt;
      auto* downstream_node = &edge->getTargetNode();
      auto it = container_info_.find({&current_node, downstream_node});
      if (it == container_info_.end())
        continue;
      auto sym_ref = mlir::FlatSymbolRefAttr::get(ctx, it->second.first);
      // Load the present flag for this effect; pass buffer pointer only when set.
      auto flag_val = mlir::LLVM::LoadOp::create(b, scoped_loc, i1_ty, output_flags[effect_idx]);
      auto null_ptr = mlir::LLVM::ZeroOp::create(b, scoped_loc, ptr_ty);
      auto ptr_to_store = mlir::arith::SelectOp::create(b, scoped_loc, flag_val.getResult(), output_bufs[effect_idx],
                                                        null_ptr.getResult());
      mlir::qsrir::StoreOp::create(b, scoped_loc, sym_ref, ptr_to_store.getResult());
    }

    mlir::scf::YieldOp::create(b, scoped_loc);
  });

  // Signal each cross-core downstream that this node's output is ready.
  // Each outbound cross-core DATA_DEP or ORDERING_DEP edge has its own sync
  // point, so the downstream's await is satisfied only by this specific producer.
  for (auto* edge : llvm::make_range(current_node.begin(), current_node.end())) {
    if (edge->get_type() != ReactionFiringEdgeType::DATA_DEP &&
        edge->get_type() != ReactionFiringEdgeType::ORDERING_DEP)
      continue;
    auto* downstream_node = &edge->getTargetNode();
    if (downstream_node->get_type() != RFGNodeType::FIRING)
      continue;
    if (downstream_node->get_core() == reaction_core)
      continue;
    auto it = edge_sync_names_.find({phase, edge});
    if (it == edge_sync_names_.end())
      continue;
    mlir::qsrir::SignalOp::create(builder_, loc, mlir::FlatSymbolRefAttr::get(builder_.getContext(), it->second));
  }

  // If this node is the last_reaction of a cross-core loop-back pair, signal the backward sync.
  auto back_it = backward_sync_names_.find(&current_node);
  if (back_it != backward_sync_names_.end())
    mlir::qsrir::SignalOp::create(builder_, loc, mlir::FlatSymbolRefAttr::get(builder_.getContext(), back_it->second));
}

auto QSRIREmitter::emit_sync_node(ReactionFiringNode& current_node, mlir::Value base_time, int64_t logical_time_offset)
    -> mlir::Value {
  mlir::Location loc = builder_.getUnknownLoc();
  assert(current_node.get_type() == RFGNodeType::SYNC);

  int64_t relative_ns = current_node.get_logical_time().count() - logical_time_offset;
  auto relative_ns_val =
      mlir::arith::ConstantIntOp::create(builder_, loc, mlir::IntegerType::get(builder_.getContext(), 64), relative_ns);
  mlir::qsrir::DelayUntilOp::create(builder_, loc, base_time, relative_ns_val.getResult());
  auto next_time = mlir::arith::AddIOp::create(builder_, loc, base_time, relative_ns_val.getResult());

  return next_time.getResult();
}
auto QSRIREmitter::emit_init_node(ReactionFiringNode& current_node) -> mlir::Value {
  auto* ctx = builder_.getContext();
  auto ptr_ty = mlir::LLVM::LLVMPointerType::get(ctx);
  mlir::Location loc = builder_.getUnknownLoc();

  auto& reactor_instance = current_node.get_reactor_instance();
  auto type_name = reactor_instance.current_reactor().getSymName().str();
  auto state_sym = "Reactor_" + reactor_instance.instance_path() + "state";
  auto alloc_sym = "Reactor_" + type_name + "_alloc";

  // Ensure the per-instance state container and per-type alloc declaration exist.
  if (self_globals_.insert(state_sym).second) {
    mlir::OpBuilder::InsertionGuard guard(builder_);
    builder_.setInsertionPointToStart(module_.getBody());
    mlir::qsrir::ContainerOp::create(builder_, loc, mlir::StringAttr::get(ctx, state_sym), mlir::TypeAttr::get(ptr_ty));
    if (!module_.lookupSymbol(alloc_sym)) {
      auto fn = mlir::func::FuncOp::create(builder_, loc, alloc_sym,
                                           alloc_function_type(builder_, reactor_instance.current_reactor(), ptr_ty));
      fn.setPrivate();
    }
  }

  // The initial value of each passed field, as this instance gives it.
  llvm::SmallVector<mlir::Value> init_values;
  for (auto& field : mlir::rflow::analysis::stateFields(reactor_instance.current_reactor())) {
    if (!field.passed)
      continue;
    auto value = mlir::rflow::analysis::resolveConstant(field.init, reactor_instance);
    if (!value || value->getType() != field.type) {
      mlir::emitWarning(field.init.getLoc())
          << "initial value of '" << field.name << "' in " << reactor_instance.to_string()
          << " is not a compile-time constant; it starts at zero";
      value = mlir::cast<mlir::TypedAttr>(builder_.getZeroAttr(field.type));
    }
    init_values.push_back(mlir::arith::ConstantOp::create(builder_, loc, *value).getResult());
  }

  auto opt_ptr_ty = mlir::qsrir::OptionType::get(ctx, ptr_ty);
  auto state_ptr =
      mlir::func::CallOp::create(builder_, loc, alloc_sym, mlir::TypeRange{ptr_ty}, init_values).getResult(0);
  auto some_val = mlir::qsrir::SomeOp::create(builder_, loc, opt_ptr_ty, state_ptr);
  mlir::qsrir::StoreOp::create(builder_, loc, mlir::FlatSymbolRefAttr::get(ctx, state_sym), some_val.getResult());
  return some_val.getResult();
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
      if (node->get_type() != RFGNodeType::SYNC)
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

    // At the start of each iteration, await the backward sync for any loop-back pair whose
    // first_reaction is on this core. Prevents first_reaction(iter N+1) from reading shared
    // reactor state before last_reaction(iter N) has finished writing it.
    for (auto& [last_node, first_node] : rfg.loop_back_edges_) {
      if (first_node->get_core() != static_cast<int>(current_core))
        continue;
      auto it = backward_sync_names_.find(last_node);
      if (it == backward_sync_names_.end())
        continue;
      mlir::qsrir::AwaitOp::create(builder_, loc, mlir::FlatSymbolRefAttr::get(ctx, it->second));
    }

    for (auto it = rfg.topo_begin(current_core); it != rfg.topo_end(); ++it) {
      auto& node = *it;
      if (node.get_type() == RFGNodeType::FIRING) {
        emit_reaction_firing(node, phase);
      } else if (node.get_type() == RFGNodeType::SYNC) {
        emit_sync_node(node, base_time, phase_offset);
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
    // Init, startup and shutdown: linear, single-pass schedule.
    mlir::Value current_logical_time = mlir::arith::ConstantIntOp::create(builder_, loc, i64_ty, 0).getResult();

    // Non-0 cores must wait for core 0 to finish all init allocations before
    // any startup reaction touches the shared state containers.
    if (phase == EmitterPhase::STARTUP && current_core != 0) {
      auto sym = mlir::FlatSymbolRefAttr::get(ctx, "sp_init_done_" + std::to_string(current_core));
      mlir::qsrir::AwaitOp::create(builder_, loc, sym);
    }

    for (auto it = rfg.topo_begin(current_core); it != rfg.topo_end(); ++it) {
      auto& node = *it;
      if (node.get_type() == RFGNodeType::FIRING) {
        emit_reaction_firing(node, phase);
      } else if (node.get_type() == RFGNodeType::SYNC) {
        current_logical_time = emit_sync_node(node, current_logical_time);
      } else if (node.get_type() == RFGNodeType::INIT) {
        // Init nodes have no core and reach every core's schedule; allocating
        // on each core would give every core its own copy of the state, and
        // the last store would win. Only core 0 allocates.
        if (current_core == 0)
          emit_init_node(node);
      }
    }

    // Core 0 signals all non-0 cores once its init allocations are complete.
    if (phase == EmitterPhase::INIT && current_core == 0) {
      for (std::size_t c = 1; c < number_of_cores_; ++c) {
        auto sym = mlir::FlatSymbolRefAttr::get(ctx, "sp_init_done_" + std::to_string(c));
        mlir::qsrir::SignalOp::create(builder_, loc, sym);
      }
      // Seed backward periodic sync points with 1 so the first loop iteration of
      // reaction1 doesn't stall waiting for a previous reaction2 that never ran.
      for (auto& [key, sym] : backward_sync_names_) {
        mlir::qsrir::SignalOp::create(builder_, loc, mlir::FlatSymbolRefAttr::get(ctx, sym));
      }
    }
  }

  // Chain to the next phase: startup -> periodic -> shutdown.
  if (phase == EmitterPhase::INIT) {
    auto next_name = "startup_" + std::to_string(current_core);
    mlir::func::CallOp::create(builder_, loc, llvm::StringRef(next_name), mlir::TypeRange{}, mlir::ValueRange{});
  } else if (phase == EmitterPhase::STARTUP) {
    auto next_name = "periodic_" + std::to_string(current_core);
    mlir::func::CallOp::create(builder_, loc, llvm::StringRef(next_name), mlir::TypeRange{}, mlir::ValueRange{});
  } else if (phase == EmitterPhase::PERIODIC) {
    auto next_name = "shutdown_" + std::to_string(current_core);
    mlir::func::CallOp::create(builder_, loc, llvm::StringRef(next_name), mlir::TypeRange{}, mlir::ValueRange{});
  }

  mlir::func::ReturnOp::create(builder_, loc, mlir::ValueRange{});
}

void QSRIREmitter::emit_schedule() {
  emit_declarations();
  emit_sync_points();
  emit_container();

  for (std::size_t core = 0; core < number_of_cores_; ++core) {
    emit_schedule_for_core(core, EmitterPhase::INIT);
    emit_schedule_for_core(core, EmitterPhase::STARTUP);
    emit_schedule_for_core(core, EmitterPhase::PERIODIC);
    emit_schedule_for_core(core, EmitterPhase::SHUTDOWN);
  }
}

auto QSRIREmitter::emit_qsrir() -> mlir::ModuleOp {
  emit_schedule();
  return module_;
}
