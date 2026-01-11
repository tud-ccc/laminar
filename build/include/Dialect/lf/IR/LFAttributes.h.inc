/*===- TableGen'erated file -------------------------------------*- C++ -*-===*\
|*                                                                            *|
|* AttrDef Declarations                                                       *|
|*                                                                            *|
|* Automatically generated file, do not edit!                                 *|
|*                                                                            *|
\*===----------------------------------------------------------------------===*/

#ifdef GET_ATTRDEF_CLASSES
#undef GET_ATTRDEF_CLASSES


namespace mlir {
class AsmParser;
class AsmPrinter;
} // namespace mlir
namespace mlir::lf {

/// A time value with unit
/// Represents a time value with a unit in Lingua Franca.
///         
///         Example:
/// ```mlir
///         #lf.time<1, "sec">   // 1 second
///         #lf.time<100, "msec"> // 100 milliseconds
/// ```
class TimeAttr;
namespace detail {

struct TimeAttrStorage;

} // namespace detail
class TimeAttr : public ::mlir::Attribute::AttrBase<TimeAttr, ::mlir::Attribute, detail::TimeAttrStorage> {
public:
  using Base::Base;
  static constexpr ::llvm::StringLiteral name = "lf.time";
  static constexpr ::llvm::StringLiteral dialectName = "lf";
  static TimeAttr get(::mlir::MLIRContext *context, int64_t value, TimeUnit unit);
  static constexpr ::llvm::StringLiteral getMnemonic() {
    return {"time"};
  }

  static ::mlir::Attribute parse(::mlir::AsmParser &odsParser, ::mlir::Type odsType);
  void print(::mlir::AsmPrinter &odsPrinter) const;
  int64_t getValue() const;
  TimeUnit getUnit() const;
};

} // namespace mlir::lf
MLIR_DECLARE_EXPLICIT_TYPE_ID(::mlir::lf::TimeAttr)

#endif // GET_ATTRDEF_CLASSES

