/*===- TableGen'erated file -------------------------------------*- C++ -*-===*\
|*                                                                            *|
|* TypeDef Declarations                                                       *|
|*                                                                            *|
|* Automatically generated file, do not edit!                                 *|
|*                                                                            *|
\*===----------------------------------------------------------------------===*/

#ifdef GET_TYPEDEF_CLASSES
#undef GET_TYPEDEF_CLASSES


namespace mlir {
class AsmParser;
class AsmPrinter;
} // namespace mlir
namespace mlir::lf {

/// Lingua Franca time type
/// Represents a time value in Lingua Franca.
///         
///         Example:
/// ```mlir
///         %t = ... : !lf.time
/// ```
class TimeType;
class TimeType : public ::mlir::Type::TypeBase<TimeType, ::mlir::Type, ::mlir::TypeStorage> {
public:
  using Base::Base;
  static constexpr ::llvm::StringLiteral name = "lf.time";
  static constexpr ::llvm::StringLiteral dialectName = "lf";
  static constexpr ::llvm::StringLiteral getMnemonic() {
    return {"time"};
  }

};

} // namespace mlir::lf
MLIR_DECLARE_EXPLICIT_TYPE_ID(::mlir::lf::TimeType)

#endif // GET_TYPEDEF_CLASSES

