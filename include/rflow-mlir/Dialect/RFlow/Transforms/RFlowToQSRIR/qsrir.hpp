//
// Created by tanneberger on 8/13/26.
//

#ifndef RFLOW_MLIR_QSRIR_EMITTER_HPP
#define RFLOW_MLIR_QSRIR_EMITTER_HPP
#include "rfg.hpp"

#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <set>

enum class EmitterPhase { INIT, STARTUP, PERIODIC, SHUTDOWN };

class QSRIREmitter {
private:
  // the three different rfgs for each phases
  ReactionFiringGraph& init_rfg_;
  ReactionFiringGraph& periodic_rfg_;
  ReactionFiringGraph& startup_rfg_;
  ReactionFiringGraph& shutdown_rfg_;

  // MLIR infrastructure
  mlir::MLIRContext& context_;
  mlir::ModuleOp source_module_; // TODO(reaction-bodies): input module for user-provided func bodies; remove once rflow
                                 // supports inline reaction body regions
  mlir::ModuleOp module_;
  mlir::OpBuilder builder_;
  std::size_t number_of_cores_ = 1;

  std::map<std::string, mlir::func::FuncOp> reactions_{};
  // sync_point symbol names: (phase, src_core, dst_core) -> sym_name
  std::map<std::tuple<EmitterPhase, std::size_t, std::size_t>, std::string> sync_names_{};
  // container info: (upstream_node, downstream_node) -> (sym_name, element_type)
  std::map<std::pair<ReactionFiringNode*, ReactionFiringNode*>, std::pair<std::string, mlir::Type>> container_info_{};
  std::size_t container_counter_ = 0;
  // tracks self-state globals already declared to avoid duplicates
  std::set<std::string> self_globals_{};

  static auto get_reaction_name(ReactionFiringNode& node) -> std::string {
    auto& [reaction_op, reactor_instance] = node.get_reaction();
    return "Reactor_" + reactor_instance.current_reactor().getSymName().str() + "_" + reaction_op.getSymName()->str();
  };

  static auto phase_name(EmitterPhase phase) -> std::string;
  auto get_rfg(EmitterPhase phase) -> ReactionFiringGraph&;

  // Return the FlatSymbolRefAttr for a sync point (no op emitted).
  auto sync_sym(EmitterPhase phase, std::size_t src, std::size_t dst) -> mlir::FlatSymbolRefAttr;
  // Emit a get_container op at the current insertion point and return its result.
  auto emit_get_container(ReactionFiringNode* upstream, ReactionFiringNode* downstream, mlir::OpBuilder& b)
      -> mlir::Value;

  void emit_reactions();
  void emit_sync_points();
  void emit_container();
  void emit_reaction_firing(ReactionFiringNode& node, EmitterPhase phase);
  auto emit_sync_node(ReactionFiringNode& current_node, mlir::Value current_time) -> mlir::Value;
  auto emit_init_node(ReactionFiringNode& current_node) -> mlir::Value;
  void emit_schedule_for_core(std::size_t current_core, EmitterPhase phase);
  void emit_schedule();

public:
  QSRIREmitter(ReactionFiringGraph& init_rfg, ReactionFiringGraph& startup_rfg, ReactionFiringGraph& periodic_rfg,
               ReactionFiringGraph& shutdown_rfg, mlir::MLIRContext& context, std::size_t number_of_cores,
               mlir::ModuleOp source_module = {})
      : init_rfg_(init_rfg)
      , periodic_rfg_(periodic_rfg)
      , startup_rfg_(startup_rfg)
      , shutdown_rfg_(shutdown_rfg)
      , context_(context)
      , source_module_(source_module)
      , module_(mlir::ModuleOp::create(mlir::UnknownLoc::get(&context)))
      , builder_(&context)
      , number_of_cores_(number_of_cores) {};
  auto emit_qsrir() -> mlir::ModuleOp;
};

#endif // RFLOW_MLIR_QSRIR_EMITTER_HPP
