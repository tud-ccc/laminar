/*===- TableGen'erated file -------------------------------------*- C++ -*-===*\
|*                                                                            *|
|* Enum Utility Definitions                                                   *|
|*                                                                            *|
|* Automatically generated file, do not edit!                                 *|
|* From: LFAttributes.td                                                      *|
|*                                                                            *|
\*===----------------------------------------------------------------------===*/

namespace mlir::lf {

::llvm::StringRef stringifyTimeUnit(TimeUnit val) {
  switch (val) {
    case TimeUnit::nsec: return "nsec";
    case TimeUnit::usec: return "usec";
    case TimeUnit::msec: return "msec";
    case TimeUnit::sec: return "sec";
    case TimeUnit::min: return "min";
  }
  return "";
}

::std::optional<TimeUnit> symbolizeTimeUnit(::llvm::StringRef str) {
  return ::llvm::StringSwitch<::std::optional<TimeUnit>>(str)
      .Case("nsec", TimeUnit::nsec)
      .Case("usec", TimeUnit::usec)
      .Case("msec", TimeUnit::msec)
      .Case("sec", TimeUnit::sec)
      .Case("min", TimeUnit::min)
      .Default(::std::nullopt);
}
::std::optional<TimeUnit> symbolizeTimeUnit(uint32_t value) {
  switch (value) {
  case 0: return TimeUnit::nsec;
  case 1: return TimeUnit::usec;
  case 2: return TimeUnit::msec;
  case 3: return TimeUnit::sec;
  case 4: return TimeUnit::min;
  default: return ::std::nullopt;
  }
}


} // namespace mlir::lf
