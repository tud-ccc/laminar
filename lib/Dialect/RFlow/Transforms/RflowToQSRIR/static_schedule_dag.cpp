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
      greed_assigned_decent(node, current_core);
      current_core = (current_core + 1) % max_cores;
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
  // std::size_t core = 0;
  std::size_t number_of_cores = 2;

  mlir::OpBuilder builder(&context);
  mlir::Location loc = builder.getUnknownLoc();
  mlir::ModuleOp module = mlir::ModuleOp::create(loc);

  mlir::Type i32Type = mlir::IntegerType::get(&context, 32);
  mlir::Type i64Type = mlir::IntegerType::get(&context, 64);
  mlir::Type voidType = mlir::LLVM::LLVMVoidType::get(&context);
  // auto funcType = mlir::LLVM::LLVMFunctionType::get(voidType, {});

  std::map<std::pair<std::size_t, std::size_t>, mlir::Operation*> sync_values{};
  for (std::size_t src = 0; src < number_of_cores; src++) {
    for (std::size_t target = 0; target < number_of_cores; target++) {
      if (src != target) {
        mlir::Operation* synchronization = builder.create<mlir::LLVM::ConstantOp>(loc, i32Type, 0);
        module.push_back(synchronization);
        sync_values[std::make_pair(src, target)] = synchronization;
      }
    }
  }

  std::map<std::string, mlir::Operation*> reactions_{};
  for (auto& node : this->owned_nodes_) {
    if (node->get_type() == StaticScheduleNodeType::TASK) {
      auto reaction_op = node->get_reaction().first;
      auto reactor_instance = node->get_reaction().second;
      auto block = reaction_op->getBlock();

      llvm::SmallVector<mlir::Type, 4> results;
      llvm::SmallVector<mlir::Type, 4> inputs;

      // 2. Add types to the vector
      for (auto arg = block->args_begin(); arg != block->args_end(); ++arg) {
        auto src_type = arg->getType();
        if (isa<mlir::rflow::TimerType>(src_type)) {
          llvm::errs() << "Timer type:" << src_type << "\n";
        } else if (isa<mlir::rflow::InputType>(src_type)) {
          llvm::errs() << "Input type:" << src_type << "\n";
          inputs.push_back(src_type);
        } else if (isa<mlir::rflow::OutputType>(src_type)) {
          llvm::errs() << "Output type:" << src_type << "\n";
          inputs.push_back(src_type);
        }
      }

      mlir::FunctionType funcType = builder.getFunctionType(
          /*inputs=*/inputs,
          /*results=*/results);
      builder.setInsertionPointToEnd(module.getBody());

      std::string reaction_name = reactor_instance.to_string("_") + reaction_op.getSymName()->str();
      auto funcOp = builder.create<mlir::func::FuncOp>(loc, reaction_name, funcType);

      // Create the entry block and point the builder into it.
      mlir::Block* entryBlock = new mlir::Block();
      funcOp.getBody().push_back(entryBlock);
      builder.setInsertionPointToEnd(entryBlock);
      // Every LLVM function body must end with a terminator.
      mlir::LLVM::ReturnOp::create(builder, loc, mlir::ValueRange{});

      llvm::errs() << "Emitting reaction: " << reaction_name << "\n";
      mlir::Operation* op = funcOp.getOperation();
      reactions_[reaction_name] = op;
    }
  }

  mlir::FunctionType funcType = builder.getFunctionType(
      /*inputs=*/{},
      /*results=*/{});

  for (auto core = 0; core < number_of_cores; ++core) {
    builder.setInsertionPointToEnd(module.getBody());
    auto funcOp = builder.create<mlir::func::FuncOp>(loc, "schedule_" + std::to_string(core), funcType);

    // Create the entry block and point the builder into it.
    mlir::Block* entryBlock = new mlir::Block();
    funcOp.getBody().push_back(entryBlock);
    builder.setInsertionPointToEnd(entryBlock);

    for (auto topo_iterator = this->topo_begin(core); topo_iterator != this->topo_end(); ++topo_iterator) {
      auto& current_node = *topo_iterator;

      if (current_node.get_type() == StaticScheduleNodeType::SYNC) {

      } else if (current_node.get_type() == StaticScheduleNodeType::TASK) {
        auto reactor_instance = current_node.get_reaction().second;
        auto reaction_op = current_node.get_reaction().first;

        auto sources = reaction_op.getSources();
        auto reaction_core = current_node.get_core();
        auto source_types = reaction_op.getSourcetypes();

        // we need to figure out how many other threads need to finish executing before this reaction is ready to
        // execute, to this we add the wait_until_greater instruction which wake up if the other thread writes a
        // value signaling its ready to execute
        std::chrono::nanoseconds previous_largest_time = std::chrono::nanoseconds::zero();
        bool global_sync_needed = false;
        for (auto upstream_node : current_node.get_upstreams()) {
          if (upstream_node->get_type() == StaticScheduleNodeType::TASK) {
            previous_largest_time = std::max(upstream_node->get_logical_time(), previous_largest_time);
            auto upstream_core = upstream_node->get_core();
            if (upstream_core != reaction_core) {
              global_sync_needed = (previous_largest_time < current_node.get_logical_time());
              auto compared = mlir::LLVM::ConstantOp::create(builder, loc, i64Type, 1);
              auto sync_variable = sync_values[std::make_pair(upstream_core, reaction_core)]->getResult(0);
              mlir::qsrir::WaitUntilGreaterOp::create(builder, loc,
                                                      sync_variable, // mlir::Value from Operation*
                                                      compared.getResult());
            }
          }
        }

        // now we can execute the reaction
        auto reaction_name = reactor_instance.to_string("_") + reaction_op.getSymName()->str();
        auto function_op = llvm::dyn_cast<mlir::func::FuncOp>(reactions_[reaction_name]);
        mlir::FlatSymbolRefAttr symbolRef =
            mlir::FlatSymbolRefAttr::get(function_op.getContext(), function_op.getName());
        mlir::qsrir::ExecuteOp::create(builder, loc, symbolRef);

        // Here we cleanup the synchronization variables, by writing a zero
        for (auto upstream_node : current_node.get_upstreams()) {
          if (upstream_node->get_type() == StaticScheduleNodeType::TASK) {
            auto upstream_core = upstream_node->get_core();
            if (upstream_core != reaction_core) {
              auto sync_variable = sync_values[std::make_pair(upstream_core, reaction_core)]->getResult(0);
              mlir::Type llvmPtrType = mlir::LLVM::LLVMPointerType::get(builder.getContext());
              mlir::Value nullPtr = builder.create<mlir::LLVM::ZeroOp>(loc, llvmPtrType);

              mlir::LLVM::StoreOp::create(builder, loc,
                                          sync_variable, // mlir::Value from Operation*
                                          nullPtr);
            }
          }
        }
        for (auto downstream_edge : current_node.getEdges()) {
          auto downstream_node = downstream_edge->getTargetNode();
          if (downstream_node.get_type() == StaticScheduleNodeType::TASK) {
            auto downstream_core = downstream_node.get_core();

            if (downstream_core != reaction_core) {

              auto sync_variable = sync_values[std::make_pair(reaction_core, downstream_core)]->getResult(0);
              auto store_value = mlir::LLVM::ConstantOp::create(builder, loc, i64Type, 1);
              mlir::LLVM::StoreOp::create(builder, loc,
                                          sync_variable, // mlir::Value from Operation*
                                          store_value);
            }
          }
        }
        // auto op = builder.create<mlir::LLVM::ConstantOp>(loc, i32Type, 0);
        // builder.create<mlir::qsrir::WaitUntilGreaterOp>(loc, synchronization->getResult(0), op.getResult());

        for (auto [src_attr, src_val] : llvm::zip(sources, source_types)) {
          auto src_type = src_val.getType();
          if (isa<mlir::rflow::TimerType>(src_type)) {
          } else if (isa<mlir::rflow::InputType>(src_type)) {
          }
        }
      }
    }

    // Every LLVM function body must end with a terminator.
    mlir::LLVM::ReturnOp::create(builder, loc, mlir::ValueRange{});
  }

  return module;
}
