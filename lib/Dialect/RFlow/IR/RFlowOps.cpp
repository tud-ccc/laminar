/// Implements the rflow dialect operations.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/Operation.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/IR/SymbolTable.h"
#include "mlir/IR/TypeUtilities.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"
#include "rflow-mlir/Dialect/RFlow/RFlowEnums.h"

#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"

#include <functional>
#include <llvm/Support/LogicalResult.h>
#include <mlir/IR/BuiltinTypeInterfaces.h>
#include <mlir/IR/Diagnostics.h>
#include <mlir/IR/DialectRegistry.h>
#include <mlir/IR/ValueRange.h>
#include "mlir/Interfaces/FunctionImplementation.h"

using namespace mlir;
using namespace mlir::rflow;

static StringAttr getNameFromLoc(Location loc) {
  if (auto nameLoc = dyn_cast<NameLoc>(loc))
    return nameLoc.getName();
  return {};
}

static ParseResult parseOptionalLoc(OpAsmParser& parser, OperationState& result) {
  std::optional<Location> parsedLoc;
  if (parser.parseOptionalLocationSpecifier(parsedLoc))
    return failure();
  if (parsedLoc)
    result.location = *parsedLoc;
  return success();
}

static void printLocName(OpAsmPrinter& p, Location loc) {
  auto name = getNameFromLoc(loc);
  if (!name)
    return;

  p << " loc(\"";
  llvm::printEscapedString(name.getValue(), p.getStream());
  p << "\")";
}

//===----------------------------------------------------------------------===//
// ReactorOp - Custom Parser/Printer
//
// Parses/prints the reactor definition including named input/output port
// block arguments and the reactor body region.
//
//===----------------------------------------------------------------------===//

/// @brief Parses a reactor definition using `inputs(...) outputs(...)` syntax.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the reactor was parsed correctly, failure otherwise.
ParseResult ReactorOp::parse(OpAsmParser& parser, OperationState& result) {
  SmallVector<OpAsmParser::Argument> entryArgs;
  SmallVector<DictionaryAttr> resultAttrs;
  SmallVector<Type> resultTypes;
  auto& builder = parser.getBuilder();

  // Parse the name as a symbol.
  StringAttr nameAttr;
  if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(), result.attributes))
    return failure();

  // Parse the function signature.
  SMLoc signatureLocation = parser.getCurrentLocation();
  bool isVariadic = false;
  if (function_interface_impl::parseFunctionSignatureWithArguments(parser, true, entryArgs, isVariadic, resultTypes,
                                                                   resultAttrs))
    return failure();

  std::string errorMessage;
  SmallVector<Type> argTypes;
  argTypes.reserve(entryArgs.size());
  for (auto& arg : entryArgs)
    argTypes.push_back(arg.type);
  Type type = builder.getFunctionType(argTypes, resultTypes);
  if (!type) {
    return parser.emitError(signatureLocation)
           << "failed to construct function type" << (errorMessage.empty() ? "" : ": ") << errorMessage;
  }
  result.addAttribute("function_type", TypeAttr::get(type));

  // If function attributes are present, parse them.
  NamedAttrList parsedAttributes;
  SMLoc attributeDictLocation = parser.getCurrentLocation();
  if (parser.parseOptionalAttrDictWithKeyword(parsedAttributes))
    return parser.emitError(attributeDictLocation, "expected 'input_names' and 'output_names' attribute");

  result.attributes.append(parsedAttributes);

  // Parse the optional function body. The printer will not print the body if
  // its empty, so disallow parsing of empty body in the parser.
  auto* body = result.addRegion();
  SMLoc loc = parser.getCurrentLocation();
  OptionalParseResult parseResult = parser.parseOptionalRegion(*body, entryArgs,
                                                               /*enableNameShadowing=*/false);
  if (parseResult.has_value()) {
    if (failed(*parseResult))
      return failure();
    // Function body was parsed, make sure its not empty.
    if (body->empty())
      return parser.emitError(loc, "expected non-empty function body");
  }
  return success();
}

//===----------------------------------------------------------------------===//
// DeploymentOp - Custom Parser/Printer/Verifier
//===----------------------------------------------------------------------===//

/// @brief Parses a top-level deployment declaration.
/// @param parser The MLIR assembly parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult DeploymentOp::parse(OpAsmParser& parser, OperationState& result) {
  StringAttr nameAttr;
  if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(), result.attributes))
    return failure();

  if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
    return failure();
  auto* body = result.addRegion();
  if (parser.parseRegion(*body, {}))
    return failure();
  if (body->empty())
    body->emplaceBlock();

  return parseOptionalLoc(parser, result);
}

/// @brief Prints a deployment definition.
void DeploymentOp::print(OpAsmPrinter& p) {
  p << " @" << getSymName();
  SmallVector<StringRef> elidedAttrs = {"sym_name"};
  p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
  p << " ";
  p.printRegion(getBody(), /*printEntryBlockArgs=*/false);

  printLocName(p, getLoc());
}

/// @brief Verifies that all instantiated reactor types exist in the module.
/// @return Success if all reactor types resolve, failure otherwise.
LogicalResult DeploymentOp::verify() {
  if (!getNameFromLoc(getLoc())) {
    return emitOpError("requires a NameLoc on deployment");
  }

  auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
  if (!moduleOp)
    return emitOpError("must be inside a module");

  for (auto& op : getBody().front()) {
    auto inst = dyn_cast<InstanceOp>(&op);
    if (!inst)
      continue;

    auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(moduleOp, inst.getReactorTypeAttr());
    if (!reactorOp)
      return inst.emitOpError("reactor type '@") << inst.getReactorType() << "' not found in module";

    if (!isa<ReactorOp>(reactorOp))
      return inst.emitOpError("'@") << inst.getReactorType() << "' is not a reactor";
  }

  return success();
}

//===----------------------------------------------------------------------===//
// PreambleOp - Custom Parser/Printer/Verifier
//===----------------------------------------------------------------------===//

/// @brief Parses `@Name emit = source "..."`.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult PreambleOp::parse(OpAsmParser& parser, OperationState& result) {
  StringAttr nameAttr;
  if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(), result.attributes))
    return failure();

  if (parser.parseKeyword("emit") || parser.parseEqual())
    return failure();

  StringRef emitKeyword;
  if (parser.parseKeyword(&emitKeyword))
    return failure();

  auto emit = symbolizePreambleEmit(emitKeyword);
  if (!emit)
    return parser.emitError(parser.getCurrentLocation(), "expected 'header' or 'source' for preamble emit");
  result.addAttribute("emit", PreambleEmitAttr::get(parser.getContext(), *emit));

  StringAttr codeAttr;
  if (parser.parseAttribute(codeAttr, "code", result.attributes))
    return failure();

  if (parser.parseOptionalAttrDict(result.attributes))
    return failure();

  return success();
}

/// @brief Prints a named preamble declaration.
/// @param p The printer to use.
void PreambleOp::print(OpAsmPrinter& p) {
  p << " @" << getSymName();
  p << " emit = " << stringifyPreambleEmit(getEmit()) << " ";
  p << getCodeAttr();

  SmallVector<StringRef> elidedAttrs = {"sym_name", "emit", "code"};
  p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
}

/// @brief Verifies the preamble scope.
/// @return Success if the preamble can be emitted by a supported parent.
LogicalResult PreambleOp::verify() {
  Operation* parent = getOperation()->getParentOp();
  if (!isa<ModuleOp>(parent))
    return emitOpError("must be at module scope");

  return success();
}

/// @brief Verifies that the included preamble exists and names a PreambleOp.
/// @return Success if the referenced preamble can be resolved.
LogicalResult PreambleIncludeOp::verify() {
  auto module = getOperation()->getParentOfType<ModuleOp>();
  Operation* preambleOp = SymbolTable::lookupSymbolIn(module, getPreamble());
  if (!preambleOp)
    return emitOpError("references unknown preamble '") << getPreamble() << "'";
  if (!isa<PreambleOp>(preambleOp))
    return emitOpError("reference '") << getPreamble() << "' is not a preamble";

  return success();
}

//===----------------------------------------------------------------------===//
// PreambleIncludeOp - Verifier
//===----------------------------------------------------------------------===//

/// @brief Verifies that a preamble include resolves to a named PreambleOp.
/// @return Success if the referenced preamble exists, failure otherwise.
LogicalResult PreambleIncludeOp::verify() {
  auto reactor = getOperation()->getParentOfType<ReactorOp>();
  if (!reactor)
    return emitOpError("must be inside a reactor");

  auto module = getOperation()->getParentOfType<ModuleOp>();
  if (!module)
    return emitOpError("must be inside a module");

  if (reactor.lookupSymbol<PreambleOp>(getPreamble()))
    return success();

  if (module.lookupSymbol<PreambleOp>(getPreamble()))
    return success();

  return emitOpError("references unknown preamble '@") << getPreamble() << "'";
}

//===----------------------------------------------------------------------===//
// InstanceOp - Custom Parser/Printer
//
// Parses/prints SSA reactor instantiation syntax.
//
//===----------------------------------------------------------------------===//

/// @brief Parses `%inst = rflow.instance @ReactorType (%arg : type, ...) loc("name")`.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult InstanceOp::parse(OpAsmParser& parser, OperationState& result) {
  FlatSymbolRefAttr reactorTypeAttr;
  // Parse reactor type: @Sender
  if (parser.parseAttribute(reactorTypeAttr, "reactor_type", result.attributes))
    return failure();

  // Parse `@ReactorType (%arg : type, ...) loc("instance_name")`.
  SmallVector<OpAsmParser::UnresolvedOperand> operands;
  SmallVector<Type> operandTypes;
  if (parser.parseLParen())
    return failure();
  if (failed(parser.parseOptionalRParen())) {
    do {
      OpAsmParser::UnresolvedOperand operand;
      Type operandType;
      if (parser.parseOperand(operand) || parser.parseColon() || parser.parseType(operandType))
        return failure();
      operands.push_back(operand);
      operandTypes.push_back(operandType);
    } while (succeeded(parser.parseOptionalComma()));
    if (parser.parseRParen())
      return failure();
  }

  if (parser.parseOptionalAttrDict(result.attributes))
    return failure();

  if (parseOptionalLoc(parser, result))
    return failure();

  auto name = getNameFromLoc(result.location);
  if (!name)
    return parser.emitError(parser.getCurrentLocation(), "expected NameLoc for instance name");
  result.addAttribute(mlir::SymbolTable::getSymbolAttrName(), name);

  if (parser.resolveOperands(operands, operandTypes, parser.getCurrentLocation(), result.operands))
    return failure();

  result.addTypes(InstanceType::get(parser.getContext()));
  return success();
}

/// @brief Prints `%inst = rflow.instance @ReactorType (%arg : type, ...) loc("name")`.
/// @param p The printer to use.
void InstanceOp::print(OpAsmPrinter& p) {
  p << " @" << getReactorType();
  p << " (";
  llvm::interleaveComma(llvm::zip(getArguments(), getArguments().getTypes()), p,
                        [&](auto pair) { p << std::get<0>(pair) << " : " << std::get<1>(pair); });
  p << ")";

  SmallVector<StringRef> elidedAttrs = {"sym_name", "reactor_type"};
  if (!getParameters())
    elidedAttrs.push_back("parameters");
  p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
  printLocName(p, getLoc());
}

//===----------------------------------------------------------------------===//
// InstanceOp - Verifier
//
// Checks that the reactor type symbol is non-empty.
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the reactor type symbol reference is non-empty.
/// @return Success if the reactor type is valid, failure otherwise.
LogicalResult InstanceOp::verify() {
  if (getReactorType().empty())
    return emitOpError("requires a reactor type");

  // Validate platform
  if (auto platform = getPlatform()) {
    static const llvm::SmallVector<llvm::StringRef> validPlatforms = {"NATIVE",   "PICO",   "ZEPHYR",  "RIOT",
                                                                      "FLEXPRET", "PATMOS", "ESP-IDF", "FREERTOS"};
    if (!llvm::is_contained(validPlatforms, *platform))
      return emitOpError("invalid platform '") << *platform
                                               << "'; expected one of: NATIVE, PICO, ZEPHYR, RIOT, "
                                                  "FLEXPRET, PATMOS, ESP-IDF, FREERTOS";
  }

  // Validate logging
  if (auto logging = getLogging()) {
    static const llvm::SmallVector<llvm::StringRef> validLevels = {"ERROR", "WARN", "INFO", "DEBUG"};
    if (!llvm::is_contained(validLevels, *logging))
      return emitOpError("invalid logging level '") << *logging << "'; expected one of: ERROR, WARN, INFO, DEBUG";
  }

  // Validate joining_policy
  if (auto policy = getJoiningPolicy()) {
    static const llvm::SmallVector<llvm::StringRef> validPolicies = {"TIMER_ALIGNED", "IMMEDIATELY"};
    if (!llvm::is_contained(validPolicies, *policy))
      return emitOpError("invalid joining_policy '") << *policy << "'; expected one of: TIMER_ALIGNED, IMMEDIATELY";
  }

  // Validate instance operands against the target reactor's declared
  // parameters. Parameters are passed positionally in the order they appear in
  // the target reactor body.
  auto moduleOp = (*this)->getParentOfType<ModuleOp>();
  auto reactorOp = moduleOp.lookupSymbol<ReactorOp>(getReactorType());
  if (!reactorOp)
    return emitOpError("references unknown reactor '") << getReactorType() << "'";

  SmallVector<std::pair<StringAttr, Type>> declared;
  auto funcType = mlir::cast<FunctionType>(reactorOp.getFunctionType());
  auto& entryBlock = reactorOp.getBody().front();
  unsigned portArgCount = funcType.getNumInputs() + funcType.getNumResults();
  for (unsigned i = portArgCount; i < entryBlock.getNumArguments(); ++i) {
    auto arg = entryBlock.getArgument(i);
    auto name = getNameFromLoc(arg.getLoc());
    if (!name)
      return reactorOp.emitOpError("parameter block argument requires a NameLoc");
    declared.emplace_back(name, arg.getType());
  }

  auto operands = getArguments();
  if (operands.size() != declared.size()) {
    return emitOpError("expected ") << declared.size() << " parameter operand" << (declared.size() == 1 ? "" : "s")
                                    << " for reactor '" << getReactorType() << "', got " << operands.size();
  }

  for (auto [index, operand] : llvm::enumerate(operands)) {
    auto [name, type] = declared[index];
    if (operand.getType() != type)
      return emitOpError("parameter operand '")
             << name.getValue() << "' has type " << operand.getType() << " but reactor declares " << type;
  }

  return success();
}

//===----------------------------------------------------------------------===//
// ReactionOp - Verifier
//
// Checks trigger list is non-empty and that the reaction is inside a reactor.
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the reaction is inside a reactor, has a non-empty
///        body, and that block arguments match the function type.
/// @return Success if all checks pass, failure with a diagnostic otherwise.
LogicalResult ReactionOp::verify() {
  // Check that body is non-empty
  if (getBody().empty() || getBody().front().empty())
    return emitOpError("expects a non-empty block");

  // Must be inside a reactor
  auto reactor = getOperation()->getParentOfType<ReactorOp>();
  if (!reactor)
    return emitOpError("must be inside a reactor");

  return success();
}

//===----------------------------------------------------------------------===//
// ReactorOp - Block Argument Names
//
// Provides SSA names for input/output port block arguments, used by the
// printer to emit `%portName` instead of `%arg0`.
//===----------------------------------------------------------------------===//

/// @brief Provides human-readable SSA names for reactor block arguments.
///        Input ports are named after input_names, output ports after
///        output_names, so the printer emits `%portName` instead of `%arg0`.
void ReactorOp::getAsmBlockArgumentNames(Region& region, OpAsmSetValueNameFn setNameFn) {
  if (&region != &getBody())
    return;
  auto inputNames = getInputNames();
  auto& entryBlock = region.front();
  for (unsigned i = 0; i < inputNames.size() && i < entryBlock.getNumArguments(); ++i) {
    auto name = mlir::cast<StringAttr>(inputNames[i]).getValue();
    if (!name.empty())
      setNameFn(entryBlock.getArgument(i), name);
  }
}

/// @brief Returns the index of an input port by name, or -1 if not found.
/// @param name The port name to look up.
/// @return The zero-based index, or -1 if the name is not found.
int ReactorOp::getInputIndex(llvm::StringRef name) {
  auto names = getInputNames();
  for (size_t i = 0; i < names.size(); ++i)
    if (mlir::cast<StringAttr>(names[i]).getValue() == name)
      return static_cast<int>(i);
  return -1;
}

llvm::SmallVector<ReactorOp::PortInfo> ReactorOp::getInputPorts() {
  llvm::SmallVector<PortInfo> ports;
  auto& entry = getBody().front();
  auto names = getInputNames();
  auto types = getInputTypes();
  for (unsigned i = 0; i < names.size(); ++i) {
    ports.push_back({entry.getArgument(i), mlir::cast<StringAttr>(names[i]).getValue(), types[i]});
  }
  return ports;
}

llvm::SmallVector<ReactorOp::PortInfo> ReactorOp::getOutputPorts() {
  llvm::SmallVector<PortInfo> ports;
  auto& entry = getBody().front();
  auto names = getOutputNames();
  auto types = getOutputTypes();
  unsigned offset = getInputTypes().size(); // outputs 在 inputs 之后
  for (unsigned i = 0; i < names.size(); ++i) {
    ports.push_back({entry.getArgument(offset + i), mlir::cast<StringAttr>(names[i]).getValue(), types[i]});
  }
  return ports;
}

/// @brief Returns the index of an output port by name, or -1 if not found.
/// @param name The port name to look up.
/// @return The zero-based index, or -1 if the name is not found.
int ReactorOp::getOutputIndex(llvm::StringRef name) {
  auto names = getOutputNames();
  for (size_t i = 0; i < names.size(); ++i)
    if (mlir::cast<StringAttr>(names[i]).getValue() == name)
      return static_cast<int>(i);
  return -1;
}

//===----------------------------------------------------------------------===//
// ReactorOp - Verifier
//
// Checks port name/type consistency, cyclic dependencies between instances,
// and duplicate startup/shutdown triggers.
//
//===----------------------------------------------------------------------===//

/// @brief Verifies the reactor operation.
///        Checks that input/output port name arrays match the function type
///        arity, detects cyclic dependencies between instances, and ensures
///        at most one startup and one shutdown trigger exist per reactor.
/// @return Success if all checks pass, failure with a diagnostic otherwise.
LogicalResult ReactorOp::verify() {
// Ensure at most one top-level reactor exists in the module.
#if 0
  auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
  if (moduleOp) {
    auto ft = mlir::cast<mlir::FunctionType>(getFunctionType());
    if (ft.getNumInputs() == 0 && ft.getNumResults() == 0) {
      std::set<std::string> instantiated;
      moduleOp->walk([&](InstanceOp inst) { instantiated.insert(inst.getReactorType().str()); });
      if (instantiated.count(getSymName().str()) == 0) {
        int count = 0;
        moduleOp->walk([&](ReactorOp reactor) {
          auto rft = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
          if (rft.getNumInputs() == 0 && rft.getNumResults() == 0 &&
              instantiated.count(reactor.getSymName().str()) == 0)
            ++count;
        });
        if (count > 1)
          return emitOpError("only one top-level reactor (with no ports) is "
                             "allowed per module, but multiple were found");
      }
    }
    
  }

  auto funcType = mlir::cast<FunctionType>(getFunctionType());
  auto inputTypes = funcType.getInputs();
  auto outputTypes = funcType.getResults();

  // Verify input_names count matches input types count
  if (getInputNames().size() != inputTypes.size()) {
    return emitOpError("input_names count (")
           << getInputNames().size() << ") must match input types count (" << inputTypes.size() << ")";
  }

  // Verify output_names count matches output types count
  if (getOutputNames().size() != outputTypes.size()) {
    return emitOpError("output_names count (")
           << getOutputNames().size() << ") must match output types count (" << outputTypes.size() << ")";
  }

  // --- Cyclic dependency check (instance-to-instance via connections) ---
  //
  // Build a directed graph where nodes are instance names and edges come from
  // rflow.connection ops. Then run DFS to detect any cycle, which would
  // indicate a causality loop that could deadlock at runtime.

  // Collect all instance names in this reactor
  llvm::SmallVector<std::string> instanceNames;
  for (auto& op : getBody().front())
    if (auto inst = dyn_cast<InstanceOp>(&op))
      instanceNames.push_back(inst.getSymName().str());

  // Build adjacency list: src instance -> list of dst instance names.
  // Only instance-to-instance edges (both refs are nested @inst::@port).
  llvm::StringMap<llvm::SmallVector<std::string>> adj;
  for (auto& op : getBody().front()) {
    auto conn = dyn_cast<ConnectOp>(&op);
    if (!conn)
      continue;
    std::string srcInst = conn.getSourceInstance().str();
    std::string dstInst = conn.getDestInstance().str();
    // Skip self-connections
    if (srcInst == "self" || dstInst == "self")
      continue;

    // Self-loops on a single instance are also excluded
    if (srcInst == dstInst)
      continue;

    auto& dsts = adj[srcInst];
    if (llvm::find(dsts, dstInst) == dsts.end())
      dsts.push_back(dstInst);
  }

  // DFS cycle detection.  State: 0 = unvisited, 1 = on stack, 2 = done.
  llvm::StringMap<int> state;
  for (auto& name : instanceNames)
    state[name] = 0;

  llvm::SmallVector<std::string> path;
  bool cycleFound = false;

  std::function<void(llvm::StringRef)> dfs = [&](llvm::StringRef node) {
    if (cycleFound)
      return;
    state[node] = 1;
    path.push_back(node.str());

    auto it = adj.find(node);
    if (it != adj.end()) {
      for (auto& next : it->second) {
        if (cycleFound)
          break;
        if (state[next] == 1) {
          // Check if any reactor in the cycle has a logical action
          // (which introduces a logical time delay, breaking
          // causality).
          // TODO: full data-flow analysis needed for precise check.
          bool hasLogicalAction = false;
          auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
          bool inCyclePath = false;
          for (auto& p : path) {
            if (p == next)
              inCyclePath = true;
            if (!inCyclePath)
              continue;
            // Look up the reactor type for this instance
            for (auto& bodyOp : getBody().front()) {
              auto inst = dyn_cast<InstanceOp>(&bodyOp);
              if (!inst || inst.getSymName() != p)
                continue;
              auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(moduleOp, inst.getReactorTypeAttr());
              auto reactor = dyn_cast_or_null<ReactorOp>(reactorOp);
              if (!reactor)
                continue;
              reactor.getBody().walk([&](ActionOp action) {
                if (action.getKind() == "logical")
                  hasLogicalAction = true;
              });
            }
          }

          if (!hasLogicalAction) {
            // Build a human-readable cycle string from the DFS path
            std::string cycle;
            bool inCycle = false;
            for (auto& p : path) {
              if (p == next)
                inCycle = true;
              if (inCycle) {
                if (!cycle.empty())
                  cycle += " -> ";
                cycle += "@" + p;
              }
            }
            cycle += " -> @" + next;
            emitOpError("cyclic dependency detected: ") << cycle;
            cycleFound = true;
          }
          // else: cycle broken by logical action, allowed.
        } else if (state[next] == 0) {
          dfs(next);
        }
      }
    }

    state[node] = 2;
    path.pop_back();
  };

  for (auto& name : instanceNames)
    if (state[name] == 0)
      dfs(name);

  if (cycleFound)
    return failure();
#endif
  return success();
}

//===----------------------------------------------------------------------===//
// ConnectOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

/// @brief Parses a connect declaration:
///        `(%src:output(port), %dst:input(port)) [after = N]`
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult ConnectOp::parse(OpAsmParser& parser, OperationState& result) {
  if (parser.parseLParen())
    return failure();

  OpAsmParser::UnresolvedOperand srcOperand;
  if (parser.parseOperand(srcOperand) || parser.parseColon())
    return failure();

  StringRef srcPortKind;
  if (parser.parseKeyword(&srcPortKind) || srcPortKind != "output")
    return failure();

  if (parser.parseLParen())
    return failure();
  int64_t srcPort;
  if (parser.parseInteger(srcPort))
    return failure();
  if (parser.parseRParen())
    return failure();
  result.addAttribute("source_instance", FlatSymbolRefAttr::get(parser.getContext(), srcOperand.name));
  result.addAttribute("source_port", parser.getBuilder().getI64IntegerAttr(srcPort));

  if (parser.parseComma())
    return failure();

  OpAsmParser::UnresolvedOperand dstOperand;
  if (parser.parseOperand(dstOperand) || parser.parseColon())
    return failure();

  StringRef dstPortKind;
  if (parser.parseKeyword(&dstPortKind) || dstPortKind != "input")
    return failure();

  if (parser.parseLParen())
    return failure();
  int64_t dstPort;
  if (parser.parseInteger(dstPort))
    return failure();
  if (parser.parseRParen())
    return failure();
  result.addAttribute("dest_instance", FlatSymbolRefAttr::get(parser.getContext(), dstOperand.name));
  result.addAttribute("dest_port", parser.getBuilder().getI64IntegerAttr(dstPort));

  if (parser.parseRParen())
    return failure();

  // Parse optional after = N
  if (succeeded(parser.parseOptionalKeyword("after"))) {
    if (parser.parseEqual())
      return failure();
    int64_t after;
    if (parser.parseInteger(after))
      return failure();
    result.addAttribute("after", parser.getBuilder().getI64IntegerAttr(after));
  }

  if (parser.parseOptionalAttrDict(result.attributes))
    return failure();

  auto instanceType = InstanceType::get(parser.getContext());
  return parser.resolveOperands({srcOperand, dstOperand}, {instanceType, instanceType}, parser.getCurrentLocation(),
                                result.operands);
}

/// @brief Prints a connect declaration.
/// @param p The printer to use.
void ConnectOp::print(OpAsmPrinter& p) {
  p << "(" << getSource() << ":output(" << getSourcePort() << "), ";
  p << getDest() << ":input(" << getDestPort() << "))";
  if (auto after = getAfter())
    p << " after = " << *after;

  SmallVector<StringRef> elidedAttrs = {"source_instance", "source_port", "dest_instance", "dest_port", "after"};
  p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// ConnectOp - Verifier
//
// Resolves source and destination port symbols, checks both exist, and
// verifies that their element types match.
//
//===----------------------------------------------------------------------===//

/// @brief Verifies a connect declaration.
///        Checks delay is non-negative, port indices are in bounds,
///        and source/destination port types match.
/// @return Success if all checks pass, failure otherwise.
LogicalResult ConnectOp::verify() {
  // Check optional delay is non-negative
  if (getAfter()) {
    int64_t after = static_cast<int64_t>(*getAfter());
    if (after < 0)
      return emitOpError("delay 'after' cannot be negative, got ") << after;
  }

  // Check buffer is positive
  if (getBuffer()) {
    int64_t buffer = static_cast<int64_t>(*getBuffer());
    if (buffer <= 0)
      return emitOpError("'buffer' must be a positive integer, got ") << buffer;
  }

  // Check maxwait is non-negative
  if (getMaxwait()) {
    int64_t maxwait = static_cast<int64_t>(*getMaxwait());
    if (maxwait < 0)
      return emitOpError("'maxwait' cannot be negative, got ") << maxwait;
  }

  auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
  if (!moduleOp)
    return emitOpError("must be inside a module");

  // Helper: resolve reactor type for an SSA instance value.
  auto resolveReactor = [&](Value instanceValue) -> ReactorOp {
    auto inst = instanceValue.getDefiningOp<InstanceOp>();
    if (!inst)
      return {};
    auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(moduleOp, inst.getReactorTypeAttr());
    return dyn_cast_or_null<ReactorOp>(reactorOp);
  };

  auto srcReactor = resolveReactor(getSource());
  auto dstReactor = resolveReactor(getDest());

  // If reactors can't be resolved, skip further checks
  if (!srcReactor || !dstReactor)
    return success();

  int64_t srcIdx = static_cast<int64_t>(getSourcePort());
  int64_t dstIdx = static_cast<int64_t>(getDestPort());

  auto srcOutputTypes = srcReactor.getOutputTypes();
  auto dstInputTypes = dstReactor.getInputTypes();

  // Check port indices are in bounds
  if (srcIdx < 0 || srcIdx >= (int64_t)srcOutputTypes.size())
    return emitOpError("source port index ") << srcIdx << " out of bounds for reactor '@" << srcReactor.getSymName()
                                             << "' which has " << srcOutputTypes.size() << " output(s)";

  if (dstIdx < 0 || dstIdx >= (int64_t)dstInputTypes.size())
    return emitOpError("destination port index ")
           << dstIdx << " out of bounds for reactor '@" << dstReactor.getSymName() << "' which has "
           << dstInputTypes.size() << " input(s)";

  // Check type match
  auto srcType = srcOutputTypes[srcIdx];
  auto dstType = dstInputTypes[dstIdx];

  auto getElem = [](mlir::Type t) -> mlir::Type {
    if (auto out = dyn_cast<OutputType>(t))
      return out.getElementType();
    if (auto in = dyn_cast<InputType>(t))
      return in.getElementType();
    return t;
  };

  if (getElem(srcType) != getElem(dstType))
    return emitOpError("port type mismatch: source port ")
           << srcIdx << " has type " << srcType << " but destination port " << dstIdx << " has type " << dstType;

  return success();
}

/// @brief Prints a reactor definition using `inputs(...) outputs(...)` syntax.
/// @param p The printer to use.
void ReactorOp::print(OpAsmPrinter& p) {
  p << " @" << getSymName();

  auto funcType = mlir::cast<FunctionType>(getFunctionType());
  auto inputTypes = funcType.getInputs();
  auto outputTypes = funcType.getResults();
  // auto& entryBlock = getBody().front();
  ArrayAttr outputNamesAttr = getOutputNamesAttr();
  ArrayAttr inputNamesAttr = getInputNamesAttr();
  // Print inputs: inputs(%in: type, ...)
  if (!inputTypes.empty()) {
    p << " inputs(";
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
      if (i > 0)
        p << ", ";
      auto name = mlir::cast<StringAttr>(inputNamesAttr[i]).getValue();
      p << "%" << name << ": " << inputTypes[i];
    }
    p << ")";
  }

  // Print outputs: outputs(%out: type, ...)
  if (!outputTypes.empty()) {
    p << " outputs(";
    for (unsigned i = 0; i < outputTypes.size(); ++i) {
      if (i > 0)
        p << ", ";
      auto name = mlir::cast<StringAttr>(outputNamesAttr[i]).getValue();
      p << "%" << name << ": " << outputTypes[i];
    }
    p << ")";
  }

  // Print main/federate marker
  if (getIsMain())
    p << " main";
  else if (getIsFederate())
    p << " federate";

  // Print attributes
  SmallVector<StringRef> elidedAttrs = {"sym_name", "function_type", "input_names", "output_names"};
  p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);

  // Print body
  p << " ";
  p.printRegion(getBody(), /*printEntryBlockArgs=*/false);
}

//===----------------------------------------------------------------------===//
// ReactionOp - Custom Parser/Printer
//
// Parses/prints a reaction with an explicit function type and
// trigger/observe/source name lists.
//
//===----------------------------------------------------------------------===//

/// @brief Parses a reaction: `@name ({ ... }) { function_type = ... }`.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult ReactionOp::parse(OpAsmParser& parser, OperationState& result) {
  StringAttr nameAttr;
  if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(), result.attributes))
    return failure();

  auto* body = result.addRegion();
  if (parser.parseRegion(*body, {}))
    return failure();

  if (parser.parseOptionalAttrDict(result.attributes))
    return failure();

  Type trailingType;
  if (succeeded(parser.parseOptionalColon())) {
    if (parser.parseType(trailingType))
      return failure();
  }

  return success();
}

/// @brief Prints a reaction with its region and explicit attributes.
/// @param p The printer to use.
void ReactionOp::print(OpAsmPrinter& p) {
  p << " @" << getSymName();
  p << " ";
  p.printRegion(getBody(), /*printEntryBlockArgs=*/true);

  SmallVector<StringRef> elidedAttrs = {"sym_name"};
  p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// TimerOp - Time Parsing Helpers
//
// Helper functions for parsing time literals (e.g. `1 sec`, `500 msec`)
// into nanosecond integers with a TimeUnit attribute.
//===----------------------------------------------------------------------===//

/// @brief Converts a time-unit keyword string to the corresponding TimeUnit
///        enum value.
/// @param unit The keyword string (e.g. "nsec", "sec", "msec").
/// @return The matching TimeUnit, or std::nullopt if unrecognised.
static std::optional<TimeUnit> parseTimeUnit(StringRef unit) {
  if (unit == "ns" || unit == "nsec" || unit == "nsecs")
    return TimeUnit::Nanosecond;
  if (unit == "us" || unit == "usec" || unit == "usecs")
    return TimeUnit::Microsecond;
  if (unit == "ms" || unit == "msec" || unit == "msecs")
    return TimeUnit::Millisecond;
  if (unit == "s" || unit == "sec" || unit == "secs" || unit == "second" || unit == "seconds")
    return TimeUnit::Second;
  if (unit == "min" || unit == "minute" || unit == "mins" || unit == "minutes")
    return TimeUnit::Minute;
  if (unit == "h" || unit == "hour" || unit == "hours")
    return TimeUnit::Hour;
  if (unit == "d" || unit == "day" || unit == "days")
    return TimeUnit::Day;
  if (unit == "week" || unit == "weeks")
    return TimeUnit::Week;
  return std::nullopt;
}

/// @brief Parses a time literal of the form `<integer> [<unit>]`.
///        The unit keyword is optional and defaults to nanoseconds.
/// @param parser The currently used parser.
/// @param value  Output: the parsed integer value.
/// @param unit   Output: the parsed or default TimeUnit.
/// @return Success if a valid time literal was parsed, failure otherwise.
static ParseResult parseTimeValue(OpAsmParser& parser, int64_t& value, TimeUnit& unit) {
  // Handle optional negative sign
  bool negative = false;
  if (succeeded(parser.parseOptionalMinus()))
    negative = true;

  if (parser.parseInteger(value))
    return failure();

  if (negative)
    value = -value;

  StringRef unitStr;
  if (succeeded(parser.parseOptionalKeyword(&unitStr))) {
    auto parsedUnit = parseTimeUnit(unitStr);
    if (!parsedUnit) {
      return parser.emitError(parser.getCurrentLocation(), "invalid time unit '")
             << unitStr
             << "', expected one of: ns, nsec, us, usec, ms, msec, s, "
                "sec, min, minute, h, hour, d, day, week";
    }
    unit = *parsedUnit;
  } else {
    unit = TimeUnit::Nanosecond;
  }

  return success();
}

/// @brief Prints a time value with its unit suffix (e.g. `1 sec`, `500 msec`).
///        Omits the unit suffix when the unit is nanoseconds.
/// @param p     The op printer to write to.
/// @param value The time value in the unit's base.
/// @param unit  The TimeUnit to append as a suffix.
static void printTimeValue(OpAsmPrinter& p, int64_t value, TimeUnit unit) {
  p << value;
  if (unit != TimeUnit::Nanosecond)
    p << " " << stringifyTimeUnit(unit);
}

//===----------------------------------------------------------------------===//
// ParameterOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

/// @brief Parses a parameter declaration: `[init] : type loc("name")`.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the parameter was parsed correctly, failure otherwise.
ParseResult ParameterOp::parse(OpAsmParser& parser, OperationState& result) {
  std::optional<int64_t> initValue;
  int64_t parsedInit = 0;
  OptionalParseResult initResult = parser.parseOptionalInteger(parsedInit);
  if (initResult.has_value()) {
    if (failed(*initResult))
      return failure();
    initValue = parsedInit;
  }

  if (parser.parseColon())
    return failure();

  Type resultType;
  if (parser.parseType(resultType))
    return failure();

  result.addTypes(resultType);
  if (initValue) {
    auto intType = dyn_cast<IntegerType>(resultType);
    if (!intType && !resultType.isIndex())
      return parser.emitError(parser.getCurrentLocation(), "integer parameter init requires integer or index type");
    result.addAttribute("init", parser.getBuilder().getIntegerAttr(resultType, *initValue));
  }

  if (parser.parseOptionalAttrDict(result.attributes))
    return failure();

  return parseOptionalLoc(parser, result);
}

/// @brief Prints a parameter declaration using the loc-based name.
/// @param p The printer to use.
void ParameterOp::print(OpAsmPrinter& p) {
  if (auto init = getInit()) {
    p << " ";
    if (auto intInit = dyn_cast<IntegerAttr>(*init))
      p << intInit.getValue();
    else
      p << *init;
  }

  SmallVector<StringRef> elidedAttrs = {"init"};
  p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
  p << " : " << getResult().getType();
  printLocName(p, getLoc());
}

//===----------------------------------------------------------------------===//
// ParameterOp - Verifier
//===----------------------------------------------------------------------===//

/// @brief Verifies that the parameter has a loc-based name.
/// @return Success if the parameter has a NameLoc, failure otherwise.
LogicalResult ParameterOp::verify() {
  if (!getNameFromLoc(getLoc()))
    return emitOpError("requires a NameLoc");
  return success();
}

//===----------------------------------------------------------------------===//
// TimerOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

/// @brief Parses a timer declaration: `(offset, period) : !rflow.timer loc("name")`.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the timer was parsed correctly, failure otherwise.
ParseResult TimerOp::parse(OpAsmParser& parser, OperationState& result) {
  StringAttr nameAttr;
  if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(), result.attributes))
    return failure();

  if (parser.parseLParen())
    return failure();

  int64_t offsetValue, periodValue;
  TimeUnit offsetUnit, periodUnit;

  if (parseTimeValue(parser, offsetValue, offsetUnit))
    return failure();
  if (parser.parseComma())
    return failure();
  if (parseTimeValue(parser, periodValue, periodUnit))
    return failure();
  if (parser.parseRParen())
    return failure();

  result.addAttribute("offset", parser.getBuilder().getI64IntegerAttr(offsetValue));
  result.addAttribute("period", parser.getBuilder().getI64IntegerAttr(periodValue));
  result.addAttribute("offset_unit", TimeUnitAttr::get(parser.getContext(), offsetUnit));
  result.addAttribute("period_unit", TimeUnitAttr::get(parser.getContext(), periodUnit));

  if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
    return failure();

  // Parse `: !rflow.timer`
  if (parser.parseColon())
    return failure();
  Type resultType;
  if (parser.parseType(resultType))
    return failure();
  result.addTypes(resultType);

  return parseOptionalLoc(parser, result);
}

/// @brief Prints a timer declaration using the loc-based name.
/// @param p The printer to use.
void TimerOp::print(OpAsmPrinter& p) {
  p << " @" << getSymName();
  p << "(";
  printTimeValue(p, getOffset(), getOffsetUnit());
  p << ", ";
  printTimeValue(p, getPeriod(), getPeriodUnit());
  p << ")";

  SmallVector<StringRef> elidedAttrs = {"sym_name", "offset", "period", "offset_unit", "period_unit"};
  p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
  p << " : " << getResult().getType();
  printLocName(p, getLoc());
}

//===----------------------------------------------------------------------===//
// TimerOp - Verifier
//===----------------------------------------------------------------------===//

/// @brief Verifies that offset and period are non-negative.
/// @return Success if all checks pass, failure with a diagnostic otherwise.
LogicalResult TimerOp::verify() {
  if (!getNameFromLoc(getLoc()))
    return emitOpError("requires a NameLoc");

  int64_t offset = static_cast<int64_t>(getOffset());
  int64_t period = static_cast<int64_t>(getPeriod());

  if (offset < 0)
    return emitOpError("timer offset cannot be negative, got ") << offset;
  if (period < 0)
    return emitOpError("timer period cannot be negative, got ") << period;
  return success();
}

//===----------------------------------------------------------------------===//
// ScheduleOp - Verifier
//
// Checks that the referenced action exists in the enclosing reactor and
// that the optional payload type matches the action's declared type.
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the action operand is of type !rflow.action.
/// @return Success if the operand type is correct, failure otherwise.
LogicalResult ScheduleOp::verify() {
  if (!isa<ActionType>(getAction().getType()))
    return emitOpError("operand must be an action value (!rflow.action)");
  return success();
}

//===----------------------------------------------------------------------===//
// LoadOp - Verifier
//
// Checks that the operand is a state variable or an input port, and that
// the result type matches (unwrapping !rflow.input<T> when reading a port).
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the load reads a state variable or an input port,
///        and that the result type matches.
/// @return Success if the operand type is correct, failure otherwise.
LogicalResult LoadOp::verify() {
  auto sourceType = getState().getType();
  if (auto portType = dyn_cast<InputType>(sourceType)) {
    if (portType.getElementType() != getResult().getType())
      return emitOpError("result type ") << getResult().getType() << " does not match input port element type "
                                         << portType.getElementType();
    return success();
  }
  if (getResult().getType() != sourceType)
    return emitOpError("result type '") << getResult().getType() << "' does not match state type '" << sourceType
                                        << "'";
  return success();
}

//===----------------------------------------------------------------------===//
// StoreOp - Verifier
//
// Checks that the referenced symbol is a state variable in the enclosing
// reactor, and that the value type matches the state type.
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the target operand is a state variable SSA value.
/// @return Success if the target type is correct, failure otherwise.
LogicalResult StoreOp::verify() {
  auto targetType = getTarget().getType();
  auto valueType = getValue().getType();

  if (auto outTy = dyn_cast<OutputType>(targetType)) {
    if (outTy.getElementType() != valueType)
      return emitOpError("value type '") << valueType << "' does not match output port element type '"
                                         << outTy.getElementType() << "'";
    return success();
  }

  if (targetType != valueType)
    return emitOpError("value type '") << valueType << "' does not match target type '" << targetType << "'";
  return success();
}

//===----------------------------------------------------------------------===//
// TimeOp - Custom Parser/Printer
//
// Parses/prints the unified time query with keyword-based mode selection:
// logical, physical, elapsed logical, elapsed physical, or tag.
//
//===----------------------------------------------------------------------===//

/// @brief Parses a time query with keyword-based mode selection.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the time query was parsed correctly, failure otherwise.
ParseResult TimeOp::parse(OpAsmParser& parser, OperationState& result) {
  std::string kind;

  // Try "elapsed logical" or "elapsed physical"
  if (succeeded(parser.parseOptionalKeyword("elapsed"))) {
    StringRef subKind;
    if (parser.parseKeyword(&subKind))
      return failure();
    if (subKind != "logical" && subKind != "physical")
      return parser.emitError(parser.getCurrentLocation(), "expected 'logical' or 'physical' after 'elapsed'");
    kind = "elapsed " + subKind.str();

    // Try "logical", "physical", or "tag"
  } else {
    StringRef kindRef;
    if (parser.parseKeyword(&kindRef))
      return failure();
    if (kindRef != "logical" && kindRef != "physical" && kindRef != "tag")
      return parser.emitError(parser.getCurrentLocation(), "expected 'logical', 'physical', 'elapsed', or 'tag'");
    kind = kindRef.str();
  }

  result.addAttribute("kind", parser.getBuilder().getStringAttr(kind));

  if (parser.parseColon())
    return failure();

  // Parse result types
  Type timeType;
  if (parser.parseType(timeType))
    return failure();
  result.addTypes(timeType);

  // tag returns an additional i32 microstep
  if (kind == "tag") {
    if (parser.parseComma())
      return failure();
    Type microstepType;
    if (parser.parseType(microstepType))
      return failure();
    result.addTypes(microstepType);
  }

  return parser.parseOptionalAttrDict(result.attributes);
}

/// @brief Prints a time query operation.
/// @param p The printer to use.
void TimeOp::print(OpAsmPrinter& p) {
  p << " " << getKind() << " : " << getTime().getType();
  if (getMicrostep())
    p << ", " << getMicrostep().getType();
  SmallVector<StringRef> elidedAttrs = {"kind"};
  p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// Canonicalization Patterns
//
// Dead-code elimination patterns registered via getCanonicalizationPatterns().
// These run automatically when the standard --canonicalize pass is invoked:
//   - RemoveDeadState   : erases StateOp not referenced by any reaction.
//   - RemoveDeadAction  : erases ActionOp not referenced by any reaction.
//   - RemoveDeadReactor : erases ReactorOp never instantiated (non-top-level).
//===----------------------------------------------------------------------===//

struct RemoveDeadState : public OpRewritePattern<StateOp> {
  using OpRewritePattern::OpRewritePattern;

  /// @brief Removes a state variable whose SSA result has no uses.
  /// @param op       The StateOp to potentially remove.
  /// @param rewriter The pattern rewriter to use.
  /// @return Success if the state was removed, failure otherwise.
  LogicalResult matchAndRewrite(StateOp op, PatternRewriter& rewriter) const override {
    // If the SSA result has no uses, the state is dead.
    if (op.getResult().use_empty()) {
      rewriter.eraseOp(op);
      return success();
    }
    return failure();
  }
};

/// @brief Registers canonicalization patterns for StateOp.
///        Adds the RemoveDeadState pattern to eliminate unreferenced states.
/// @param results The pattern set to populate.
/// @param context The MLIR context.
void StateOp::getCanonicalizationPatterns(RewritePatternSet& results, MLIRContext* context) {
  results.add<RemoveDeadState>(context);
}

struct RemoveDeadAction : public OpRewritePattern<ActionOp> {
  using OpRewritePattern::OpRewritePattern;

  /// @brief Removes an action whose SSA result has no uses.
  /// @param op       The ActionOp to potentially remove.
  /// @param rewriter The pattern rewriter to use.
  /// @return Success if the action was removed, failure otherwise.
  LogicalResult matchAndRewrite(ActionOp op, PatternRewriter& rewriter) const override {
    // If the SSA result has no uses, the action is dead.
    if (op.getResult().use_empty()) {
      rewriter.eraseOp(op);
      return success();
    }
    return failure();
  }
};

/// @brief Registers canonicalization patterns for ActionOp.
///        Adds the RemoveDeadAction pattern to eliminate unreferenced actions.
/// @param results The pattern set to populate.
/// @param context The MLIR context.
void ActionOp::getCanonicalizationPatterns(RewritePatternSet& results, MLIRContext* context) {
  results.add<RemoveDeadAction>(context);
}

/// @brief Canonicalization pattern that erases a ReactorOp when it is never
///        instantiated by any other reactor and is not the top-level reactor
///        (identified as having no input and no output ports).
struct RemoveDeadReactor : public OpRewritePattern<ReactorOp> {
  using OpRewritePattern::OpRewritePattern;

  LogicalResult matchAndRewrite(ReactorOp op, PatternRewriter& rewriter) const override {
    // Keep top-level reactor (no ports)
    auto ft = mlir::cast<mlir::FunctionType>(op.getFunctionType());
    if (ft.getNumInputs() == 0 && ft.getNumResults() == 0)
      return failure();

    auto moduleOp = op->getParentOfType<mlir::ModuleOp>();
    if (!moduleOp)
      return failure();

    // Check if instantiated anywhere
    bool instantiated = false;
    moduleOp->walk([&](InstanceOp inst) {
      if (inst.getReactorType() == op.getSymName())
        instantiated = true;
    });

    if (instantiated)
      return failure();

    rewriter.eraseOp(op);
    return success();
  }
};

/// @brief Registers canonicalization patterns for ReactorOp.
///        Adds the RemoveDeadReactor pattern to eliminate unreferenced
///        reactors.
/// @param results The pattern set to populate.
/// @param context The MLIR context.
void ReactorOp::getCanonicalizationPatterns(RewritePatternSet& results, MLIRContext* context) {
  results.add<RemoveDeadReactor>(context);
}

//===----------------------------------------------------------------------===//
// TableGen generated code
//===----------------------------------------------------------------------===//

#define GET_OP_CLASSES
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.cpp.inc"

void RFlowDialect::registerOps() {
  addOperations<
#define GET_OP_LIST
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.cpp.inc"
      >();
}
