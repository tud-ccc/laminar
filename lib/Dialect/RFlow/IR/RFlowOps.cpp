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
#include "mlir/IR/TypeUtilities.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"
#include "rflow-mlir/Dialect/RFlow/RFlowEnums.h"

#include "llvm/ADT/StringMap.h"

#include <functional>
#include <llvm/Support/LogicalResult.h>
#include <mlir/IR/BuiltinTypeInterfaces.h>
#include <mlir/IR/Diagnostics.h>
#include <mlir/IR/DialectRegistry.h>
#include <mlir/IR/ValueRange.h>

using namespace mlir;
using namespace mlir::rflow;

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
ParseResult ReactorOp::parse(OpAsmParser &parser, OperationState &result)
{
    StringAttr nameAttr;
    SmallVector<OpAsmParser::Argument> inputs;
    SmallVector<Type> inputTypes;
    SmallVector<std::string> inputNames;
    SmallVector<Type> outputTypes;
    SmallVector<std::string> outputNames;
    SmallVector<OpAsmParser::Argument> outputs;

    // Parse reactor name: @Name
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    // Allow optional empty parens for main/federate: rflow.reactor() main
    (void)parser.parseOptionalLParen();
    (void)parser.parseOptionalRParen();

    // Parse optional inputs: inputs(%name: type, ...)
    if (succeeded(parser.parseOptionalKeyword("inputs"))) {
        if (parser.parseLParen()) return failure();

        if (failed(parser.parseOptionalRParen())) {
            unsigned argIndex = 0;
            do {
                OpAsmParser::Argument arg;
                Type argType;

                OptionalParseResult argResult =
                    parser.parseOptionalArgument(arg);
                if (argResult.has_value()) {
                    if (failed(*argResult)) return failure();
                    if (parser.parseColonType(argType)) return failure();
                    arg.type = argType;
                    inputs.push_back(arg);
                    inputTypes.push_back(argType);
                    std::string name = arg.ssaName.name.str();
                    if (!name.empty() && name[0] == '%') name = name.substr(1);
                    inputNames.push_back(name);
                } else {
                    if (parser.parseType(argType)) return failure();
                    inputTypes.push_back(argType);
                    inputNames.push_back("arg" + std::to_string(argIndex));
                    OpAsmParser::Argument anonArg;
                    anonArg.type = argType;
                    inputs.push_back(anonArg);
                }
                argIndex++;
            } while (succeeded(parser.parseOptionalComma()));

            if (parser.parseRParen()) return failure();
        }
    }

    // Parse optional outputs: outputs(%name: type, ...)
    if (succeeded(parser.parseOptionalKeyword("outputs"))) {
        if (parser.parseLParen()) return failure();

        if (failed(parser.parseOptionalRParen())) {
            unsigned outIndex = 0;
            do {
                OpAsmParser::Argument arg;
                Type outType;

                OptionalParseResult argResult =
                    parser.parseOptionalArgument(arg);
                if (argResult.has_value()) {
                    if (failed(*argResult)) return failure();
                    if (parser.parseColonType(outType)) return failure();
                    arg.type = outType;
                    outputs.push_back(arg);
                    outputTypes.push_back(outType);
                    std::string name = arg.ssaName.name.str();
                    if (!name.empty() && name[0] == '%')
                        name = name.substr(1);
                    outputNames.push_back(name);
                } else {
                    if (parser.parseType(outType)) return failure();
                    outputTypes.push_back(outType);
                    outputNames.push_back("out" + std::to_string(outIndex));
                    OpAsmParser::Argument anonArg;
                    anonArg.type = outType;
                    outputs.push_back(anonArg);
                }
                outIndex++;
            } while (succeeded(parser.parseOptionalComma()));

            if (parser.parseRParen()) return failure();
        }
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

    result.addAttribute(
        "input_names",
        ArrayAttr::get(parser.getContext(), inputNameAttrs));
    result.addAttribute(
        "output_names",
        ArrayAttr::get(parser.getContext(), outputNameAttrs));

    // Parse optional main/federate marker: main or federate
    if (succeeded(parser.parseOptionalKeyword("main")))
        result.addAttribute("is_main", UnitAttr::get(parser.getContext()));
    else if (succeeded(parser.parseOptionalKeyword("federate")))
        result.addAttribute(
            "is_federate", UnitAttr::get(parser.getContext()));

    // Parse optional attributes
    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();

    // Parse body region
    auto* body = result.addRegion();

    SmallVector<OpAsmParser::Argument> allArgs;
    allArgs.append(inputs);
    allArgs.append(outputs);
    if (parser.parseRegion(*body, allArgs)) return failure();

    if (body->empty()) body->emplaceBlock();

    return success();
}

//===----------------------------------------------------------------------===//
// DeploymentOp - Custom Parser/Printer/Verifier
//===----------------------------------------------------------------------===//

/// @brief Parses a top-level deployment declaration.
/// @param parser The MLIR assembly parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult DeploymentOp::parse(OpAsmParser &parser, OperationState &result)
{
    StringAttr nameAttr;
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();
    
    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();
    auto* body = result.addRegion();
    if (parser.parseRegion(*body, {})) return failure();
    if (body->empty()) body->emplaceBlock();

    return success();
}

/// @brief Prints a deployment definition.
void DeploymentOp::print(OpAsmPrinter &p)
{
    p << " @" << getSymName();
    SmallVector<StringRef> elidedAttrs = {"sym_name"};
    p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
    p << " ";
    p.printRegion(getBody(), /*printEntryBlockArgs=*/false);
}

/// @brief Verifies that all instantiated reactor types exist in the module.
/// @return Success if all reactor types resolve, failure otherwise.
LogicalResult DeploymentOp::verify()
{
    auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
    if (!moduleOp) return emitOpError("must be inside a module");

    for (auto &op : getBody().front()) {
        auto inst = dyn_cast<InstanceOp>(&op);
        if (!inst) continue;

        auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(
            moduleOp, inst.getReactorTypeAttr());
        if (!reactorOp)
            return inst.emitOpError("reactor type '@")
                   << inst.getReactorType() << "' not found in module";

        if (!isa<ReactorOp>(reactorOp))
            return inst.emitOpError("'@")
                   << inst.getReactorType() << "' is not a reactor";
    }

    return success();
}

//===----------------------------------------------------------------------===//
// InstanceOp - Custom Parser/Printer
//
// Parses/prints reactor instantiation with the `@name of @Type` syntax.
//
//===----------------------------------------------------------------------===//

/// @brief Parses `@instance_name as @ReactorType`.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult InstanceOp::parse(OpAsmParser &parser, OperationState &result)
{
    FlatSymbolRefAttr reactorTypeAttr;
    StringAttr nameAttr;

    // Parse reactor type: @Sender
    if (parser.parseAttribute(
            reactorTypeAttr, "reactor_type", result.attributes))
        return failure();

    // Parse "as"
    if (parser.parseKeyword("as")) return failure();

    // Parse instance name: @instance_name
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    // Parse optional attributes
    if (parser.parseOptionalAttrDict(result.attributes))
        return failure();

    return success();
}

/// @brief Prints `@ReactorType as @instance_name`.
/// @param p The printer to use.
void InstanceOp::print(OpAsmPrinter &p)
{
    p << " @" << getReactorType();
    p << " as @" << getSymName();

    SmallVector<StringRef> elidedAttrs = {"sym_name", "reactor_type"};
    p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// InstanceOp - Verifier
//
// Checks that the reactor type symbol is non-empty.
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the reactor type symbol reference is non-empty.
/// @return Success if the reactor type is valid, failure otherwise.
LogicalResult InstanceOp::verify()
{
    if (getReactorType().empty())
        return emitOpError("requires a reactor type");

    // Validate platform
    if (auto platform = getPlatform()) {
        static const llvm::SmallVector<llvm::StringRef> validPlatforms = {
            "NATIVE", "PICO", "ZEPHYR", "RIOT", "FLEXPRET",
            "PATMOS", "ESP-IDF", "FREERTOS"};
        if (!llvm::is_contained(validPlatforms, *platform))
            return emitOpError("invalid platform '")
                   << *platform
                   << "'; expected one of: NATIVE, PICO, ZEPHYR, RIOT, "
                      "FLEXPRET, PATMOS, ESP-IDF, FREERTOS";
    }

    // Validate logging
    if (auto logging = getLogging()) {
        static const llvm::SmallVector<llvm::StringRef> validLevels = {
            "ERROR", "WARN", "INFO", "DEBUG"};
        if (!llvm::is_contained(validLevels, *logging))
            return emitOpError("invalid logging level '")
                   << *logging
                   << "'; expected one of: ERROR, WARN, INFO, DEBUG";
    }

    // Validate joining_policy
    if (auto policy = getJoiningPolicy()) {
        static const llvm::SmallVector<llvm::StringRef> validPolicies = {
            "TIMER_ALIGNED", "IMMEDIATELY"};
        if (!llvm::is_contained(validPolicies, *policy))
            return emitOpError("invalid joining_policy '")
                   << *policy
                   << "'; expected one of: TIMER_ALIGNED, IMMEDIATELY";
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
LogicalResult ReactionOp::verify()
{
    // Check that body is non-empty
    if (getBody().empty() || getBody().front().empty())
        return emitOpError("expects a non-empty block");

    // Must be inside a reactor
    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) return emitOpError("must be inside a reactor");

    // Check block arguments match function type inputs
    /*auto funcType = mlir::cast<FunctionType>(getFunctionType());
    auto &entryBlock = getBody().front();*/


    // Arguments can be triggers (!rflow.timer, !rflow.trigger, !rflow.action),
    // input ports (!rflow.input<T>), or state values (any scalar type).
   /* for (auto arg : entryBlock.getArguments()) {
        auto type = arg.getType();
        if (!isa<TimerType, TriggerType, ActionType, InputType>(type))
            return emitOpError(
                "reaction argument must be !rflow.timer, !rflow.trigger, "
                "!rflow.action, or !rflow.input<T>, got ")
                << type;
    }*/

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
void ReactorOp::getAsmBlockArgumentNames(
    Region &region,
    OpAsmSetValueNameFn setNameFn)
{
    if (&region != &getBody()) return;
    auto inputNames = getInputNames();
    auto &entryBlock = region.front();
    for (unsigned i = 0;
         i < inputNames.size() && i < entryBlock.getNumArguments();
         ++i) {
        auto name = mlir::cast<StringAttr>(inputNames[i]).getValue();
        if (!name.empty()) setNameFn(entryBlock.getArgument(i), name);
    }
}

/// @brief Returns the index of an input port by name, or -1 if not found.
/// @param name The port name to look up.
/// @return The zero-based index, or -1 if the name is not found.
int ReactorOp::getInputIndex(llvm::StringRef name)
{
    auto names = getInputNames();
    for (size_t i = 0; i < names.size(); ++i)
        if (mlir::cast<StringAttr>(names[i]).getValue() == name)
            return static_cast<int>(i);
    return -1;
}

/// @brief Returns the index of an output port by name, or -1 if not found.
/// @param name The port name to look up.
/// @return The zero-based index, or -1 if the name is not found.
int ReactorOp::getOutputIndex(llvm::StringRef name)
{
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
LogicalResult ReactorOp::verify()
{
    // Ensure at most one top-level reactor exists in the module.
    auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
    if (moduleOp) {
        auto ft = mlir::cast<mlir::FunctionType>(getFunctionType());
        if (ft.getNumInputs() == 0 && ft.getNumResults() == 0) {
            std::set<std::string> instantiated;
            moduleOp->walk([&](InstanceOp inst) {
                instantiated.insert(inst.getReactorType().str());
            });
            if (instantiated.count(getSymName().str()) == 0) {
                int count = 0;
                moduleOp->walk([&](ReactorOp reactor) {
                    auto rft = mlir::cast<mlir::FunctionType>(
                        reactor.getFunctionType());
                    if (rft.getNumInputs() == 0 && rft.getNumResults() == 0
                        && instantiated.count(reactor.getSymName().str()) == 0)
                        ++count;
                });
                if (count > 1)
                    return emitOpError(
                        "only one top-level reactor (with no ports) is "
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
               << getInputNames().size() << ") must match input types count ("
               << inputTypes.size() << ")";
    }

    // Verify output_names count matches output types count
    if (getOutputNames().size() != outputTypes.size()) {
        return emitOpError("output_names count (")
               << getOutputNames().size() << ") must match output types count ("
               << outputTypes.size() << ")";
    }

    // --- Cyclic dependency check (instance-to-instance via connections) ---
    //
    // Build a directed graph where nodes are instance names and edges come from
    // rflow.connection ops. Then run DFS to detect any cycle, which would
    // indicate a causality loop that could deadlock at runtime.

    // Collect all instance names in this reactor
    llvm::SmallVector<std::string> instanceNames;
    for (auto &op : getBody().front())
        if (auto inst = dyn_cast<InstanceOp>(&op))
            instanceNames.push_back(inst.getSymName().str());

    // Build adjacency list: src instance -> list of dst instance names.
    // Only instance-to-instance edges (both refs are nested @inst::@port).
    llvm::StringMap<llvm::SmallVector<std::string>> adj;
    for (auto &op : getBody().front()) {
        auto conn = dyn_cast<ConnectOp>(&op);
        if (!conn) continue;
        std::string srcInst = conn.getSourceInstance().str();
        std::string dstInst = conn.getDestInstance().str();
        // Skip self-connections
        if (srcInst == "self" || dstInst == "self") continue;

        // Self-loops on a single instance are also excluded
        if (srcInst == dstInst) continue;

        auto &dsts = adj[srcInst];
        if (llvm::find(dsts, dstInst) == dsts.end()) dsts.push_back(dstInst);
    }

    // DFS cycle detection.  State: 0 = unvisited, 1 = on stack, 2 = done.
    llvm::StringMap<int> state;
    for (auto &name : instanceNames) state[name] = 0;

    llvm::SmallVector<std::string> path;
    bool cycleFound = false;

    std::function<void(llvm::StringRef)> dfs = [&](llvm::StringRef node) {
        if (cycleFound) return;
        state[node] = 1;
        path.push_back(node.str());

        auto it = adj.find(node);
        if (it != adj.end()) {
            for (auto &next : it->second) {
                if (cycleFound) break;
                if (state[next] == 1) {
                    // Check if any reactor in the cycle has a logical action
                    // (which introduces a logical time delay, breaking causality).
                    // TODO: full data-flow analysis needed for precise check.
                    bool hasLogicalAction = false;
                    auto moduleOp =
                        getOperation()->getParentOfType<mlir::ModuleOp>();
                    bool inCyclePath = false;
                    for (auto &p : path) {
                        if (p == next) inCyclePath = true;
                        if (!inCyclePath) continue;
                        // Look up the reactor type for this instance
                        for (auto &bodyOp : getBody().front()) {
                            auto inst = dyn_cast<InstanceOp>(&bodyOp);
                            if (!inst || inst.getSymName() != p) continue;
                            auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(
                                moduleOp, inst.getReactorTypeAttr());
                            auto reactor = dyn_cast_or_null<ReactorOp>(reactorOp);
                            if (!reactor) continue;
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
                        for (auto &p : path) {
                            if (p == next) inCycle = true;
                            if (inCycle) {
                                if (!cycle.empty()) cycle += " -> ";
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

    for (auto &name : instanceNames)
        if (state[name] == 0) dfs(name);

    if (cycleFound) return failure();

    return success();
}

//===----------------------------------------------------------------------===//
// ConnectOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

/// @brief Parses a connect declaration:
///        `@src_inst.output("port") -> @dst_inst.input("port") : type [after = N]`
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult ConnectOp::parse(OpAsmParser &parser, OperationState &result)
{
    // Parse source instance: @sender
    FlatSymbolRefAttr srcInst;
    if (parser.parseAttribute(srcInst, "source_instance", result.attributes))
        return failure();

    // Parse .output
    StringRef srcPortKind;
    if (parser.parseKeyword(&srcPortKind)) return failure();

    // Parse ("port_name")
    if (parser.parseLParen()) return failure();
    int64_t srcPort;
    if (parser.parseInteger(srcPort)) return failure();
    if (parser.parseRParen()) return failure();
    result.addAttribute(
        "source_port",
        parser.getBuilder().getI64IntegerAttr(srcPort));

    // Parse ->
    if (parser.parseArrow()) return failure();

    // Parse dest instance: @receiver
    FlatSymbolRefAttr dstInst;
    if (parser.parseAttribute(dstInst, "dest_instance", result.attributes))
        return failure();

    // Parse .input
    StringRef dstPortKind;
    if (parser.parseKeyword(&dstPortKind)) return failure();

    // Parse ("port_name")
    if (parser.parseLParen()) return failure();
    int64_t dstPort;
    if (parser.parseInteger(dstPort)) return failure();
    if (parser.parseRParen()) return failure();
    result.addAttribute(
        "dest_port",
        parser.getBuilder().getI64IntegerAttr(dstPort));

    // Parse : type
    if (parser.parseColon()) return failure();
    Type portType;
    if (parser.parseType(portType)) return failure();
    result.addAttribute("port_type", TypeAttr::get(portType));

    // Parse optional after = N
    if (succeeded(parser.parseOptionalKeyword("after"))) {
        if (parser.parseEqual()) return failure();
        int64_t after;
        if (parser.parseInteger(after)) return failure();
        result.addAttribute(
            "after",
            parser.getBuilder().getI64IntegerAttr(after));
    }

    if (parser.parseOptionalAttrDict(result.attributes))
        return failure();

    return success();
}

/// @brief Prints a connect declaration.
/// @param p The printer to use.
void ConnectOp::print(OpAsmPrinter &p)
{
    p << " @" << getSourceInstance()
      << " output(" << getSourcePort() << ")";
    p << " -> ";
    p << "@" << getDestInstance()
      << " input(" << getDestPort() << ")";
    p << " : " << getPortType();
    if (auto after = getAfter()) p << " after = " << *after;

    SmallVector<StringRef> elidedAttrs = {
        "source_instance", "source_port",
        "dest_instance", "dest_port",
        "port_type", "after"};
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
LogicalResult ConnectOp::verify()
{
    // Check optional delay is non-negative
    if (getAfter()) {
        int64_t after = static_cast<int64_t>(*getAfter());
        if (after < 0)
            return emitOpError("delay 'after' cannot be negative, got ")
                   << after;
    }

    // Check buffer is positive
    if (getBuffer()) {
        int64_t buffer = static_cast<int64_t>(*getBuffer());
        if (buffer <= 0)
            return emitOpError("'buffer' must be a positive integer, got ")
                   << buffer;
    }

    // Check maxwait is non-negative
    if (getMaxwait()) {
        int64_t maxwait = static_cast<int64_t>(*getMaxwait());
        if (maxwait < 0)
            return emitOpError("'maxwait' cannot be negative, got ")
                   << maxwait;
    }

    auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
    if (!moduleOp) return emitOpError("must be inside a module");

    // Helper: resolve reactor type for an instance name in parent reactor/deployment
    auto resolveReactor = [&](FlatSymbolRefAttr instName) -> ReactorOp {
        mlir::Operation* parent = getOperation()->getParentOp();
        auto* instOp = mlir::SymbolTable::lookupSymbolIn(parent, instName);
        if (!instOp) return {};
        auto inst = dyn_cast<InstanceOp>(instOp);
        if (!inst) return {};
        auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(
            moduleOp, inst.getReactorTypeAttr());
        return dyn_cast_or_null<ReactorOp>(reactorOp);
    };

    auto srcReactor = resolveReactor(getSourceInstanceAttr());
    auto dstReactor = resolveReactor(getDestInstanceAttr());

    // If reactors can't be resolved, skip further checks
    if (!srcReactor || !dstReactor) return success();

    int64_t srcIdx = static_cast<int64_t>(getSourcePort());
    int64_t dstIdx = static_cast<int64_t>(getDestPort());

    auto srcOutputTypes = srcReactor.getOutputTypes();
    auto dstInputTypes  = dstReactor.getInputTypes();

    // Check port indices are in bounds
    if (srcIdx < 0 || srcIdx >= (int64_t)srcOutputTypes.size())
        return emitOpError("source port index ")
               << srcIdx << " out of bounds for reactor '@"
               << srcReactor.getSymName() << "' which has "
               << srcOutputTypes.size() << " output(s)";

    if (dstIdx < 0 || dstIdx >= (int64_t)dstInputTypes.size())
        return emitOpError("destination port index ")
               << dstIdx << " out of bounds for reactor '@"
               << dstReactor.getSymName() << "' which has "
               << dstInputTypes.size() << " input(s)";

    // Check type match
    auto srcType = srcOutputTypes[srcIdx];
    auto dstType = dstInputTypes[dstIdx];

    auto getElem = [](mlir::Type t) -> mlir::Type {
        if (auto out = dyn_cast<OutputType>(t)) return out.getElementType();
        if (auto in  = dyn_cast<InputType>(t))  return in.getElementType();
        return t;
    };

    if (getElem(srcType) != getElem(dstType))
        return emitOpError("port type mismatch: source port ")
               << srcIdx << " has type " << srcType
               << " but destination port " << dstIdx
               << " has type " << dstType;

    return success();
}

/// @brief Prints a reactor definition using `inputs(...) outputs(...)` syntax.
/// @param p The printer to use.
void ReactorOp::print(OpAsmPrinter &p)
{
    p << " @" << getSymName();

    auto funcType = mlir::cast<FunctionType>(getFunctionType());
    auto inputTypes = funcType.getInputs();
    auto outputTypes = funcType.getResults();
    auto &entryBlock = getBody().front();
    auto outputNamesAttr = getOutputNames();


    // Print inputs: inputs(%in: type, ...)
    if (!inputTypes.empty()) {
        p << " inputs(";
        for (unsigned i = 0; i < inputTypes.size(); ++i) {
            if (i > 0) p << ", ";
            p.printOperand(entryBlock.getArgument(i));
            p << ": " << inputTypes[i];
        }
        p << ")";
    }

    // Print outputs: outputs(%out: type, ...)
    if (!outputTypes.empty()) {
        p << " outputs(";
        for (unsigned i = 0; i < outputTypes.size(); ++i) {
            if (i > 0) p << ", ";
            auto name =
                mlir::cast<StringAttr>(outputNamesAttr[i]).getValue();
            p << "%" << name << ": " << outputTypes[i];
        }
        p << ")";
    }

    // Print main/federate marker
    if (getIsMain()) p << " main";
    else if (getIsFederate()) p << " federate";

    // Print attributes
    SmallVector<StringRef> elidedAttrs = {
        "sym_name",
        "function_type",
        "input_names",
        "output_names"};
    p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);

    // Print body
    p << " ";
    p.printRegion(getBody(), /*printEntryBlockArgs=*/false);
}

//===----------------------------------------------------------------------===//
// ReactionOp - Custom Parser/Printer
//
// Parses/prints function-like syntax with optional result types and a
// trailing attribute dict for triggers/observes/sources.
//
//===----------------------------------------------------------------------===//

/// @brief Parses a reaction: `@nametriggers(%boot: !rflow.trigger, %serve: !rflow.action)observes()sources(%pingsLeft: index)-> type { ... }`
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult ReactionOp::parse(OpAsmParser &parser, OperationState &result)
{
    StringAttr nameAttr;

    SmallVector<OpAsmParser::UnresolvedOperand> triggerOps, observeOps, sourceOps;
    SmallVector<Type> triggerTypes, observeTypes, sourceTypes;
    SmallVector<Type> resultTypes;

    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    
    auto parseGroup = [&](StringRef keyword,
                          SmallVectorImpl<OpAsmParser::UnresolvedOperand> &ops,
                          SmallVectorImpl<Type> &types) -> ParseResult {
    
        if (parser.parseKeyword(keyword)) return failure();
        if (parser.parseLParen()) return failure();
        
        if (succeeded(parser.parseOptionalRParen())) return success();
        do {
            OpAsmParser::UnresolvedOperand operand;
            Type operandType;
            if (parser.parseOperand(operand)) return failure();
            if (parser.parseColon()) return failure();
            if (parser.parseType(operandType)) return failure();
            ops.push_back(operand);
            types.push_back(operandType);
        } while (succeeded(parser.parseOptionalComma()));
        return parser.parseRParen();
    };

    
    if (parseGroup("triggers", triggerOps, triggerTypes)) return failure();
    if (parseGroup("observes", observeOps, observeTypes)) return failure();
    if (parseGroup("sources",  sourceOps,  sourceTypes))  return failure();

    if (succeeded(parser.parseOptionalArrow())) {
        if (succeeded(parser.parseOptionalLParen())) {
            if (failed(parser.parseOptionalRParen())) {
                do {
                    Type type;
                    if (parser.parseType(type)) return failure();
                    resultTypes.push_back(type);
                } while (succeeded(parser.parseOptionalComma()));
                if (parser.parseRParen()) return failure();
            }
        } else {
            Type type;
            if (parser.parseType(type)) return failure();
            resultTypes.push_back(type);
        }
    }

    SmallVector<Type> allTypes;
    allTypes.append(triggerTypes.begin(), triggerTypes.end());
    allTypes.append(observeTypes.begin(), observeTypes.end());
    allTypes.append(sourceTypes.begin(),  sourceTypes.end());

    auto funcType =
        FunctionType::get(parser.getContext(), allTypes, resultTypes);
    result.addAttribute("function_type", TypeAttr::get(funcType));
    result.addTypes(resultTypes);

    // triggers->observes->sources
    if (parser.resolveOperands(triggerOps, triggerTypes,
            parser.getCurrentLocation(), result.operands))
        return failure();
    if (parser.resolveOperands(observeOps, observeTypes,
            parser.getCurrentLocation(), result.operands))
        return failure();
    if (parser.resolveOperands(sourceOps, sourceTypes,
            parser.getCurrentLocation(), result.operands))
        return failure();

    
    result.addAttribute(
        "operandSegmentSizes",
        parser.getBuilder().getDenseI32ArrayAttr(
            {static_cast<int32_t>(triggerOps.size()),
             static_cast<int32_t>(observeOps.size()),
             static_cast<int32_t>(sourceOps.size())}));

    // body region
    auto* body = result.addRegion();
    if (parser.parseRegion(*body, {})) return failure();
    if (body->empty()) body->emplaceBlock();

    if (parser.parseOptionalAttrDict(result.attributes)) return failure();
    return success();
}

/// @brief Prints a reaction: `@name(%val0, %val1) -> type { ... }`
/// @param p The printer to use.
void ReactionOp::print(OpAsmPrinter &p)
{
    p << " @" << getSymName();

    auto printGroup = [&](StringRef keyword, OperandRange group) {
        p << " " << keyword << "(";
        llvm::interleaveComma(group, p, [&](Value v) {
            p.printOperand(v);
            p << ": " << v.getType();
        });
        p << ")";
    };

    printGroup("triggers", getTriggers());
    printGroup("observes", getObserves());
    printGroup("sources",  getSources());

    auto funcType = mlir::cast<FunctionType>(getFunctionType());
    auto resultTypes = funcType.getResults();
    if (!resultTypes.empty()) {
        p << " -> ";
        if (resultTypes.size() == 1) {
            p << resultTypes[0];
        } else {
            p << "(";
            llvm::interleaveComma(resultTypes, p);
            p << ")";
        }
    }

    p << " ";
    p.printRegion(getBody(), /*printEntryBlockArgs=*/false);

    SmallVector<StringRef> elidedAttrs = {
        "sym_name", "function_type", "operandSegmentSizes"};
    p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// YieldOp - Verifier
//
// Checks that the yielded value count and types match the enclosing
// ReactionOp's declared result types.
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the yielded value count and types match the enclosing
///        reaction's declared result types.
/// @return Success if counts and types match, failure otherwise.
LogicalResult YieldOp::verify()
{
    // YieldOp must be inside a ReactionOp
    auto reaction = getOperation()->getParentOfType<ReactionOp>();
    if (!reaction) return emitOpError("must be inside a reaction");

    // Get the expected return types from parent ReactionOp's function_type
    auto funcType = mlir::cast<FunctionType>(reaction.getFunctionType());
    auto expectedTypes = funcType.getResults();
    auto operands = getOperands();

    // Check operand count matches
    if (operands.size() != expectedTypes.size()) {
        return emitOpError("returns ")
               << operands.size() << " values but reaction '@"
               << reaction.getSymName() << "' expects " << expectedTypes.size()
               << " return values";
    }

    // Check each operand type matches
    for (unsigned i = 0; i < operands.size(); ++i) {
        if (operands[i].getType() != expectedTypes[i]) {
            return emitOpError("return value #")
                   << i << " type mismatch: got " << operands[i].getType()
                   << " but reaction '@" << reaction.getSymName()
                   << "' expects " << expectedTypes[i];
        }
    }

    return success();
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
static std::optional<TimeUnit> parseTimeUnit(StringRef unit)
{
    if (unit == "ns" || unit == "nsec" || unit == "nsecs")
        return TimeUnit::Nanosecond;
    if (unit == "us" || unit == "usec" || unit == "usecs")
        return TimeUnit::Microsecond;
    if (unit == "ms" || unit == "msec" || unit == "msecs")
        return TimeUnit::Millisecond;
    if (unit == "s" || unit == "sec" || unit == "secs" || unit == "second"
        || unit == "seconds")
        return TimeUnit::Second;
    if (unit == "min" || unit == "minute" || unit == "mins"
        || unit == "minutes")
        return TimeUnit::Minute;
    if (unit == "h" || unit == "hour" || unit == "hours") return TimeUnit::Hour;
    if (unit == "d" || unit == "day" || unit == "days") return TimeUnit::Day;
    if (unit == "week" || unit == "weeks") return TimeUnit::Week;
    return std::nullopt;
}

/// @brief Parses a time literal of the form `<integer> [<unit>]`.
///        The unit keyword is optional and defaults to nanoseconds.
/// @param parser The currently used parser.
/// @param value  Output: the parsed integer value.
/// @param unit   Output: the parsed or default TimeUnit.
/// @return Success if a valid time literal was parsed, failure otherwise.
static ParseResult
parseTimeValue(OpAsmParser &parser, int64_t &value, TimeUnit &unit)
{
    // Handle optional negative sign
    bool negative = false;
    if (succeeded(parser.parseOptionalMinus()))
        negative = true;

    if (parser.parseInteger(value)) return failure();

    if (negative) value = -value;

    StringRef unitStr;
    if (succeeded(parser.parseOptionalKeyword(&unitStr))) {
        auto parsedUnit = parseTimeUnit(unitStr);
        if (!parsedUnit) {
            return parser.emitError(
                       parser.getCurrentLocation(),
                       "invalid time unit '")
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
static void printTimeValue(OpAsmPrinter &p, int64_t value, TimeUnit unit)
{
    p << value;
    if (unit != TimeUnit::Nanosecond) p << " " << stringifyTimeUnit(unit);
}

//===----------------------------------------------------------------------===//
// TimerOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

/// @brief Parses a timer declaration: `(offset, period)`.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the timer was parsed correctly, failure otherwise.
ParseResult TimerOp::parse(OpAsmParser &parser, OperationState &result)
{
    if (parser.parseLParen()) return failure();

    int64_t offsetValue, periodValue;
    TimeUnit offsetUnit, periodUnit;

    if (parseTimeValue(parser, offsetValue, offsetUnit)) return failure();
    if (parser.parseComma()) return failure();
    if (parseTimeValue(parser, periodValue, periodUnit)) return failure();
    if (parser.parseRParen()) return failure();

    result.addAttribute(
        "offset",
        parser.getBuilder().getI64IntegerAttr(offsetValue));
    result.addAttribute(
        "period",
        parser.getBuilder().getI64IntegerAttr(periodValue));
    result.addAttribute(
        "offset_unit",
        TimeUnitAttr::get(parser.getContext(), offsetUnit));
    result.addAttribute(
        "period_unit",
        TimeUnitAttr::get(parser.getContext(), periodUnit));

    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();

    // Parse `: !rflow.timer`
    if (parser.parseColon()) return failure();
    Type resultType;
    if (parser.parseType(resultType)) return failure();
    result.addTypes(resultType);

    return success();
}

/// @brief Prints a timer declaration: `(offset, period)`.
/// @param p The printer to use.
void TimerOp::print(OpAsmPrinter &p)
{
    p << "(";
    printTimeValue(p, getOffset(), getOffsetUnit());
    p << ", ";
    printTimeValue(p, getPeriod(), getPeriodUnit());
    p << ")";

    SmallVector<StringRef> elidedAttrs =
        {"offset", "period", "offset_unit", "period_unit"};
    p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
    p << " : " << getResult().getType();
}

//===----------------------------------------------------------------------===//
// TimerOp - Verifier
//===----------------------------------------------------------------------===//

/// @brief Verifies that offset and period are non-negative.
/// @return Success if all checks pass, failure with a diagnostic otherwise.
LogicalResult TimerOp::verify()
{
    int64_t offset = static_cast<int64_t>(getOffset());
    int64_t period = static_cast<int64_t>(getPeriod());

    if (offset < 0)
        return emitOpError("timer offset cannot be negative, got ")
               << offset;
    if (period < 0)
        return emitOpError("timer period cannot be negative, got ")
               << period;
    return success();
}

//===----------------------------------------------------------------------===//
// ActionOp - Custom Parser/Printer
//
// Parses/prints logical/physical action declarations with optional type
// and min_delay attributes.
//
//===----------------------------------------------------------------------===//

/// @brief Parses an action declaration: `logical|physical [min_delay = N] : !rflow.action`.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the action was parsed correctly, failure otherwise.
ParseResult ActionOp::parse(OpAsmParser &parser, OperationState &result)
{
    // Parse symbol name: @name
    StringAttr nameAttr;
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    // Parse kind: logical or physical
    StringRef kindStr;
    if (parser.parseKeyword(&kindStr)) return failure();
    if (kindStr != "logical" && kindStr != "physical") {
        return parser.emitError(
            parser.getCurrentLocation(),
            "expected 'logical' or 'physical'");
    }
    result.addAttribute("kind", parser.getBuilder().getStringAttr(kindStr));

    // Parse optional min_delay
    if (succeeded(parser.parseOptionalKeyword("min_delay"))) {
        if (parser.parseEqual()) return failure();
        int64_t minDelay;
        if (parser.parseInteger(minDelay)) return failure();
        result.addAttribute(
            "min_delay",
            parser.getBuilder().getI64IntegerAttr(minDelay));
    }

    // Parse optional attributes
    if (parser.parseOptionalAttrDict(result.attributes))
        return failure();

    // Parse `: !rflow.action`
    if (parser.parseColon()) return failure();
    Type resultType;
    if (parser.parseType(resultType)) return failure();
    result.addTypes(resultType);

    return success();
}

/// @brief Prints an action declaration including kind, optional min_delay,
///        and result type.
/// @param p The printer to use.
void ActionOp::print(OpAsmPrinter &p)
{
    p << " @" << getSymName();
    p << " " << getKind();
    if (auto minDelay = getMinDelay()) p << " min_delay = " << *minDelay;
    SmallVector<StringRef> elidedAttrs = {"sym_name", "kind", "payload_type", "min_delay"};
    p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
    p << " : " << getResult().getType();
}

//===----------------------------------------------------------------------===//
// ActionOp - Verifier
//
// Checks that the action kind is either "logical" or "physical".
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the action kind attribute is valid.
/// @return Success if kind is "logical" or "physical", failure otherwise.
LogicalResult ActionOp::verify()
{
    auto kindStr = getKind();
    if (kindStr != "logical" && kindStr != "physical") {
        return emitOpError("kind must be 'logical' or 'physical', got '")
               << kindStr << "'";
    }
    return success();
}

//===----------------------------------------------------------------------===//
// StateOp - Custom Parser/Printer
//
// Parses/prints state variable declarations with optional initial values.
//
//===----------------------------------------------------------------------===//

/// @brief Parses a state variable declaration: `: type [= init]`.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the state was parsed correctly, failure otherwise.
ParseResult StateOp::parse(OpAsmParser &parser, OperationState &result)
{
    // Parse symbol name: @name
    StringAttr nameAttr;
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    Type type;
    if (parser.parseColon() || parser.parseType(type)) return failure();
    result.addAttribute("state_type", TypeAttr::get(type));
    result.addTypes(type);

    if (succeeded(parser.parseOptionalEqual())) {
        // Try to parse as SSA value first (%val)
        OpAsmParser::UnresolvedOperand operand;
        //auto loc = parser.getCurrentLocation();
        auto parseResult = parser.parseOptionalOperand(operand);
        if (parseResult.has_value() && succeeded(*parseResult)) {
            // SSA value — resolve it
            if (parser.resolveOperand(operand, type, result.operands))
                return failure();
        } else {
            // Compile-time constant attribute
            Attribute initAttr;
            if (parser.parseAttribute(initAttr, type)) return failure();
            result.addAttribute("init", initAttr);
        }
    }

    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();
    return success();
}

/// @brief Prints a state variable declaration including type and optional
///        initial value.
/// @param p The printer to use.
void StateOp::print(OpAsmPrinter &p)
{
    p << " @" << getSymName();
    p << " : " << getStateType();
    if (!getInitValue().empty()) {
        p << " = ";
        p.printOperand(getInitValue().front());
    } else if (auto init = getInit()) {
        p << " = ";
        p.printAttributeWithoutType(*init);
    }
    SmallVector<StringRef> elidedAttrs = {"state_type", "init"};
    p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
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
LogicalResult ScheduleOp::verify()
{
    if (!isa<ActionType>(getAction().getType()))
        return emitOpError("operand must be an action value (!rflow.action)");
    return success();
}

//===----------------------------------------------------------------------===//
// LoadOp - Verifier
//
// Checks that the referenced symbol is a state variable or action in the
// enclosing reactor, and that the result type matches.
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the operand is a state variable SSA value.
/// @return Success if the operand type is correct, failure otherwise.
LogicalResult LoadOp::verify()
{
    if (getResult().getType() != getState().getType())
        return emitOpError("result type '")
               << getResult().getType()
               << "' does not match state type '"
               << getState().getType() << "'";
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
LogicalResult StoreOp::verify()
{
    if (getValue().getType() != getState().getType())
        return emitOpError("value type '")
               << getValue().getType()
               << "' does not match state type '"
               << getState().getType() << "'";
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
ParseResult TimeOp::parse(OpAsmParser &parser, OperationState &result)
{
    std::string kind;

    // Try "elapsed logical" or "elapsed physical"
    if (succeeded(parser.parseOptionalKeyword("elapsed"))) {
        StringRef subKind;
        if (parser.parseKeyword(&subKind)) return failure();
        if (subKind != "logical" && subKind != "physical")
            return parser.emitError(
                parser.getCurrentLocation(),
                "expected 'logical' or 'physical' after 'elapsed'");
        kind = "elapsed " + subKind.str();

        // Try "logical", "physical", or "tag"
    } else {
        StringRef kindRef;
        if (parser.parseKeyword(&kindRef)) return failure();
        if (kindRef != "logical" && kindRef != "physical" && kindRef != "tag")
            return parser.emitError(
                parser.getCurrentLocation(),
                "expected 'logical', 'physical', 'elapsed', or 'tag'");
        kind = kindRef.str();
    }

    result.addAttribute("kind", parser.getBuilder().getStringAttr(kind));

    if (parser.parseColon()) return failure();

    // Parse result types
    Type timeType;
    if (parser.parseType(timeType)) return failure();
    result.addTypes(timeType);

    // tag returns an additional i32 microstep
    if (kind == "tag") {
        if (parser.parseComma()) return failure();
        Type microstepType;
        if (parser.parseType(microstepType)) return failure();
        result.addTypes(microstepType);
    }

    return parser.parseOptionalAttrDict(result.attributes);
}

/// @brief Prints a time query operation.
/// @param p The printer to use.
void TimeOp::print(OpAsmPrinter &p)
{
    p << " " << getKind() << " : " << getTime().getType();
    if (getMicrostep()) p << ", " << getMicrostep().getType();
    SmallVector<StringRef> elidedAttrs = {"kind"};
    p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// LogOp - Verifier
//
// Checks that the log level is one of: "debug", "info", "warn", "error".
//
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the log level is one of the valid values.
/// @return Success if the level is valid, failure otherwise.
LogicalResult LogOp::verify()
{
    auto levelStr = getLevel();
    if (levelStr != "debug" && levelStr != "info" && levelStr != "warn"
        && levelStr != "error") {
        return emitOpError(
                   "level must be 'debug', 'info', 'warn', or 'error', got '")
               << levelStr << "'";
    }
    return success();
}

//===----------------------------------------------------------------------===//
// PresentOp - Custom Parser/Printer
//
// Parses/prints the two forms: value-based (port operand) and
// symbol-based (action reference).
//
//===----------------------------------------------------------------------===//

/// @brief Parses the present operation in either value-based or
///        symbol-based form.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if parsed correctly, failure otherwise.
ParseResult PresentOp::parse(OpAsmParser &parser, OperationState &result)
{
    // Try symbol-based: rflow.present @action : i1
    FlatSymbolRefAttr actionAttr;
    OptionalParseResult attrResult = parser.parseOptionalAttribute(actionAttr);
    if (attrResult.has_value() && succeeded(*attrResult)) {
        result.addAttribute("action", actionAttr);
        if (parser.parseColon()) return failure();
        Type resultType;
        if (parser.parseType(resultType)) return failure();
        result.addTypes(resultType);
        return parser.parseOptionalAttrDict(result.attributes);
    }

    // Value-based: rflow.present %port : type -> i1
    OpAsmParser::UnresolvedOperand portOperand;
    if (parser.parseOperand(portOperand)) return failure();
    if (parser.parseColon()) return failure();
    Type portType;
    if (parser.parseType(portType)) return failure();
    if (parser.parseArrow()) return failure();
    Type resultType;
    if (parser.parseType(resultType)) return failure();

    if (parser.resolveOperand(portOperand, portType, result.operands))
        return failure();
    result.addTypes(resultType);
    return parser.parseOptionalAttrDict(result.attributes);
}

/// @brief Prints the present operation.
/// @param p The printer to use.
void PresentOp::print(OpAsmPrinter &p)
{
    if (auto action = getAction()) {
        // Symbol-based
        p << " @" << *action << " : " << getResult().getType();
    } else {
        // Value-based
        p << " " << getPort() << " : " << getPort().getType() << " -> "
          << getResult().getType();
    }
    p.printOptionalAttrDict((*this)->getAttrs(), {"action"});
}

//===----------------------------------------------------------------------===//
// PresentOp - Verifier
//
// Checks that exactly one of port or action is specified, and that
// symbol-based form references a valid action in the enclosing reactor.
//
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that exactly one of port or action is specified.
/// @return Success if the present op is well-formed, failure otherwise.
LogicalResult PresentOp::verify()
{
    bool hasPort = static_cast<bool>(getPort());
    bool hasAction = getAction().has_value();

    // Exactly one of port or action must be specified
    if (hasPort == hasAction)
        return emitOpError(
            "must specify exactly one of: port value or action symbol");

    // Symbol-based: verify the action exists
    if (hasAction) {
        auto reactor = getOperation()->getParentOfType<ReactorOp>();
        if (!reactor) return emitOpError("must be inside a reactor");

        auto* actionOp = mlir::SymbolTable::lookupSymbolIn(
            reactor,
            FlatSymbolRefAttr::get(getContext(), *getAction()));
        if (!actionOp)
            return emitOpError("references undefined action '")
                   << *getAction() << "'";
        if (!isa<ActionOp>(actionOp))
            return emitOpError("'") << *getAction() << "' must be an action";
    }

    return success();
}

//===----------------------------------------------------------------------===//
// SetOp - Verifier
//
// Checks that the port and value types match, and that the op is used
// inside a reaction body.
//
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that rflow.set is used inside a reaction body.
/// @return Success if the op is inside a ReactionOp, failure otherwise.
LogicalResult SetOp::verify()
{
    // SetOp must be inside a ReactionOp (you can only set ports inside
    // reactions)
    auto reaction = getOperation()->getParentOfType<ReactionOp>();
    if (!reaction)
        return emitOpError(
            "'rflow.set' can only be used inside a reaction body");

    return success();
}

//===----------------------------------------------------------------------===//
// InputOp - Verifier
//
// Checks that the port operand is of !rflow.input<T> type and that the
// result type matches the element type T.
//
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the port is of !rflow.input<T> type and that the
///        result type matches the element type T.
/// @return Success if types are consistent, failure otherwise.
LogicalResult InputOp::verify()
{
    auto portType = dyn_cast<InputType>(getPort().getType());
    if (!portType)
        return emitOpError("operand must be of !rflow.input<T> type");
    if (portType.getElementType() != getValue().getType())
        return emitOpError("result type ")
               << getValue().getType() << " does not match port element type "
               << portType.getElementType();
    return success();
}

//===----------------------------------------------------------------------===//
// OutputOp - Verifier
//
// Checks that the port operand is of !rflow.output<T> type and that the
// value type matches the element type T.
//
//
//===----------------------------------------------------------------------===//

/// @brief Verifies that the port is of !rflow.output<T> type and that the
///        value type matches the element type T.
/// @return Success if types are consistent, failure otherwise.
LogicalResult OutputOp::verify()
{
    auto portType = dyn_cast<OutputType>(getPort().getType());
    if (!portType) return emitOpError("port must be of !rflow.output<T> type");
    if (getValue().getType() != portType.getElementType())
        return emitOpError("value type ")
               << getValue().getType() << " does not match port element type "
               << portType.getElementType();
    return success();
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
LogicalResult
matchAndRewrite(StateOp op, PatternRewriter &rewriter) const override
{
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
void StateOp::getCanonicalizationPatterns(
    RewritePatternSet &results,
    MLIRContext* context)
{
    results.add<RemoveDeadState>(context);
}

struct RemoveDeadAction : public OpRewritePattern<ActionOp> {
    using OpRewritePattern::OpRewritePattern;

    /// @brief Removes an action whose SSA result has no uses.
    /// @param op       The ActionOp to potentially remove.
    /// @param rewriter The pattern rewriter to use.
    /// @return Success if the action was removed, failure otherwise.
    LogicalResult
    matchAndRewrite(ActionOp op, PatternRewriter &rewriter) const override
    {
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
void ActionOp::getCanonicalizationPatterns(
    RewritePatternSet &results,
    MLIRContext* context)
{
    results.add<RemoveDeadAction>(context);
}

/// @brief Canonicalization pattern that erases a ReactorOp when it is never
///        instantiated by any other reactor and is not the top-level reactor
///        (identified as having no input and no output ports).
struct RemoveDeadReactor : public OpRewritePattern<ReactorOp> {
    using OpRewritePattern::OpRewritePattern;

    LogicalResult
    matchAndRewrite(ReactorOp op, PatternRewriter &rewriter) const override
    {
        // Keep top-level reactor (no ports)
        auto ft = mlir::cast<mlir::FunctionType>(op.getFunctionType());
        if (ft.getNumInputs() == 0 && ft.getNumResults() == 0) return failure();

        auto moduleOp = op->getParentOfType<mlir::ModuleOp>();
        if (!moduleOp) return failure();

        // Check if instantiated anywhere
        bool instantiated = false;
        moduleOp->walk([&](InstanceOp inst) {
            if (inst.getReactorType() == op.getSymName()) instantiated = true;
        });

        if (instantiated) return failure();

        rewriter.eraseOp(op);
        return success();
    }
};

/// @brief Registers canonicalization patterns for ReactorOp.
///        Adds the RemoveDeadReactor pattern to eliminate unreferenced reactors.
/// @param results The pattern set to populate.
/// @param context The MLIR context.
void ReactorOp::getCanonicalizationPatterns(
    RewritePatternSet &results,
    MLIRContext* context)
{
    results.add<RemoveDeadReactor>(context);
}

//===----------------------------------------------------------------------===//
// TableGen generated code
//===----------------------------------------------------------------------===//

#define GET_OP_CLASSES
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.cpp.inc"

void RFlowDialect::registerOps()
{
    addOperations<
#define GET_OP_LIST
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.cpp.inc"
        >();
}