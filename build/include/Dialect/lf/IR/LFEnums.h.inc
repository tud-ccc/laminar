/*===- TableGen'erated file -------------------------------------*- C++ -*-===*\
|*                                                                            *|
|* Enum Utility Declarations                                                  *|
|*                                                                            *|
|* Automatically generated file, do not edit!                                 *|
|* From: LFAttributes.td                                                      *|
|*                                                                            *|
\*===----------------------------------------------------------------------===*/

namespace mlir::lf {

// Time unit
enum class TimeUnit : uint32_t {
  nsec = 0,
  usec = 1,
  msec = 2,
  sec = 3,
  min = 4,
};

::std::optional<TimeUnit> symbolizeTimeUnit(uint32_t);
::llvm::StringRef stringifyTimeUnit(TimeUnit);
::std::optional<TimeUnit> symbolizeTimeUnit(::llvm::StringRef);
inline constexpr unsigned getMaxEnumValForTimeUnit() {
  return 4;
}


inline ::llvm::StringRef stringifyEnum(TimeUnit enumValue) {
  return stringifyTimeUnit(enumValue);
}

template <typename EnumType>
::std::optional<EnumType> symbolizeEnum(::llvm::StringRef);

template <>
inline ::std::optional<TimeUnit> symbolizeEnum<TimeUnit>(::llvm::StringRef str) {
  return symbolizeTimeUnit(str);
}

} // namespace mlir::lf

namespace mlir {
template <typename T, typename>
struct FieldParser;

template<>
struct FieldParser<::mlir::lf::TimeUnit, ::mlir::lf::TimeUnit> {
  template <typename ParserT>
  static FailureOr<::mlir::lf::TimeUnit> parse(ParserT &parser) {
    // Parse the keyword/string containing the enum.
    std::string enumKeyword;
    auto loc = parser.getCurrentLocation();
    if (failed(parser.parseOptionalKeywordOrString(&enumKeyword)))
      return parser.emitError(loc, "expected keyword for Time unit");

    // Symbolize the keyword.
    if (::std::optional<::mlir::lf::TimeUnit> attr = ::mlir::lf::symbolizeEnum<::mlir::lf::TimeUnit>(enumKeyword))
      return *attr;
    return parser.emitError(loc, "expected one of [nsec, usec, msec, sec, min] for Time unit, got: ") << enumKeyword;
  }
};

/// Support for std::optional, useful in attribute/type definition where the enum is
/// used as:
///
///    let parameters = (ins OptionalParameter<"std::optional<TheEnumName>">:$value);
template<>
struct FieldParser<std::optional<::mlir::lf::TimeUnit>, std::optional<::mlir::lf::TimeUnit>> {
  template <typename ParserT>
  static FailureOr<std::optional<::mlir::lf::TimeUnit>> parse(ParserT &parser) {
    // Parse the keyword/string containing the enum.
    std::string enumKeyword;
    auto loc = parser.getCurrentLocation();
    if (failed(parser.parseOptionalKeywordOrString(&enumKeyword)))
      return std::optional<::mlir::lf::TimeUnit>{};

    // Symbolize the keyword.
    if (::std::optional<::mlir::lf::TimeUnit> attr = ::mlir::lf::symbolizeEnum<::mlir::lf::TimeUnit>(enumKeyword))
      return attr;
    return parser.emitError(loc, "expected one of [nsec, usec, msec, sec, min] for Time unit, got: ") << enumKeyword;
  }
};
} // namespace mlir

namespace llvm {
inline ::llvm::raw_ostream &operator<<(::llvm::raw_ostream &p, ::mlir::lf::TimeUnit value) {
  auto valueStr = stringifyEnum(value);
  return p << valueStr;
}
} // namespace llvm

namespace llvm {
template<> struct DenseMapInfo<::mlir::lf::TimeUnit> {
  using StorageInfo = ::llvm::DenseMapInfo<uint32_t>;

  static inline ::mlir::lf::TimeUnit getEmptyKey() {
    return static_cast<::mlir::lf::TimeUnit>(StorageInfo::getEmptyKey());
  }

  static inline ::mlir::lf::TimeUnit getTombstoneKey() {
    return static_cast<::mlir::lf::TimeUnit>(StorageInfo::getTombstoneKey());
  }

  static unsigned getHashValue(const ::mlir::lf::TimeUnit &val) {
    return StorageInfo::getHashValue(static_cast<uint32_t>(val));
  }

  static bool isEqual(const ::mlir::lf::TimeUnit &lhs, const ::mlir::lf::TimeUnit &rhs) {
    return lhs == rhs;
  }
};
}

