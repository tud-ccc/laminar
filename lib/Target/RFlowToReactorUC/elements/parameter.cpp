//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/parameter.hpp"
#include "llvm/Support/FormatVariadic.h"

#include "llvm/ADT/TypeSwitch.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/raw_ostream.h"

auto CodeGenParameter::analyze() -> mlir::LogicalResult {
  std::string temporary_string;
  llvm::raw_string_ostream os(temporary_string);
  value_.print(os);

  size_t colon_position = temporary_string.find(':');
  if (colon_position != std::string::npos) {
    value_string_ = temporary_string.substr(0, colon_position - 1);
    // std::string typeStr = temporary_string.substr(colonPos + 1);
  }

  llvm::TypeSwitch<mlir::Attribute>(value_)
      .Case<mlir::IntegerAttr>([this](mlir::IntegerAttr intAttr) { data_type_ = to_c_type(intAttr.getType()); })
      .Case<mlir::FloatAttr>([this](mlir::FloatAttr floatAttr) { data_type_ = to_c_type(floatAttr.getType()); })
      .Case<mlir::StringAttr>([this](mlir::StringAttr stringAttr) { data_type_ = to_c_type(stringAttr.getType()); })
      .Case<mlir::BoolAttr>([this](mlir::BoolAttr boolAttr) { data_type_ = "bool"; })
      .Default([this](mlir::Attribute unknownAttr) {
        // data_type_ = to_c_type(boolAttr.getType());
        parameter_op_.emitWarning("unhandled parameter attribute type");
      });

  return mlir::success();
}
auto CodeGenParameter::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  (void)stream;
  return mlir::success();
}

auto CodeGenParameter::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  (void)stream;
  return mlir::success();
}

auto CodeGenParameter::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("{0} {1};\n", data_type_, state_name_);
  return mlir::success();
}

auto CodeGenParameter::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("self->{0} = {1};\n", state_name_, value_string_);
  return mlir::success();
}
