#include "Dialect/lf/IR/LFOps.h"

#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFTypes.h"

#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/Operation.h"
#include "mlir/IR/TypeUtilities.h"

#include "mlir/Dialect/Arith/IR/Arith.h"

#include <llvm/Support/LogicalResult.h>
#include <mlir/IR/BuiltinTypeInterfaces.h>
#include <mlir/IR/Diagnostics.h>
#include <mlir/IR/DialectRegistry.h>
#include <mlir/IR/ValueRange.h>

using namespace mlir;
using namespace mlir::lf;

//===----------------------------------------------------------------------===//
// ReactorOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

ParseResult ReactorOp::parse(OpAsmParser &parser, OperationState &result) {
  StringAttr nameAttr;
  SmallVector<OpAsmParser::Argument> inputs;
  SmallVector<Type> inputTypes;
  SmallVector<std::string> inputNames;
  SmallVector<Type> outputTypes;
  SmallVector<std::string> outputNames;

  // Parse reactor name: @Name
  if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(),
                             result.attributes))
    return failure();

  // Parse inputs: (%arg0: type, %arg1: type, ...)
  if (parser.parseLParen())
    return failure();

  if (failed(parser.parseOptionalRParen())) {
    do {
      OpAsmParser::Argument arg;
      Type argType;
      if (parser.parseArgument(arg) || parser.parseColonType(argType))
        return failure();
      arg.type = argType;
      inputs.push_back(arg);
      inputTypes.push_back(argType);
      // Extract name from %name
      std::string name = arg.ssaName.name.str();
      if (!name.empty() && name[0] == '%')
        name = name.substr(1);
      inputNames.push_back(name);
      // llvm::errs() << "DEBUG: Parsed input name: '" << arg.ssaName.name
      //              << "'\n";
    } while (succeeded(parser.parseOptionalComma()));

    if (parser.parseRParen())
      return failure();
  }

  // Parse outputs: -> (%out0: type, %out1: type, ...)
  if (parser.parseArrow() || parser.parseLParen())
    return failure();

  SmallVector<OpAsmParser::Argument> outputArgs;
  if (failed(parser.parseOptionalRParen())) {
    do {
      OpAsmParser::Argument arg;
      Type argType;
      if (parser.parseArgument(arg) || parser.parseColonType(argType))
        return failure();
      arg.type = argType;
      outputArgs.push_back(arg);
      outputTypes.push_back(argType);
      // Extract name from %name
      std::string name = arg.ssaName.name.str();
      if (!name.empty() && name[0] == '%')
        name = name.substr(1);
      outputNames.push_back(name);
      // llvm::errs() << "DEBUG: Parsed output name: '" << arg.ssaName.name
      //              << "'\n";
    } while (succeeded(parser.parseOptionalComma()));

    if (parser.parseRParen())
      return failure();
  }

  // Build function type
  auto funcType =
      FunctionType::get(parser.getContext(), inputTypes, outputTypes);
  result.addAttribute("function_type", TypeAttr::get(funcType));

  // Build input_names and output_names attributes
  SmallVector<Attribute> inputNameAttrs, outputNameAttrs;
  for (const auto &name : inputNames)
    inputNameAttrs.push_back(StringAttr::get(parser.getContext(), name));
  for (const auto &name : outputNames)
    outputNameAttrs.push_back(StringAttr::get(parser.getContext(), name));

  result.addAttribute("input_names",
                      ArrayAttr::get(parser.getContext(), inputNameAttrs));
  result.addAttribute("output_names",
                      ArrayAttr::get(parser.getContext(), outputNameAttrs));

  // Parse optional attributes
  if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
    return failure();

  // Parse body region
  auto *body = result.addRegion();

  // Combine inputs and outputs as block arguments
  SmallVector<OpAsmParser::Argument> allArgs;
  allArgs.append(inputs.begin(), inputs.end());
  allArgs.append(outputArgs.begin(), outputArgs.end());

  if (parser.parseRegion(*body, allArgs))
    return failure();

  // Ensure the body has at least one block
  if (body->empty())
    body->emplaceBlock();

  return success();
}

//===----------------------------------------------------------------------===//
// InstanceOp
//===----------------------------------------------------------------------===//

LogicalResult InstanceOp::verify() {
  auto reactorRef = getReactorTypeAttr();

  auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
  if (!moduleOp) {
    return emitOpError("must be inside a module");
  }

  auto *reactorOp =
      mlir::SymbolTable::lookupNearestSymbolFrom(moduleOp, reactorRef);

  if (!reactorOp) {
    return emitOpError("references undefined reactor '")
           << reactorRef.getValue() << "'";
  }

  if (!isa<ReactorOp>(reactorOp)) {
    return emitOpError("'") << reactorRef.getValue() << "' is not a reactor";
  }

  return success();
}

//===----------------------------------------------------------------------===//
// ReactionOp
//===----------------------------------------------------------------------===//
LogicalResult ReactionOp::verify() {
  if (getTriggers().empty()) {
    return emitOpError("must have at least one trigger");
  }

  // Check that body is non-empty (has terminator)
  if (getBody().empty() || getBody().front().empty()) {
    return emitOpError("expects a non-empty block");
  }

  // Verify all triggers exist in parent reactor
  auto reactor = getOperation()->getParentOfType<ReactorOp>();
  if (!reactor) {
    return emitOpError("must be inside a reactor");
  }

  // Helper to check if a symbol exists (in symbol table OR in reactor
  // signature)
  auto checkSymbol = [&](SymbolRefAttr ref, StringRef kind) -> LogicalResult {
    auto name = ref.getRootReference().getValue();

    // Check if it's in the symbol table (timer, action, state, etc.)
    auto *op = mlir::SymbolTable::lookupSymbolIn(reactor, ref);
    if (op) {
      return success();
    }

    // Check if it's an input port (in reactor signature)
    if (reactor.getInputIndex(name) >= 0) {
      return success();
    }

    // Check if it's an output port (in reactor signature)
    if (reactor.getOutputIndex(name) >= 0) {
      return success();
    }

    return emitOpError(kind) << " '" << ref << "' not found in reactor";
  };

  for (auto trigger : getTriggers()) {
    auto ref = mlir::cast<SymbolRefAttr>(trigger);
    if (failed(checkSymbol(ref, "trigger")))
      return failure();
  }

  if (auto sources = getSources()) {
    for (auto source : *sources) {
      auto ref = mlir::cast<SymbolRefAttr>(source);
      if (failed(checkSymbol(ref, "source")))
        return failure();
    }
  }

  if (auto effects = getEffects()) {
    for (auto effect : *effects) {
      auto ref = mlir::cast<SymbolRefAttr>(effect);
      if (failed(checkSymbol(ref, "effect")))
        return failure();
    }
  }

  return success();
}

//===----------------------------------------------------------------------===//
// ConnectionOp
//===----------------------------------------------------------------------===//

LogicalResult ConnectionOp::verify() {
  auto sourceRef = getSourceAttr();
  auto destRef = getDestinationAttr();

  auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
  if (!moduleOp) {
    return emitOpError("must be inside a module");
  }

  auto parentReactor = getOperation()->getParentOfType<ReactorOp>();
  if (!parentReactor) {
    return emitOpError("must be inside a reactor");
  }

  // Helper to resolve port reference
  auto resolvePortRef = [&](SymbolRefAttr ref, bool isSource) -> LogicalResult {
    auto nestedRefs = ref.getNestedReferences();

    if (nestedRefs.empty()) {
      // Simple reference like @out - must be in parent reactor's signature
      auto portName = ref.getRootReference().getValue();

      if (isSource) {
        if (parentReactor.getOutputIndex(portName) < 0) {
          return emitOpError("source '")
                 << ref << "' is not an output of this reactor";
        }
      } else {
        if (parentReactor.getInputIndex(portName) < 0) {
          return emitOpError("destination '")
                 << ref << "' is not an input of this reactor";
        }
      }
    } else {
      // Nested reference like @s::@out
      auto instanceName = ref.getRootReference();
      auto portName = nestedRefs[0].getAttr().getValue();

      // Find instance
      auto *instanceOp =
          mlir::SymbolTable::lookupSymbolIn(parentReactor, instanceName);
      if (!instanceOp) {
        return emitOpError("instance '@")
               << instanceName.getValue() << "' not found";
      }

      auto instance = dyn_cast<InstanceOp>(instanceOp);
      if (!instance) {
        return emitOpError("'@")
               << instanceName.getValue() << "' is not an instance";
      }

      // Find reactor type
      auto reactorTypeName = instance.getReactorTypeAttr();
      auto *reactorOp =
          mlir::SymbolTable::lookupSymbolIn(moduleOp, reactorTypeName);
      if (!reactorOp) {
        return emitOpError("reactor '@")
               << reactorTypeName.getValue() << "' not found";
      }

      auto reactor = dyn_cast<ReactorOp>(reactorOp);
      if (!reactor) {
        return emitOpError("'@")
               << reactorTypeName.getValue() << "' is not a reactor";
      }

      // Check port exists in reactor's signature
      if (isSource) {
        if (reactor.getOutputIndex(portName) < 0) {
          return emitOpError("source port '@")
                 << portName << "' is not an output of reactor '@"
                 << reactorTypeName.getValue() << "'";
        }
      } else {
        if (reactor.getInputIndex(portName) < 0) {
          return emitOpError("destination port '@")
                 << portName << "' is not an input of reactor '@"
                 << reactorTypeName.getValue() << "'";
        }
      }
    }

    return success();
  };

  if (failed(resolvePortRef(sourceRef, /*isSource=*/true))) {
    return failure();
  }

  if (failed(resolvePortRef(destRef, /*isSource=*/false))) {
    return failure();
  }

  return success();
}

void ReactorOp::print(OpAsmPrinter &p) {
  // Print reactor name
  p << " @" << getSymName();

  auto funcType = getFunctionType();
  auto inputTypes = funcType.getInputs();
  auto outputTypes = funcType.getResults();
  auto inputNamesAttr = getInputNames();
  auto outputNamesAttr = getOutputNames();

  // Print inputs: (%in0: type, ...)
  p << "(";
  for (unsigned i = 0; i < inputTypes.size(); ++i) {
    if (i > 0)
      p << ", ";
    p << "%" << mlir::cast<StringAttr>(inputNamesAttr[i]).getValue();
    p << ": " << inputTypes[i];
  }
  p << ")";

  // Print outputs: -> (%out0: type, ...)
  p << " -> (";
  for (unsigned i = 0; i < outputTypes.size(); ++i) {
    if (i > 0)
      p << ", ";
    p << "%" << mlir::cast<StringAttr>(outputNamesAttr[i]).getValue();
    p << ": " << outputTypes[i];
  }
  p << ")";

  // Print attributes (excluding known ones)
  SmallVector<StringRef> elidedAttrs = {"sym_name", "function_type",
                                        "input_names", "output_names"};
  p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);

  // Print body
  p << " ";
  p.printRegion(getBody(), /*printEntryBlockArgs=*/false);
}

//===----------------------------------------------------------------------===//
// ReactionOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

ParseResult ReactionOp::parse(OpAsmParser &parser, OperationState &result) {
  SmallVector<Attribute> triggers;
  SmallVector<Attribute> sources;
  SmallVector<Attribute> effects;

  // Parse triggers: (@t1, @t2, ...)
  if (parser.parseLParen())
    return failure();

  if (failed(parser.parseOptionalRParen())) {
    do {
      SymbolRefAttr trigger;
      if (parser.parseAttribute(trigger))
        return failure();
      triggers.push_back(trigger);
    } while (succeeded(parser.parseOptionalComma()));

    if (parser.parseRParen())
      return failure();
  }

  result.addAttribute("triggers",
                      ArrayAttr::get(parser.getContext(), triggers));

  // Parse optional sources: uses (@s1, @s2, ...)
  if (succeeded(parser.parseOptionalKeyword("uses"))) {
    if (parser.parseLParen())
      return failure();

    if (failed(parser.parseOptionalRParen())) {
      do {
        SymbolRefAttr source;
        if (parser.parseAttribute(source))
          return failure();
        sources.push_back(source);
      } while (succeeded(parser.parseOptionalComma()));

      if (parser.parseRParen())
        return failure();
    }

    result.addAttribute("sources",
                        ArrayAttr::get(parser.getContext(), sources));
  }

  // Parse optional effects: -> (@e1, @e2, ...) or -> @e
  if (succeeded(parser.parseOptionalArrow())) {
    // Try parsing with parentheses first
    if (succeeded(parser.parseOptionalLParen())) {
      if (failed(parser.parseOptionalRParen())) {
        do {
          SymbolRefAttr effect;
          if (parser.parseAttribute(effect))
            return failure();
          effects.push_back(effect);
        } while (succeeded(parser.parseOptionalComma()));

        if (parser.parseRParen())
          return failure();
      }
    } else {
      // Single effect without parentheses: -> @out
      SymbolRefAttr effect;
      if (parser.parseAttribute(effect))
        return failure();
      effects.push_back(effect);
    }

    result.addAttribute("effects",
                        ArrayAttr::get(parser.getContext(), effects));
  }

  // Parse optional attributes
  if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
    return failure();

  // Parse body region
  auto *body = result.addRegion();
  if (parser.parseRegion(*body, /*arguments=*/{}))
    return failure();

  // Ensure body has at least one block
  if (body->empty())
    body->emplaceBlock();

  return success();
}
// Custom printer for ReactionOp to match the custom syntax
void ReactionOp::print(OpAsmPrinter &p) {
  // Print triggers: (@t1, @t2, ...)
  p << "(";
  auto triggers = getTriggers();
  for (unsigned i = 0; i < triggers.size(); ++i) {
    if (i > 0)
      p << ", ";
    p.printAttribute(triggers[i]);
  }
  p << ")";

  // Print sources if present: uses (@s1, @s2, ...)
  if (auto sources = getSources()) {
    p << " uses (";
    for (unsigned i = 0; i < sources->size(); ++i) {
      if (i > 0)
        p << ", ";
      p.printAttribute((*sources)[i]);
    }
    p << ")";
  }

  // Print effects if present: -> (@e1, @e2, ...) or -> @e
  if (auto effects = getEffects()) {
    p << " -> ";
    if (effects->size() == 1) {
      p.printAttribute((*effects)[0]);
    } else {
      p << "(";
      for (unsigned i = 0; i < effects->size(); ++i) {
        if (i > 0)
          p << ", ";
        p.printAttribute((*effects)[i]);
      }
      p << ")";
    }
  }

  // Print optional attributes
  SmallVector<StringRef> elidedAttrs = {"triggers", "sources", "effects"};
  p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);

  // Print body
  p << " ";
  p.printRegion(getBody(), /*printEntryBlockArgs=*/false);
}

//===----------------------------------------------------------------------===//
// TimerOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

// Helper to normalize time unit to canonical form
static std::string normalizeTimeUnit(StringRef unit) {
  // Nanoseconds
  if (unit == "ns" || unit == "nsec" || unit == "nsecs")
    return "nsec";
  // Microseconds
  if (unit == "us" || unit == "usec" || unit == "usecs")
    return "usec";
  // Milliseconds
  if (unit == "ms" || unit == "msec" || unit == "msecs")
    return "msec";
  // Seconds
  if (unit == "s" || unit == "sec" || unit == "secs" || unit == "second" ||
      unit == "seconds")
    return "sec";
  // Minutes
  if (unit == "min" || unit == "minute" || unit == "mins" || unit == "minutes")
    return "min";
  // Hours
  if (unit == "h" || unit == "hour" || unit == "hours")
    return "hour";
  // Days
  if (unit == "d" || unit == "day" || unit == "days")
    return "day";
  // Weeks
  if (unit == "week" || unit == "weeks")
    return "week";

  return ""; // Invalid unit
}

// Helper to parse time value with unit: "100 msec" or "0"
static ParseResult parseTimeValue(OpAsmParser &parser, int64_t &value,
                                  std::string &unit) {
  if (parser.parseInteger(value))
    return failure();

  // Try to parse optional unit
  StringRef unitStr;
  if (succeeded(parser.parseOptionalKeyword(&unitStr))) {
    // Normalize and validate unit
    std::string normalized = normalizeTimeUnit(unitStr);
    if (normalized.empty()) {
      return parser.emitError(parser.getCurrentLocation(),
                              "invalid time unit '")
             << unitStr
             << "', expected one of: ns, nsec, us, usec, ms, msec, s, sec, "
                "min, minute, h, hour, d, day, week";
    }
    unit = normalized;
  } else {
    // Default unit is nanoseconds
    unit = "nsec";
  }

  return success();
}

// Helper to print time value with unit
static void printTimeValue(OpAsmPrinter &p, int64_t value, StringRef unit) {
  p << value;
  if (unit != "nsec") {
    p << " " << unit;
  }
}

ParseResult TimerOp::parse(OpAsmParser &parser, OperationState &result) {
  StringAttr nameAttr;
  int64_t offsetValue, periodValue;
  std::string offsetUnit, periodUnit;

  // Parse timer name: @name
  if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(),
                             result.attributes))
    return failure();

  // Parse (offset, period)
  if (parser.parseLParen())
    return failure();

  if (parseTimeValue(parser, offsetValue, offsetUnit))
    return failure();

  if (parser.parseComma())
    return failure();

  if (parseTimeValue(parser, periodValue, periodUnit))
    return failure();

  if (parser.parseRParen())
    return failure();

  // Add attributes
  result.addAttribute("offset",
                      parser.getBuilder().getI64IntegerAttr(offsetValue));
  result.addAttribute("period",
                      parser.getBuilder().getI64IntegerAttr(periodValue));
  result.addAttribute("offset_unit",
                      parser.getBuilder().getStringAttr(offsetUnit));
  result.addAttribute("period_unit",
                      parser.getBuilder().getStringAttr(periodUnit));

  // Parse optional attributes
  if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
    return failure();

  return success();
}

void TimerOp::print(OpAsmPrinter &p) {
  p << " @" << getSymName();
  p << "(";
  printTimeValue(p, getOffset(), getOffsetUnit());
  p << ", ";
  printTimeValue(p, getPeriod(), getPeriodUnit());
  p << ")";

  // Print optional attributes (excluding known ones)
  SmallVector<StringRef> elidedAttrs = {"sym_name", "offset", "period",
                                        "offset_unit", "period_unit"};
  p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// DelayOp
//===----------------------------------------------------------------------===//

LogicalResult DelayOp::verify() {
  // Similar to ConnectionOp - verify source and destination exist
  return success();
}

//===----------------------------------------------------------------------===//
// ActionOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

ParseResult ActionOp::parse(OpAsmParser &parser, OperationState &result) {
  StringAttr nameAttr;

  // Parse action name: @name
  if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(),
                             result.attributes))
    return failure();

  // Parse kind: logical or physical
  StringRef kindStr;
  if (parser.parseKeyword(&kindStr))
    return failure();

  if (kindStr != "logical" && kindStr != "physical") {
    return parser.emitError(parser.getCurrentLocation(),
                            "expected 'logical' or 'physical'");
  }
  result.addAttribute("kind", parser.getBuilder().getStringAttr(kindStr));

  // Parse optional min_delay
  if (succeeded(parser.parseOptionalKeyword("min_delay"))) {
    if (parser.parseEqual())
      return failure();

    int64_t minDelay;
    if (parser.parseInteger(minDelay))
      return failure();

    result.addAttribute("min_delay",
                        parser.getBuilder().getI64IntegerAttr(minDelay));
  }

  // Parse optional type: : i32
  Type type;
  if (succeeded(parser.parseOptionalColon())) {
    if (parser.parseType(type))
      return failure();
    result.addAttribute("type", TypeAttr::get(type));
  }

  // Parse optional attributes
  if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
    return failure();

  return success();
}

void ActionOp::print(OpAsmPrinter &p) {
  p << " @" << getSymName();
  p << " " << getKind();

  if (auto minDelay = getMinDelay()) {
    p << " min_delay = " << *minDelay;
  }

  if (auto type = getType()) {
    p << " : " << *type;
  }

  // Print optional attributes (excluding known ones)
  SmallVector<StringRef> elidedAttrs = {"sym_name", "kind", "type",
                                        "min_delay"};
  p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// ActionOp
//===----------------------------------------------------------------------===//

LogicalResult ActionOp::verify() {
  auto kindStr = getKind();
  if (kindStr != "logical" && kindStr != "physical") {
    return emitOpError("kind must be 'logical' or 'physical', got '")
           << kindStr << "'";
  }
  return success();
}

//===----------------------------------------------------------------------===//
// StateOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

ParseResult StateOp::parse(OpAsmParser &parser, OperationState &result) {
  StringAttr nameAttr;
  Type type;

  // Parse state name: @name
  if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(),
                             result.attributes))
    return failure();

  // Parse type: : i32
  if (parser.parseColon() || parser.parseType(type))
    return failure();

  result.addAttribute("type", TypeAttr::get(type));

  // Parse optional initial value: = 0
  if (succeeded(parser.parseOptionalEqual())) {
    Attribute initAttr;
    if (parser.parseAttribute(initAttr, type))
      return failure();
    result.addAttribute("init", initAttr);
  }

  // Parse optional attributes
  if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
    return failure();

  return success();
}

void StateOp::print(OpAsmPrinter &p) {
  p << " @" << getSymName();
  p << " : " << getType();

  if (auto init = getInit()) {
    p << " = ";
    p.printAttributeWithoutType(*init);
  }

  // Print optional attributes (excluding known ones)
  SmallVector<StringRef> elidedAttrs = {"sym_name", "type", "init"};
  p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// ScheduleOp
//===----------------------------------------------------------------------===//

LogicalResult ScheduleOp::verify() {
  auto actionRef = getActionAttr();

  auto reactor = getOperation()->getParentOfType<ReactorOp>();
  if (!reactor) {
    return emitOpError("must be inside a reactor");
  }

  auto *actionOp = mlir::SymbolTable::lookupSymbolIn(reactor, actionRef);
  if (!actionOp) {
    return emitOpError("references undefined action '")
           << actionRef.getValue() << "'";
  }

  if (!isa<ActionOp>(actionOp)) {
    return emitOpError("'") << actionRef.getValue() << "' is not an action";
  }

  return success();
}

//===----------------------------------------------------------------------===//
// LoadOp - reads state or action (symbol reference)
//===----------------------------------------------------------------------===//

LogicalResult LoadOp::verify() {
  auto ref = getRefAttr();

  auto reactor = getOperation()->getParentOfType<ReactorOp>();
  if (!reactor) {
    return emitOpError("must be inside a reactor");
  }

  auto *targetOp = mlir::SymbolTable::lookupSymbolIn(reactor, ref);
  if (!targetOp) {
    return emitOpError("references undefined state/action '")
           << ref.getValue() << "'";
  }

  // LoadOp is for state and action only
  if (!isa<StateOp, ActionOp>(targetOp)) {
    return emitOpError("'")
           << ref.getValue() << "' must be a state variable or action";
  }

  return success();
}

//===----------------------------------------------------------------------===//
// StoreOp - writes to state (symbol reference)
//===----------------------------------------------------------------------===//

LogicalResult StoreOp::verify() {
  auto ref = getRefAttr();

  auto reactor = getOperation()->getParentOfType<ReactorOp>();
  if (!reactor) {
    return emitOpError("must be inside a reactor");
  }

  auto *stateOp = mlir::SymbolTable::lookupSymbolIn(reactor, ref);
  if (!stateOp) {
    return emitOpError("references undefined state '") << ref.getValue() << "'";
  }

  if (!isa<StateOp>(stateOp)) {
    return emitOpError("'") << ref.getValue() << "' must be a state variable";
  }

  return success();
}

//===----------------------------------------------------------------------===//
// LogOp
//===----------------------------------------------------------------------===//

LogicalResult LogOp::verify() {
  auto levelStr = getLevel();
  if (levelStr != "debug" && levelStr != "info" && levelStr != "warn" &&
      levelStr != "error") {
    return emitOpError(
               "level must be 'debug', 'info', 'warn', or 'error', got '")
           << levelStr << "'";
  }
  return success();
}

//===----------------------------------------------------------------------===//
// PresentActionOp
//===----------------------------------------------------------------------===//

LogicalResult PresentActionOp::verify() {
  auto actionRef = getActionAttr();

  auto reactor = getOperation()->getParentOfType<ReactorOp>();
  if (!reactor) {
    return emitOpError("must be inside a reactor");
  }

  auto *actionOp = mlir::SymbolTable::lookupSymbolIn(reactor, actionRef);
  if (!actionOp) {
    return emitOpError("references undefined action '")
           << actionRef.getValue() << "'";
  }

  if (!isa<ActionOp>(actionOp)) {
    return emitOpError("'") << actionRef.getValue() << "' must be an action";
  }

  return success();
}

//===----------------------------------------------------------------------===//
// TableGen generated code
//===----------------------------------------------------------------------===//

#define GET_OP_CLASSES
#include "Dialect/lf/IR/LFOps.cpp.inc"

void LFDialect::registerOps() {
  addOperations<
#define GET_OP_LIST
#include "Dialect/lf/IR/LFOps.cpp.inc"
      >();
}
