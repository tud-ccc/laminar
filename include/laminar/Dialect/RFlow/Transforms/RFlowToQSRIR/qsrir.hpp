//
// Created by tanneberger on 8/13/26.
//

#ifndef RFLOW_TO_MLIR_QSRIR_HPP
#define RFLOW_TO_MLIR_QSRIR_HPP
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
  // sync_point symbol names: (phase, edge*) -> sym_name  (one counter per cross-core dep edge)
  // this is important for later looking up the sync-name when emitting the instruction for reactions
  std::map<std::pair<EmitterPhase, ReactionFiringEdge*>, std::string> edge_sync_names_{};
  // backward sync points for cross-core loop-back pairs in the periodic phase:
  // last_reaction signals at end of iteration N; first_reaction's core awaits at start of iteration N+1.
  // keyed by last_reaction node pointer (one entry per reactor instance with a cross-core loop-back).
  std::map<ReactionFiringNode*, std::string> backward_sync_names_{};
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
  auto get_rfg(EmitterPhase phase) const -> ReactionFiringGraph&;

  // Return the FlatSymbolRefAttr for the sync point of a specific cross-core edge.
  auto edge_sync_sym(EmitterPhase phase, ReactionFiringEdge* edge) const -> mlir::FlatSymbolRefAttr;

  void emit_declarations();
  void emit_sync_points();
  void emit_container();
  void emit_reaction_firing(ReactionFiringNode& node, EmitterPhase phase);
  auto emit_sync_node(ReactionFiringNode& current_node, mlir::Value base_time, int64_t logical_time_offset = 0)
      -> mlir::Value;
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

#endif // RFLOW_TO_MLIR_QSRIR_HPP
