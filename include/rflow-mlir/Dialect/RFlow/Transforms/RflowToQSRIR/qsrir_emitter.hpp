//
// Created by tanneberger on 8/13/26.
//

#ifndef RFLOW_MLIR_QSRIR_EMITTER_HPP
#define RFLOW_MLIR_QSRIR_EMITTER_HPP
#include "static_schedule_dag.hpp"

#include <mlir/Dialect/Func/IR/FuncOps.h>

class QSRIREmitter {
private:
  StaticSchedule& schedule_;
  mlir::MLIRContext& context_;
  mlir::ModuleOp module_;
  mlir::OpBuilder builder_;
  std::size_t number_of_cores_ = 1;

  std::map<std::string, mlir::func::FuncOp> reactions_{};
  std::map<std::pair<std::size_t, std::size_t>, mlir::Operation*> sync_values_{};
  std::map<std::pair<StaticScheduleNode*, StaticScheduleNode*>, mlir::Operation*> containers_{};

  static auto get_reaction_name(StaticScheduleNode& node) -> std::string {
    auto& [reaction_op, reactor_instance] = node.get_reaction();
    return reactor_instance.to_string("_") + reaction_op.getSymName()->str();
  };

  auto get_sync_value(std::size_t src, std::size_t dst) const -> mlir::Value {
    return sync_values_.at({src, dst})->getResult(0);
  };

  void emit_reactions();
  void emit_sync_points();
  void emit_container();
  void emit_single_reaction(StaticScheduleNode& node);
  void emit_schedule_for_core(std::size_t current_core);
  void emit_schedule();

public:
  QSRIREmitter(StaticSchedule& schedule, mlir::MLIRContext& context, std::size_t number_of_cores)
      : schedule_(schedule)
      , context_(context)
      , module_(mlir::ModuleOp::create(mlir::UnknownLoc::get(&context)))
      , builder_(&context)
      , number_of_cores_(number_of_cores) {};
  auto emit_qsrir() -> mlir::ModuleOp;
};

#endif // RFLOW_MLIR_QSRIR_EMITTER_HPP
