/*===- TableGen'erated file -------------------------------------*- C++ -*-===*\
|*                                                                            *|
|* AttrDef Definitions                                                        *|
|*                                                                            *|
|* Automatically generated file, do not edit!                                 *|
|*                                                                            *|
\*===----------------------------------------------------------------------===*/

#ifdef GET_ATTRDEF_LIST
#undef GET_ATTRDEF_LIST

::mlir::lf::TimeAttr

#endif // GET_ATTRDEF_LIST

#ifdef GET_ATTRDEF_CLASSES
#undef GET_ATTRDEF_CLASSES

static ::mlir::OptionalParseResult generatedAttributeParser(::mlir::AsmParser &parser, ::llvm::StringRef *mnemonic, ::mlir::Type type, ::mlir::Attribute &value) {
  return ::mlir::AsmParser::KeywordSwitch<::mlir::OptionalParseResult>(parser)
    .Case(::mlir::lf::TimeAttr::getMnemonic(), [&](llvm::StringRef, llvm::SMLoc) {
      value = ::mlir::lf::TimeAttr::parse(parser, type);
      return ::mlir::success(!!value);
    })
    .Default([&](llvm::StringRef keyword, llvm::SMLoc) {
      *mnemonic = keyword;
      return std::nullopt;
    });
}

static ::llvm::LogicalResult generatedAttributePrinter(::mlir::Attribute def, ::mlir::AsmPrinter &printer) {
  return ::llvm::TypeSwitch<::mlir::Attribute, ::llvm::LogicalResult>(def)    .Case<::mlir::lf::TimeAttr>([&](auto t) {
      printer << ::mlir::lf::TimeAttr::getMnemonic();
t.print(printer);
      return ::mlir::success();
    })
    .Default([](auto) { return ::mlir::failure(); });
}

namespace mlir::lf {

namespace detail {

struct TimeAttrStorage : public ::mlir::AttributeStorage {
  using KeyTy = std::tuple<int64_t, TimeUnit>;
  TimeAttrStorage(int64_t value, TimeUnit unit) : value(std::move(value)), unit(std::move(unit)) {}

  KeyTy getAsKey() const {
    return KeyTy(value, unit);
  }

  bool operator==(const KeyTy &tblgenKey) const {
    return (value == std::get<0>(tblgenKey)) && (unit == std::get<1>(tblgenKey));
  }

  static ::llvm::hash_code hashKey(const KeyTy &tblgenKey) {
    return ::llvm::hash_combine(std::get<0>(tblgenKey), std::get<1>(tblgenKey));
  }

  static TimeAttrStorage *construct(::mlir::AttributeStorageAllocator &allocator, KeyTy &&tblgenKey) {
    auto value = std::move(std::get<0>(tblgenKey));
    auto unit = std::move(std::get<1>(tblgenKey));
    return new (allocator.allocate<TimeAttrStorage>()) TimeAttrStorage(std::move(value), std::move(unit));
  }

  int64_t value;
  TimeUnit unit;
};

} // namespace detail
TimeAttr TimeAttr::get(::mlir::MLIRContext *context, int64_t value, TimeUnit unit) {
  return Base::get(context, std::move(value), std::move(unit));
}

::mlir::Attribute TimeAttr::parse(::mlir::AsmParser &odsParser, ::mlir::Type odsType) {
  ::mlir::Builder odsBuilder(odsParser.getContext());
  ::llvm::SMLoc odsLoc = odsParser.getCurrentLocation();
  (void) odsLoc;
  ::mlir::FailureOr<int64_t> _result_value;
  ::mlir::FailureOr<TimeUnit> _result_unit;
  // Parse literal '<'
  if (odsParser.parseLess()) return {};

  // Parse variable 'value'
  _result_value = ::mlir::FieldParser<int64_t>::parse(odsParser);
  if (::mlir::failed(_result_value)) {
    odsParser.emitError(odsParser.getCurrentLocation(), "failed to parse LF_TimeAttr parameter 'value' which is to be a `int64_t`");
    return {};
  }
  // Parse literal ','
  if (odsParser.parseComma()) return {};

  // Parse variable 'unit'
  _result_unit = ::mlir::FieldParser<TimeUnit>::parse(odsParser);
  if (::mlir::failed(_result_unit)) {
    odsParser.emitError(odsParser.getCurrentLocation(), "failed to parse LF_TimeAttr parameter 'unit' which is to be a `TimeUnit`");
    return {};
  }
  // Parse literal '>'
  if (odsParser.parseGreater()) return {};
  assert(::mlir::succeeded(_result_value));
  assert(::mlir::succeeded(_result_unit));
  return TimeAttr::get(odsParser.getContext(),
      int64_t((*_result_value)),
      TimeUnit((*_result_unit)));
}

void TimeAttr::print(::mlir::AsmPrinter &odsPrinter) const {
  ::mlir::Builder odsBuilder(getContext());
  odsPrinter << "<";
  odsPrinter.printStrippedAttrOrType(getValue());
  odsPrinter << ",";
  odsPrinter << ' ';
  odsPrinter.printStrippedAttrOrType(getUnit());
  odsPrinter << ">";
}

int64_t TimeAttr::getValue() const {
  return getImpl()->value;
}

TimeUnit TimeAttr::getUnit() const {
  return getImpl()->unit;
}


} // namespace mlir::lf
MLIR_DEFINE_EXPLICIT_TYPE_ID(::mlir::lf::TimeAttr)
namespace mlir::lf {


/// Parse an attribute registered to this dialect.
::mlir::Attribute LFDialect::parseAttribute(::mlir::DialectAsmParser &parser,
                                      ::mlir::Type type) const {
  ::llvm::SMLoc typeLoc = parser.getCurrentLocation();
  ::llvm::StringRef attrTag;
  {
    ::mlir::Attribute attr;
    auto parseResult = generatedAttributeParser(parser, &attrTag, type, attr);
    if (parseResult.has_value())
      return attr;
  }
  
  parser.emitError(typeLoc) << "unknown attribute `"
      << attrTag << "` in dialect `" << getNamespace() << "`";
  return {};
}
/// Print an attribute registered to this dialect.
void LFDialect::printAttribute(::mlir::Attribute attr,
                         ::mlir::DialectAsmPrinter &printer) const {
  if (::mlir::succeeded(generatedAttributePrinter(attr, printer)))
    return;
  
}

} // namespace mlir::lf

#endif // GET_ATTRDEF_CLASSES

