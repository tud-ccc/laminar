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
#include <mlir/Dialect/LLVMIR/LLVMDialect.h>
#include <mlir/Dialect/MemRef/IR/MemRefOps.h.inc>
#include <mlir/Dialect/SCF/IR/SCF.h>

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

      // Declare the state container and alloc function for this reactor type (once).
      auto type_name = reactor_instance.current_reactor().getSymName().str();
      auto state_sym = "Reactor_" + type_name + "_state";
      if (self_globals_.insert(state_sym).second) {
        mlir::OpBuilder::InsertionGuard guard(builder_);
        builder_.setInsertionPointToStart(module_.getBody());
        mlir::qsrir::ContainerOp::create(builder_, loc, mlir::StringAttr::get(ctx, state_sym),
                                         mlir::TypeAttr::get(ptr_ty));
        // External C function that allocates and returns the reactor state struct pointer.
        auto alloc_sym = "Reactor_" + type_name + "_alloc";
        if (!module_.lookupSymbol(alloc_sym)) {
          auto fn = mlir::func::FuncOp::create(builder_, loc, alloc_sym, builder_.getFunctionType({}, {ptr_ty}));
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

void QSRIREmitter::emit_reaction_firing(ReactionFiringNode& current_node, EmitterPhase phase) {
  mlir::Location loc = builder_.getUnknownLoc();

  assert(current_node.get_type() == RFGNodeType::FIRING);
  auto reaction_core = current_node.get_core();

  // Wait on cross-core upstream tasks before executing.
  // Emit one await per DATA_DEP upstream (those have a container and a matching
  // signal from the producer).  Also emit one await per cross-core ORDERING_DEP
  // upstream: the predecessor reaction always signals unconditionally (outside
  // its scf.if), so this enforces intra-reactor ordering across cores even when
  // neither reaction has data to exchange at the current logical time.
  // SYNC_DEP upstreams are intentionally skipped — they carry no signal.
  auto& [dbg_await_reaction_op, dbg_await_ri] = current_node.get_reaction();
  llvm::errs() << "[AWAIT_LOOP] node=" << dbg_await_ri.to_string("_") << dbg_await_reaction_op.getSymName()->str()
               << " core=" << reaction_core << " phase=" << phase_name(phase) << "\n";
  for (auto* upstream_node : current_node.get_upstreams()) {
    if (upstream_node->get_type() != RFGNodeType::FIRING)
      continue;
    auto upstream_core = upstream_node->get_core();
    auto& [up_reaction_op, up_ri] = upstream_node->get_reaction();
    llvm::errs() << "  upstream=" << up_ri.to_string("_") << up_reaction_op.getSymName()->str()
                 << " upstream_core=" << upstream_core << " same_core=" << (upstream_core == reaction_core) << "\n";
    if (upstream_core == reaction_core)
      continue;
    bool has_container = container_info_.find({upstream_node, &current_node}) != container_info_.end();
    if (has_container) {
      llvm::errs() << "    -> AWAIT (DATA_DEP container) sp_" << phase_name(phase) << "_" << upstream_core << "_" << reaction_core << "\n";
      mlir::qsrir::AwaitOp::create(builder_, loc, sync_sym(phase, upstream_core, reaction_core));
    }
    for (auto* edge : llvm::make_range(upstream_node->begin(), upstream_node->end())) {
      if (&edge->getTargetNode() == &current_node &&
          edge->get_type() == ReactionFiringEdgeType::ORDERING_DEP) {
        llvm::errs() << "    -> AWAIT (ORDERING_DEP) sp_" << phase_name(phase) << "_" << upstream_core << "_" << reaction_core << "\n";
        mlir::qsrir::AwaitOp::create(builder_, loc, sync_sym(phase, upstream_core, reaction_core));
      }
    }
  }

  // Check each upstream container for a value and collect the i1 results.
  llvm::SmallVector<mlir::Value> is_some_results;
  for (auto* upstream_node : current_node.get_upstreams()) {
    if (upstream_node->get_type() != RFGNodeType::FIRING)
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

    // Arg 0: self — load option from state container, then unwrap to raw !llvm.ptr.
    // The state is always initialised in the init phase so the unwrap is safe.
    auto state_sym = "Reactor_" + r_inst.current_reactor().getSymName().str() + "_state";
    auto state_sym_ref = mlir::FlatSymbolRefAttr::get(ctx, state_sym);
    auto option_ptr_ty = mlir::qsrir::OptionType::get(ctx, ptr_ty);
    auto self_opt = mlir::qsrir::LoadOp::create(b, scoped_loc, option_ptr_ty, state_sym_ref).getResult();
    auto self_val = mlir::qsrir::UnwrapOp::create(b, scoped_loc, ptr_ty, self_opt).getResult();
    call_args.push_back(self_val);

    // Load upstream input containers in order (matched to InputType sources below).
    // After reading, immediately clear to absent so stale values don't persist
    // into the next hyperperiod iteration if the upstream reaction is skipped.
    llvm::SmallVector<mlir::Value> input_loads;
    for (auto* upstream_node : current_node.get_upstreams()) {
      if (upstream_node->get_type() != RFGNodeType::FIRING)
        continue;
      auto it = container_info_.find({upstream_node, &current_node});
      if (it == container_info_.end())
        continue;
      auto& [sym, elem_ty] = it->second;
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
        bool fires = ((current_logical_time - offset) % period == 0);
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
    // called (flag == 1).  StoreOpLowering already handles the null-pointer
    // case by writing flag=false to the container, so passing null here is
    // sufficient to mark a port as absent for this timestep.
    auto out_buf_it = output_bufs.begin();
    auto out_flag_it = output_flags.begin();
    for (auto* edge : llvm::make_range(current_node.begin(), current_node.end())) {
      if (out_buf_it == output_bufs.end())
        break;
      if (edge->get_type() != ReactionFiringEdgeType::DATA_DEP)
        continue;
      auto* downstream_node = &edge->getTargetNode();
      auto it = container_info_.find({&current_node, downstream_node});
      if (it == container_info_.end())
        continue;
      auto sym_ref = mlir::FlatSymbolRefAttr::get(ctx, it->second.first);
      // Load the present flag; pass buffer pointer only when the flag is set.
      auto flag_val = mlir::LLVM::LoadOp::create(b, scoped_loc, i1_ty, *out_flag_it);
      auto null_ptr = mlir::LLVM::ZeroOp::create(b, scoped_loc, ptr_ty);
      auto ptr_to_store = mlir::arith::SelectOp::create(b, scoped_loc, flag_val.getResult(),
                                                        *out_buf_it, null_ptr.getResult());
      mlir::qsrir::StoreOp::create(b, scoped_loc, sym_ref, ptr_to_store.getResult());
      ++out_buf_it;
      ++out_flag_it;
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
  auto& [dbg_reaction_op, dbg_ri] = current_node.get_reaction();
  llvm::errs() << "[SIGNAL_LOOP] node=" << dbg_ri.to_string("_") << dbg_reaction_op.getSymName()->str()
               << " core=" << reaction_core << " phase=" << phase_name(phase) << "\n";
  for (auto* edge : llvm::make_range(current_node.begin(), current_node.end())) {
    llvm::errs() << "  edge type=" << (int)edge->get_type()
                 << " dst_type=" << (int)edge->getTargetNode().get_type()
                 << " dst_core=" << edge->getTargetNode().get_core() << "\n";
    if (edge->get_type() != ReactionFiringEdgeType::DATA_DEP &&
        edge->get_type() != ReactionFiringEdgeType::ORDERING_DEP)
      continue;
    auto* downstream_node = &edge->getTargetNode();
    if (downstream_node->get_type() != RFGNodeType::FIRING)
      continue;
    auto downstream_core = downstream_node->get_core();
    if (downstream_core == reaction_core)
      continue;
    llvm::errs() << "  -> SIGNAL sp_" << phase_name(phase) << "_" << reaction_core << "_" << downstream_core << "\n";
    mlir::qsrir::SignalOp::create(builder_, loc, sync_sym(phase, reaction_core, downstream_core));
  }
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
  auto state_sym = "Reactor_" + type_name + "_state";
  auto alloc_sym = "Reactor_" + type_name + "_alloc";

  // Ensure the state container and alloc declaration exist (emit_reactions may
  // have already created them if this reactor appears in another phase too).
  if (self_globals_.insert(state_sym).second) {
    mlir::OpBuilder::InsertionGuard guard(builder_);
    builder_.setInsertionPointToStart(module_.getBody());
    mlir::qsrir::ContainerOp::create(builder_, loc, mlir::StringAttr::get(ctx, state_sym), mlir::TypeAttr::get(ptr_ty));
    if (!module_.lookupSymbol(alloc_sym)) {
      auto fn = mlir::func::FuncOp::create(builder_, loc, alloc_sym, builder_.getFunctionType({}, {ptr_ty}));
      fn.setPrivate();
    }
  }

  auto opt_ptr_ty = mlir::qsrir::OptionType::get(ctx, ptr_ty);
  auto state_ptr =
      mlir::func::CallOp::create(builder_, loc, alloc_sym, mlir::TypeRange{ptr_ty}, mlir::ValueRange{}).getResult(0);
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

    for (auto it = rfg.topo_begin(current_core); it != rfg.topo_end(); ++it) {
      auto& node = *it;
      if (node.get_type() == RFGNodeType::FIRING) {
        emit_reaction_firing(node, phase);
      } else if (node.get_type() == RFGNodeType::SYNC) {
        current_logical_time = emit_sync_node(node, current_logical_time);
      } else if (node.get_type() == RFGNodeType::INIT) {
        emit_init_node(node);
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
