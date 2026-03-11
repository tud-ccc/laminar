#include "reactorflow-mlir/Dialect/rflow/IR/Ops.h"

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/Operation.h"
#include "mlir/IR/TypeUtilities.h"
#include "reactorflow-mlir/Dialect/rflow/Enums.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Types.h"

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
//===----------------------------------------------------------------------===//

ParseResult ReactorOp::parse(OpAsmParser &parser, OperationState &result)
{
    StringAttr nameAttr;
    SmallVector<OpAsmParser::Argument> inputs;
    SmallVector<Type> inputTypes;
    SmallVector<std::string> inputNames;
    SmallVector<Type> outputTypes;
    SmallVector<std::string> outputNames;

    // Parse reactor name: @Name
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    // Parse inputs: (type, ...) or (%name: type, ...)
    if (parser.parseLParen()) return failure();

    if (failed(parser.parseOptionalRParen())) {
        unsigned argIndex = 0;
        do {
            // Try to parse as named argument: %name: type
            OpAsmParser::Argument arg;
            Type argType;

            OptionalParseResult argResult = parser.parseOptionalArgument(arg);
            if (argResult.has_value()) {
                if (failed(*argResult)) return failure();
                // Named argument: %name: type
                if (parser.parseColonType(argType)) return failure();
                arg.type = argType;
                inputs.push_back(arg);
                inputTypes.push_back(argType);
                // Extract name from %name
                std::string name = arg.ssaName.name.str();
                if (!name.empty() && name[0] == '%') name = name.substr(1);
                inputNames.push_back(name);
            } else {
                // Anonymous argument: just type
                if (parser.parseType(argType)) return failure();
                inputTypes.push_back(argType);
                inputNames.push_back("arg" + std::to_string(argIndex));
                // Create anonymous argument for block
                OpAsmParser::Argument anonArg;
                anonArg.type = argType;
                inputs.push_back(anonArg);
            }
            argIndex++;
        } while (succeeded(parser.parseOptionalComma()));

        if (parser.parseRParen()) return failure();
    }

    // Parse optional outputs: -> type or -> (type, ...) or -> (%name: type,
    // ...)
    if (succeeded(parser.parseOptionalArrow())) {
        if (succeeded(parser.parseOptionalLParen())) {
            // Multiple outputs or named outputs
            if (failed(parser.parseOptionalRParen())) {
                unsigned outIndex = 0;
                do {
                    OpAsmParser::Argument arg;
                    Type outType;

                    OptionalParseResult argResult =
                        parser.parseOptionalArgument(arg);
                    if (argResult.has_value()) {
                        if (failed(*argResult)) return failure();
                        // Named output: %name: type
                        if (parser.parseColonType(outType)) return failure();
                        outputTypes.push_back(outType);
                        std::string name = arg.ssaName.name.str();
                        if (!name.empty() && name[0] == '%')
                            name = name.substr(1);
                        outputNames.push_back(name);
                    } else {
                        // Anonymous output: just type
                        if (parser.parseType(outType)) return failure();
                        outputTypes.push_back(outType);
                        outputNames.push_back("out" + std::to_string(outIndex));
                    }
                    outIndex++;
                } while (succeeded(parser.parseOptionalComma()));

                if (parser.parseRParen()) return failure();
            }
        } else {
            // Single output type
            Type outType;
            if (parser.parseType(outType)) return failure();
            outputTypes.push_back(outType);
            outputNames.push_back("out0");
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

    // Parse optional attributes
    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();

    // Parse body region
    auto* body = result.addRegion();

    if (parser.parseRegion(*body, inputs)) return failure();

    // Ensure the body has at least one block
    if (body->empty()) body->emplaceBlock();

    return success();
}

//===----------------------------------------------------------------------===//
// InstanceOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

ParseResult InstanceOp::parse(OpAsmParser &parser, OperationState &result)
{
    FlatSymbolRefAttr reactorTypeAttr;
    StringAttr nameAttr;
    SmallVector<OpAsmParser::UnresolvedOperand> inputs;
    SmallVector<Type> inputTypes;
    SmallVector<Type> outputTypes;

    // Parse reactor type: @Sender
    if (parser
            .parseAttribute(reactorTypeAttr, "reactor_type", result.attributes))
        return failure();

    // Parse "as @name"
    if (parser.parseKeyword("as")) return failure();

    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    // Parse inputs: (%arg0, %arg1, ...)
    if (parser.parseLParen()) return failure();

    if (failed(parser.parseOptionalRParen())) {
        do {
            OpAsmParser::UnresolvedOperand operand;
            if (parser.parseOperand(operand)) return failure();
            inputs.push_back(operand);
        } while (succeeded(parser.parseOptionalComma()));

        if (parser.parseRParen()) return failure();
    }

    // Parse type signature: : (i32, i32) -> (i32)
    if (parser.parseColon()) return failure();

    // Parse input types
    if (parser.parseLParen()) return failure();

    if (failed(parser.parseOptionalRParen())) {
        do {
            Type type;
            if (parser.parseType(type)) return failure();
            inputTypes.push_back(type);
        } while (succeeded(parser.parseOptionalComma()));

        if (parser.parseRParen()) return failure();
    }

    // Parse arrow and output types
    if (parser.parseArrow()) return failure();

    // Parse output types - can be single type or tuple
    if (succeeded(parser.parseOptionalLParen())) {
        // Multiple outputs: (i32, i32)
        if (failed(parser.parseOptionalRParen())) {
            do {
                Type type;
                if (parser.parseType(type)) return failure();
                outputTypes.push_back(type);
            } while (succeeded(parser.parseOptionalComma()));

            if (parser.parseRParen()) return failure();
        }
    } else {
        // Single output type
        Type type;
        if (parser.parseType(type)) return failure();
        outputTypes.push_back(type);
    }

    // Resolve input operands
    if (parser.resolveOperands(
            inputs,
            inputTypes,
            parser.getCurrentLocation(),
            result.operands))
        return failure();

    // Set result types
    result.addTypes(outputTypes);

    // Parse optional attributes
    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();

    return success();
}

void InstanceOp::print(OpAsmPrinter &p)
{
    // Print reactor type
    p << " @" << getReactorType();

    // Print "as @name"
    p << " as @" << getSymName();

    // Print inputs
    p << "(";
    llvm::interleaveComma(getInputs(), p, [&](Value v) { p.printOperand(v); });
    p << ")";

    // Print type signature
    p << " : (";
    llvm::interleaveComma(getInputs().getTypes(), p);
    p << ") -> ";

    auto outputTypes = getOutputs().getTypes();
    if (outputTypes.empty()) {
        p << "()";
    } else if (outputTypes.size() == 1) {
        p << outputTypes[0];
    } else {
        p << "(";
        llvm::interleaveComma(outputTypes, p);
        p << ")";
    }

    // Print optional attributes
    SmallVector<StringRef> elidedAttrs = {"sym_name", "reactor_type"};
    p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// InstanceOp
//===----------------------------------------------------------------------===//

LogicalResult InstanceOp::verify()
{
    // Basic verification - reactor type must be a valid symbol reference
    if (getReactorType().empty()) return emitOpError("requires a reactor type");

    return success();
}

//===----------------------------------------------------------------------===//
// ReactionOp
//===----------------------------------------------------------------------===//

LogicalResult ReactionOp::verify()
{
    // Check triggers is not empty
    if (getTriggers().empty())
        return emitOpError("must have at least one trigger");

    // Check that body is non-empty (has terminator)
    if (getBody().empty() || getBody().front().empty())
        return emitOpError("expects a non-empty block");

    // Verify all triggers exist in parent reactor
    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) return emitOpError("must be inside a reactor");

    // Get function type
    auto funcType = mlir::cast<FunctionType>(getFunctionType());

    // Check block arguments match function type inputs
    auto &entryBlock = getBody().front();
    if (entryBlock.getNumArguments() != funcType.getNumInputs())
        return emitOpError("block argument count mismatch");

    // Helper to check if a symbol exists in the parent reactor's scope
    auto checkSymbol = [&](SymbolRefAttr ref, StringRef kind) -> LogicalResult {
        auto name = ref.getRootReference().getValue();

        // Check if it's in the symbol table (timer, action, state, etc.)
        auto* op = mlir::SymbolTable::lookupSymbolIn(reactor, ref);
        if (op) return success();

        // Check if it's an input port (in reactor signature)
        if (reactor.getInputIndex(name) >= 0) return success();

        // Check if it's an output port (in reactor signature)
        if (reactor.getOutputIndex(name) >= 0) return success();

        return emitOpError(kind) << " '" << ref << "' not found in reactor";
    };

    for (auto trigger : getTriggers()) {
        auto ref = mlir::cast<SymbolRefAttr>(trigger);
        if (failed(checkSymbol(ref, "trigger"))) return failure();
    }

    if (auto sources = getSources()) {
        for (auto source : *sources) {
            auto ref = mlir::cast<SymbolRefAttr>(source);
            if (failed(checkSymbol(ref, "source"))) return failure();
        }
    }

    if (auto effects = getEffects()) {
        for (auto effect : *effects) {
            auto ref = mlir::cast<SymbolRefAttr>(effect);
            if (failed(checkSymbol(ref, "effect"))) return failure();
        }
    }

    return success();
}

//===----------------------------------------------------------------------===//
// ReactorOp - Helper Methods
//===----------------------------------------------------------------------===//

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

int ReactorOp::getInputIndex(llvm::StringRef name)
{
    auto names = getInputNames();
    for (size_t i = 0; i < names.size(); ++i)
        if (mlir::cast<StringAttr>(names[i]).getValue() == name)
            return static_cast<int>(i);
    return -1;
}

int ReactorOp::getOutputIndex(llvm::StringRef name)
{
    auto names = getOutputNames();
    for (size_t i = 0; i < names.size(); ++i)
        if (mlir::cast<StringAttr>(names[i]).getValue() == name)
            return static_cast<int>(i);
    return -1;
}

//===----------------------------------------------------------------------===//
// ReactorOp
//===----------------------------------------------------------------------===//

LogicalResult ReactorOp::verify()
{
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
        auto conn = dyn_cast<ConnectionOp>(&op);
        if (!conn) continue;

        auto srcRef = conn.getSourceAttr();
        auto dstRef = conn.getDestinationAttr();

        // Skip connections that touch this reactor's own ports (self-edges)
        if (srcRef.getNestedReferences().empty()
            || dstRef.getNestedReferences().empty())
            continue;

        std::string srcInst = srcRef.getRootReference().getValue().str();
        std::string dstInst = dstRef.getRootReference().getValue().str();

        // Self-loops on a single instance are also excluded
        if (srcInst == dstInst) continue;

        auto &dsts = adj[srcInst];
        if (llvm::find(dsts, dstInst) == dsts.end())
            dsts.push_back(dstInst);
    }

    // DFS cycle detection.  State: 0 = unvisited, 1 = on stack, 2 = done.
    llvm::StringMap<int> state;
    for (auto &name : instanceNames)
        state[name] = 0;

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
// ConnectionOp
//===----------------------------------------------------------------------===//

LogicalResult ConnectionOp::verify()
{
    auto sourceRef = getSourceAttr();
    auto destRef = getDestinationAttr();

    auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
    if (!moduleOp) return emitOpError("must be inside a module");

    auto parentReactor = getOperation()->getParentOfType<ReactorOp>();
    if (!parentReactor) return emitOpError("must be inside a reactor");

    // Resolve the MLIR type of a port referenced by a SymbolRefAttr and verify
    // the port exists.  Returns nullptr and emits an error on failure.
    //
    // Convention for simple refs (@port, no nested):
    //   isSource=true  : forwarding this reactor's own *input* into a child
    //   isSource=false : collecting a child's output into this reactor's *output*
    //
    // Convention for nested refs (@inst::@port):
    //   isSource=true  : reading an *output* port of instance @inst
    //   isSource=false : writing to an *input* port of instance @inst
    auto resolvePortType =
        [&](SymbolRefAttr ref, bool isSource) -> mlir::Type {
        auto nestedRefs = ref.getNestedReferences();

        if (nestedRefs.empty()) {
            // Simple ref @port - must be in this reactor's own signature
            auto portName = ref.getRootReference().getValue();
            auto ft =
                mlir::cast<mlir::FunctionType>(parentReactor.getFunctionType());

            if (isSource) {
                // Source self-port: this reactor's input forwarded to a child
                int idx = parentReactor.getInputIndex(portName);
                if (idx < 0) {
                    emitOpError("source '")
                        << ref
                        << "' is not an input port of this reactor";
                    return nullptr;
                }
                return ft.getInput(idx);
            } else {
                // Dest self-port: child output collected into this reactor's
                // output
                int idx = parentReactor.getOutputIndex(portName);
                if (idx < 0) {
                    emitOpError("destination '")
                        << ref
                        << "' is not an output port of this reactor";
                    return nullptr;
                }
                return ft.getResult(idx);
            }
        }

        // Nested ref @inst::@port
        auto instanceName = ref.getRootReference();
        auto portName = nestedRefs[0].getAttr().getValue();

        // Locate the InstanceOp inside the current reactor
        auto* instanceOp =
            mlir::SymbolTable::lookupSymbolIn(parentReactor, instanceName);
        if (!instanceOp) {
            emitOpError("instance '@")
                << instanceName.getValue() << "' not found";
            return nullptr;
        }

        auto instance = dyn_cast<InstanceOp>(instanceOp);
        if (!instance) {
            emitOpError("'@") << instanceName.getValue()
                               << "' is not an instance";
            return nullptr;
        }

        // Look up the reactor definition that the instance refers to
        auto* reactorOp = mlir::SymbolTable::lookupSymbolIn(
            moduleOp,
            instance.getReactorTypeAttr());
        if (!reactorOp) {
            emitOpError("reactor '@")
                << instance.getReactorType() << "' not found";
            return nullptr;
        }

        auto reactor = dyn_cast<ReactorOp>(reactorOp);
        if (!reactor) {
            emitOpError("'@") << instance.getReactorType()
                               << "' is not a reactor";
            return nullptr;
        }

        auto ft = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());

        if (isSource) {
            // Source instance port: an *output* of reactor @inst
            int idx = reactor.getOutputIndex(portName);
            if (idx < 0) {
                emitOpError("source port '@")
                    << portName << "' is not an output of reactor '@"
                    << instance.getReactorType() << "'";
                return nullptr;
            }
            return ft.getResult(idx);
        } else {
            // Dest instance port: an *input* of reactor @inst
            int idx = reactor.getInputIndex(portName);
            if (idx < 0) {
                emitOpError("destination port '@")
                    << portName << "' is not an input of reactor '@"
                    << instance.getReactorType() << "'";
                return nullptr;
            }
            return ft.getInput(idx);
        }
    };

    // Resolve both sides - any missing port already emits an error above
    auto srcType = resolvePortType(sourceRef, /*isSource=*/true);
    if (!srcType) return failure();

    auto dstType = resolvePortType(destRef, /*isSource=*/false);
    if (!dstType) return failure();

    // Type safety: source and destination ports must have the same type
    if (srcType != dstType)
        return emitOpError("connection type mismatch: source port has type ")
               << srcType << " but destination port has type " << dstType;

    return success();
}

void ReactorOp::print(OpAsmPrinter &p)
{
    // Print reactor name
    p << " @" << getSymName();

    auto funcType = mlir::cast<FunctionType>(getFunctionType());
    auto inputTypes = funcType.getInputs();
    auto outputTypes = funcType.getResults();
    auto outputNamesAttr = getOutputNames();

    // Print inputs with block argument names: (%in: i32) or ()
    p << "(";
    auto &entryBlock = getBody().front();
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
        if (i > 0) p << ", ";
        p.printOperand(entryBlock.getArgument(i));
        p << ": " << inputTypes[i];
    }
    p << ")";

    // Print outputs - use named format to preserve port names
    if (!outputTypes.empty()) {
        p << " -> ";

        bool hasCustomOutputNames = false;
        for (unsigned i = 0; i < outputNamesAttr.size(); ++i) {
            auto name = mlir::cast<StringAttr>(outputNamesAttr[i]).getValue();
            std::string defaultName = "out" + std::to_string(i);
            if (name != defaultName) {
                hasCustomOutputNames = true;
                break;
            }
        }

        if (hasCustomOutputNames) {
            p << "(";
            for (unsigned i = 0; i < outputTypes.size(); ++i) {
                if (i > 0) p << ", ";
                auto name =
                    mlir::cast<StringAttr>(outputNamesAttr[i]).getValue();
                p << "%" << name << ": " << outputTypes[i];
            }
            p << ")";
        } else if (outputTypes.size() == 1) {
            p << outputTypes[0];
        } else {
            p << "(";
            llvm::interleaveComma(outputTypes, p);
            p << ")";
        }
    }

    // Print attributes (excluding known ones)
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
// ReactionOp - Custom Parser/Printer (function-like)
//===----------------------------------------------------------------------===//

ParseResult ReactionOp::parse(OpAsmParser &parser, OperationState &result)
{
    StringAttr nameAttr;
    SmallVector<OpAsmParser::Argument> args;
    SmallVector<Type> argTypes;
    SmallVector<Type> resultTypes;

    // Parse reaction name: @name
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    // Parse arguments: (%arg0: type, %arg1: type, ...)
    if (parser.parseLParen()) return failure();

    if (failed(parser.parseOptionalRParen())) {
        do {
            OpAsmParser::Argument arg;
            Type argType;
            if (parser.parseArgument(arg) || parser.parseColonType(argType))
                return failure();
            arg.type = argType;
            args.push_back(arg);
            argTypes.push_back(argType);
        } while (succeeded(parser.parseOptionalComma()));

        if (parser.parseRParen()) return failure();
    }

    // Parse optional results: -> type or -> (type, type, ...)
    if (succeeded(parser.parseOptionalArrow())) {
        if (succeeded(parser.parseOptionalLParen())) {
            // Multiple results: (type, type, ...)
            if (failed(parser.parseOptionalRParen())) {
                do {
                    Type type;
                    if (parser.parseType(type)) return failure();
                    resultTypes.push_back(type);
                } while (succeeded(parser.parseOptionalComma()));

                if (parser.parseRParen()) return failure();
            }
        } else {
            // Single result: type
            Type type;
            if (parser.parseType(type)) return failure();
            resultTypes.push_back(type);
        }
    }

    // Build function type
    auto funcType =
        FunctionType::get(parser.getContext(), argTypes, resultTypes);
    result.addAttribute("function_type", TypeAttr::get(funcType));

    // Parse body region
    auto* body = result.addRegion();
    if (parser.parseRegion(*body, args)) return failure();

    // Ensure the body has at least one block
    if (body->empty()) body->emplaceBlock();

    // Parse trailing attributes: {triggers = [@t], effects = [@out]}
    if (parser.parseOptionalAttrDict(result.attributes)) return failure();

    // Verify triggers attribute exists
    if (!result.attributes.get("triggers")) {
        return parser.emitError(
            parser.getCurrentLocation(),
            "expected 'triggers' attribute");
    }

    return success();
}

void ReactionOp::print(OpAsmPrinter &p)
{
    // Print name
    p << " @" << getSymName();

    // Get function type
    auto funcType = mlir::cast<FunctionType>(getFunctionType());
    auto argTypes = funcType.getInputs();
    auto resultTypes = funcType.getResults();

    // Print arguments: (%arg0: type, ...)
    p << "(";
    auto &entryBlock = getBody().front();
    for (unsigned i = 0; i < argTypes.size(); ++i) {
        if (i > 0) p << ", ";
        p.printOperand(entryBlock.getArgument(i));
        p << ": " << argTypes[i];
    }
    p << ")";

    // Print results: -> type or -> (type, type, ...)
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

    // Print body
    p << " ";
    p.printRegion(getBody(), /*printEntryBlockArgs=*/false);

    // Print attributes (triggers, sources, effects)
    SmallVector<StringRef> elidedAttrs = {"sym_name", "function_type"};
    p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// ReturnOp
//===----------------------------------------------------------------------===//

LogicalResult ReturnOp::verify()
{
    // ReturnOp must be inside a ReactionOp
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
// TimerOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

// Helper to convert string to TimeUnit enum
static std::optional<TimeUnit> parseTimeUnit(StringRef unit)
{
    // Nanoseconds
    if (unit == "ns" || unit == "nsec" || unit == "nsecs")
        return TimeUnit::nsec;
    // Microseconds
    if (unit == "us" || unit == "usec" || unit == "usecs")
        return TimeUnit::usec;
    // Milliseconds
    if (unit == "ms" || unit == "msec" || unit == "msecs")
        return TimeUnit::msec;
    // Seconds
    if (unit == "s" || unit == "sec" || unit == "secs" || unit == "second"
        || unit == "seconds")
        return TimeUnit::sec;
    // Minutes
    if (unit == "min" || unit == "minute" || unit == "mins"
        || unit == "minutes")
        return TimeUnit::min;
    // Hours
    if (unit == "h" || unit == "hour" || unit == "hours") return TimeUnit::hour;
    // Days
    if (unit == "d" || unit == "day" || unit == "days") return TimeUnit::day;
    // Weeks
    if (unit == "week" || unit == "weeks") return TimeUnit::week;

    return std::nullopt; // Invalid unit
}

// Helper to parse time value with unit: "100 msec" or "0"
static ParseResult
parseTimeValue(OpAsmParser &parser, int64_t &value, TimeUnit &unit)
{
    if (parser.parseInteger(value)) return failure();

    // Try to parse optional unit
    StringRef unitStr;
    if (succeeded(parser.parseOptionalKeyword(&unitStr))) {
        auto parsedUnit = parseTimeUnit(unitStr);
        if (!parsedUnit) {
            return parser.emitError(
                       parser.getCurrentLocation(),
                       "invalid time unit '")
                   << unitStr
                   << "', expected one of: ns, nsec, us, usec, ms, msec, s, "
                      "sec, "
                      "min, minute, h, hour, d, day, week";
        }
        unit = *parsedUnit;
    } else {
        // Default unit is nanoseconds
        unit = TimeUnit::nsec;
    }

    return success();
}

// Helper to print time value with unit
static void printTimeValue(OpAsmPrinter &p, int64_t value, TimeUnit unit)
{
    p << value;
    if (unit != TimeUnit::nsec) p << " " << stringifyTimeUnit(unit);
}

ParseResult TimerOp::parse(OpAsmParser &parser, OperationState &result)
{
    StringAttr nameAttr;
    int64_t offsetValue, periodValue;
    TimeUnit offsetUnit, periodUnit;

    // Parse timer name: @name
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    // Parse (offset, period)
    if (parser.parseLParen()) return failure();

    if (parseTimeValue(parser, offsetValue, offsetUnit)) return failure();

    if (parser.parseComma()) return failure();

    if (parseTimeValue(parser, periodValue, periodUnit)) return failure();

    if (parser.parseRParen()) return failure();

    // Add attributes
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

    // Parse optional attributes
    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();

    return success();
}

void TimerOp::print(OpAsmPrinter &p)
{
    p << " @" << getSymName();
    p << "(";
    printTimeValue(p, getOffset(), getOffsetUnit());
    p << ", ";
    printTimeValue(p, getPeriod(), getPeriodUnit());
    p << ")";

    // Print optional attributes (excluding known ones)
    SmallVector<StringRef> elidedAttrs =
        {"sym_name", "offset", "period", "offset_unit", "period_unit"};
    p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// TimerOp
//===----------------------------------------------------------------------===//

LogicalResult TimerOp::verify()
{
    int64_t offset = static_cast<int64_t>(getOffset());
    int64_t period = static_cast<int64_t>(getPeriod());

    if (offset < 0)
        return emitOpError("timer offset cannot be negative, got ") << offset;

    if (period < 0)
        return emitOpError("timer period cannot be negative, got ") << period;

    return success();
}

//===----------------------------------------------------------------------===//
// DelayOp
//===----------------------------------------------------------------------===//

LogicalResult DelayOp::verify()
{
    // Verify 'after' delay is non-negative
    int64_t after = static_cast<int64_t>(getAfter());
    if (after < 0) {
        return emitOpError("delay 'after' value cannot be negative, got ")
               << after;
    }

    // Must be inside a reactor
    auto parentReactor = getOperation()->getParentOfType<ReactorOp>();
    if (!parentReactor) return emitOpError("must be inside a reactor");

    auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
    if (!moduleOp) return emitOpError("must be inside a module");

    // Reuse the same port resolution logic as ConnectionOp
    auto resolvePortRef = [&](SymbolRefAttr ref,
                              bool isSource) -> LogicalResult {
        auto nestedRefs = ref.getNestedReferences();

        if (nestedRefs.empty()) {
            auto portName = ref.getRootReference().getValue();
            if (isSource) {
                if (parentReactor.getInputIndex(portName) < 0)
                    return emitOpError("source '")
                           << ref << "' is not an input of this reactor";
            } else {
                if (parentReactor.getOutputIndex(portName) < 0)
                    return emitOpError("destination '")
                           << ref << "' is not an output of this reactor";
            }
        } else {
            auto instanceName = ref.getRootReference();
            auto portName = nestedRefs[0].getAttr().getValue();

            auto* instanceOp =
                mlir::SymbolTable::lookupSymbolIn(parentReactor, instanceName);
            if (!instanceOp)
                return emitOpError("instance '@")
                       << instanceName.getValue() << "' not found";

            auto instance = dyn_cast<InstanceOp>(instanceOp);
            if (!instance)
                return emitOpError("'@")
                       << instanceName.getValue() << "' is not an instance";

            auto reactorTypeName = instance.getReactorTypeAttr();
            auto* reactorOp =
                mlir::SymbolTable::lookupSymbolIn(moduleOp, reactorTypeName);
            if (!reactorOp)
                return emitOpError("reactor '@")
                       << reactorTypeName.getValue() << "' not found";

            auto reactor = dyn_cast<ReactorOp>(reactorOp);
            if (!reactor)
                return emitOpError("'@")
                       << reactorTypeName.getValue() << "' is not a reactor";

            if (isSource) {
                if (reactor.getOutputIndex(portName) < 0)
                    return emitOpError("source port '@")
                           << portName << "' is not an output of reactor '@"
                           << reactorTypeName.getValue() << "'";
            } else {
                if (reactor.getInputIndex(portName) < 0)
                    return emitOpError("destination port '@")
                           << portName << "' is not an input of reactor '@"
                           << reactorTypeName.getValue() << "'";
            }
        }

        return success();
    };

    if (failed(resolvePortRef(getSourceAttr(), /*isSource=*/true)))
        return failure();
    if (failed(resolvePortRef(getDestinationAttr(), /*isSource=*/false)))
        return failure();

    return success();
}

//===----------------------------------------------------------------------===//
// ActionOp - Custom Parser/Printer
//===----------------------------------------------------------------------===//

ParseResult ActionOp::parse(OpAsmParser &parser, OperationState &result)
{
    StringAttr nameAttr;

    // Parse action name: @name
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

    // Parse optional type: : i32
    Type type;
    if (succeeded(parser.parseOptionalColon())) {
        if (parser.parseType(type)) return failure();
        result.addAttribute("type", TypeAttr::get(type));
    }

    // Parse optional attributes
    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();

    return success();
}

void ActionOp::print(OpAsmPrinter &p)
{
    p << " @" << getSymName();
    p << " " << getKind();

    if (auto minDelay = getMinDelay()) p << " min_delay = " << *minDelay;

    if (auto type = getType()) p << " : " << *type;

    // Print optional attributes (excluding known ones)
    SmallVector<StringRef> elidedAttrs = {
        "sym_name",
        "kind",
        "type",
        "min_delay"};
    p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// ActionOp
//===----------------------------------------------------------------------===//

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
//===----------------------------------------------------------------------===//

ParseResult StateOp::parse(OpAsmParser &parser, OperationState &result)
{
    StringAttr nameAttr;
    Type type;

    // Parse state name: @name
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    // Parse type: : i32
    if (parser.parseColon() || parser.parseType(type)) return failure();

    result.addAttribute("type", TypeAttr::get(type));

    // Parse optional initial value: = 0
    if (succeeded(parser.parseOptionalEqual())) {
        Attribute initAttr;
        if (parser.parseAttribute(initAttr, type)) return failure();
        result.addAttribute("init", initAttr);
    }

    // Parse optional attributes
    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();

    return success();
}

void StateOp::print(OpAsmPrinter &p)
{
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

LogicalResult ScheduleOp::verify()
{
    auto actionRef = getActionAttr();

    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) return emitOpError("must be inside a reactor");

    auto* actionOp = mlir::SymbolTable::lookupSymbolIn(reactor, actionRef);
    if (!actionOp) {
        return emitOpError("references undefined action '")
               << actionRef.getValue() << "'";
    }

    if (!isa<ActionOp>(actionOp))
        return emitOpError("'") << actionRef.getValue() << "' is not an action";

    return success();
}

//===----------------------------------------------------------------------===//
// LoadOp - reads state or action (symbol reference)
//===----------------------------------------------------------------------===//

LogicalResult LoadOp::verify()
{
    auto ref = getRefAttr();

    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) return emitOpError("must be inside a reactor");

    auto* targetOp = mlir::SymbolTable::lookupSymbolIn(reactor, ref);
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

LogicalResult StoreOp::verify()
{
    auto ref = getRefAttr();

    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) return emitOpError("must be inside a reactor");

    auto* stateOp = mlir::SymbolTable::lookupSymbolIn(reactor, ref);
    if (!stateOp) {
        return emitOpError("references undefined state '")
               << ref.getValue() << "'";
    }

    if (!isa<StateOp>(stateOp)) {
        return emitOpError("'")
               << ref.getValue() << "' must be a state variable";
    }

    return success();
}

//===----------------------------------------------------------------------===//
// LogOp
//===----------------------------------------------------------------------===//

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
// PresentActionOp
//===----------------------------------------------------------------------===//

LogicalResult PresentActionOp::verify()
{
    auto actionRef = getActionAttr();

    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) return emitOpError("must be inside a reactor");

    auto* actionOp = mlir::SymbolTable::lookupSymbolIn(reactor, actionRef);
    if (!actionOp) {
        return emitOpError("references undefined action '")
               << actionRef.getValue() << "'";
    }

    if (!isa<ActionOp>(actionOp)) {
        return emitOpError("'")
               << actionRef.getValue() << "' must be an action";
    }

    return success();
}

//===----------------------------------------------------------------------===//
// SetOp
//===----------------------------------------------------------------------===//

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
// StartupOp
//===----------------------------------------------------------------------===//

LogicalResult StartupOp::verify()
{
    // At most one startup trigger per reactor
    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) return emitOpError("must be inside a reactor");

    int count = 0;
    reactor.getBody().walk([&](StartupOp) { ++count; });

    if (count > 1) {
        return emitOpError("reactor '@")
               << reactor.getSymName()
               << "' has multiple startup triggers (at most one allowed)";
    }

    return success();
}

//===----------------------------------------------------------------------===//
// ShutdownOp
//===----------------------------------------------------------------------===//

LogicalResult ShutdownOp::verify()
{
    // At most one shutdown trigger per reactor
    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) return emitOpError("must be inside a reactor");

    int count = 0;
    reactor.getBody().walk([&](ShutdownOp) { ++count; });

    if (count > 1) {
        return emitOpError("reactor '@")
               << reactor.getSymName()
               << "' has multiple shutdown triggers (at most one allowed)";
    }

    return success();
}

//===----------------------------------------------------------------------===//
// TableGen generated code
//===----------------------------------------------------------------------===//

#define GET_OP_CLASSES
#include "reactorflow-mlir/Dialect/rflow/IR/Ops.cpp.inc"

void RflowDialect::registerOps()
{
    addOperations<
#define GET_OP_LIST
#include "reactorflow-mlir/Dialect/rflow/IR/Ops.cpp.inc"
        >();
}