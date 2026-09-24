//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_STATE_HPP
#define RFLOW_MLIR_STATE_HPP

#include "../element_interface.hpp"
#include "../util/c_conversion.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"

#include <mlir/Dialect/Arith/IR/Arith.h>
#include "llvm/ADT/TypeSwitch.h"

#include <memory>
#include <optional>
#include <utility>

class CodeGenState : public CodeGenElementInterface {
private:
  mlir::rflow::StateOp state_op_;
  std::shared_ptr<RFlowContext> rflow_context_;

  std::string state_name_;
  std::string data_type_;
  std::optional<std::string> initial_value_;

public:
  CodeGenState(mlir::rflow::StateOp state_op, mlir::rflow::InstanceOp instanceop,
               const std::shared_ptr<RFlowContext>& rflow_context)
      : state_op_(state_op)
      , rflow_context_(rflow_context) {

    state_name_ = mlir::dyn_cast<mlir::NameLoc>(state_op_.getLoc()).getName().str();
    data_type_ = to_c_type(state_op_.getResult().getType());

    auto initValue = state_op_.getInitValue();
    initial_value_ = std::nullopt;
    auto get_Value_from_arith_const_op = [](mlir::arith::ConstantOp&& def_op) -> std::optional<std::string> {
      if (auto def_op_typed_attr = dyn_cast<mlir::TypedAttr>(def_op.getValue()))
        if (auto def_op_typed_attr_type = def_op_typed_attr.getType();
            llvm::isa<mlir::IntegerType, mlir::FloatType, mlir::IndexType>(def_op_typed_attr_type)) {
          return llvm::TypeSwitch<mlir::Attribute&, std::optional<std::string>>(def_op_typed_attr)
              .Case<mlir::IntegerAttr>([](mlir::IntegerAttr intAttr) { return std::to_string(intAttr.getInt()); })
              .Case<mlir::FloatAttr>(
                  [](mlir::FloatAttr floatAttr) { return std::to_string(floatAttr.getValue().convertToFloat()); })
              .Default([](mlir::Attribute) {
                llvm_unreachable("Unexpected Attribute Type");
                return std::nullopt;
              });
        }
      llvm_unreachable("Unexpected Attribute Type");
      return std::nullopt;
    };
    if (auto blockArg = dyn_cast<mlir::BlockArgument>(initValue)) {
      if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(blockArg.getLoc()))
        for (auto parameter : instanceop.getArguments()) {
          if (auto def_op = parameter.getDefiningOp<mlir::arith::ConstantOp>())
            if (auto def_op_name = dyn_cast<mlir::NameLoc>(def_op.getLoc()))
              if (def_op_name.getName() == name_loc.getName()) {
                initial_value_ = get_Value_from_arith_const_op(std::move(def_op));
                break;
              }
        }
    } else if (auto def_op = initValue.getDefiningOp<mlir::arith::ConstantOp>()) {
      initial_value_ = get_Value_from_arith_const_op(std::move(def_op));
    }
  };

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
};

#endif // RFLOW_MLIR_STATE_HPP
