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

#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

void StaticSchedule::assign_cores() {
  for (auto node : *this) {
    int core = rand() % 2;
    llvm::errs() << "Assigned Core:" << core << "\n";
    node->assign_core(core);
    // node->assign_core(0);
  }
}
auto StaticSchedule::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "Static Schedule");
  return out;
}

auto StaticSchedule::emit_qsrir(mlir::MLIRContext& context) -> mlir::ModuleOp {
  // std::size_t core = 0;
  std::size_t number_of_cores = 2;

  mlir::OpBuilder builder(&context);
  mlir::Location loc = builder.getUnknownLoc();
  mlir::ModuleOp module = mlir::ModuleOp::create(loc);

  mlir::Type i32Type = mlir::IntegerType::get(&context, 32);
  mlir::Type i64Type = mlir::IntegerType::get(&context, 64);
  mlir::Type voidType = mlir::LLVM::LLVMVoidType::get(&context);
  auto funcType = mlir::LLVM::LLVMFunctionType::get(voidType, {});
  std::vector<mlir::Operation*> sync_values;
  for (auto i = 0; i < number_of_cores; i++) {
    mlir::Operation* synchronization = builder.create<mlir::LLVM::ConstantOp>(loc, i32Type, 0);
    module.push_back(synchronization);
    sync_values.push_back(synchronization);
  }

  // Insert the function into the module body.
  builder.setInsertionPointToEnd(module.getBody());
  auto funcOp = mlir::LLVM::LLVMFuncOp::create(builder, loc, "schedule", funcType);

  // Create the entry block and point the builder into it.
  mlir::Block* entryBlock = new mlir::Block();
  funcOp.getBody().push_back(entryBlock);
  builder.setInsertionPointToEnd(entryBlock);

  for (auto core = 0; core < number_of_cores; ++core) {
    for (auto topo_iterator = this->topo_begin(core); topo_iterator != this->topo_end(); ++topo_iterator) {
      auto& current_node = *topo_iterator;

      if (current_node.get_type() == StaticScheduleNodeType::SYNC) {

      } else if (current_node.get_type() == StaticScheduleNodeType::TASK) {
        auto reaction_op = current_node.get_reaction().first;
        auto sources = reaction_op.getSources();
        auto reaction_core = current_node.get_core();
        auto source_types = reaction_op.getSourcetypes();

        // we need to figure out how many other threads need to finish executing before this reaction is ready to
        // execute
        std::set<std::size_t> source_cores;
        std::chrono::nanoseconds previous_largest_time = std::chrono::nanoseconds::zero();
        for (auto upstream_node : current_node.get_upstreams()) {
          source_cores.insert(upstream_node->get_core());
          if (upstream_node->get_type() == StaticScheduleNodeType::TASK) {
            previous_largest_time = std::max(upstream_node->get_logical_time(), previous_largest_time);
          }
        }

        bool global_sync_needed = (previous_largest_time < current_node.get_logical_time());

        std::size_t upstream_cores =
            source_cores.contains(reaction_core) ? (source_cores.size() - 1) : source_cores.size();
        auto compared = mlir::LLVM::ConstantOp::create(builder, loc, i64Type, upstream_cores);
        mlir::qsrir::WaitUntilGreaterOp::create(builder, loc,
                                                sync_values[reaction_core]->getResult(0), // mlir::Value from Operation*
                                                compared.getResult());

        // auto op = builder.create<mlir::LLVM::ConstantOp>(loc, i32Type, 0);
        // builder.create<mlir::qsrir::WaitUntilGreaterOp>(loc, synchronization->getResult(0), op.getResult());

        for (auto [src_attr, src_val] : llvm::zip(sources, source_types)) {
          auto src_type = src_val.getType();
          if (isa<mlir::rflow::TimerType>(src_type)) {
            global_sync_needed = true;
          } else if (isa<mlir::rflow::InputType>(src_type)) {
          }
        }
      }
    }
  }

  // Every LLVM function body must end with a terminator.
  mlir::LLVM::ReturnOp::create(builder, loc, mlir::ValueRange{});

  return module;
}
