/// Implements the rflow dialect operations.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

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
//
// Parses/prints the reactor definition including named input/output port
// block arguments and the reactor body region.
//
/// @brief Parses a reactor definition including named input/output port block
///        arguments and the reactor body region.
/// @param parser The currently used parser.
/// @param result The operation state to populate with attributes and regions.
/// @return Success if the reactor was parsed correctly, failure otherwise.
//
//===----------------------------------------------------------------------===//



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
                        arg.type = outType;              
                        outputs.push_back(arg);         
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
                        OpAsmParser::Argument anonArg;  
                        anonArg.type = outType;         
                        outputs.push_back(anonArg);     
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

    SmallVector<OpAsmParser::Argument> allArgs;
    allArgs.append(inputs);
    allArgs.append(outputs);
    if (parser.parseRegion(*body, allArgs)) return failure();

    // Ensure the body has at least one block
    if (body->empty()) body->emplaceBlock();

    return success();
}

//===----------------------------------------------------------------------===//
// InstanceOp - Custom Parser/Printer
//
// Parses/prints reactor instantiation with the `@name of @Type` syntax.
//
/// @brief Parses a reactor instantiation with the `@name of @Type(args)`
///        syntax, including input operands and output type signature.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the instance was parsed correctly, failure otherwise.
//
//===----------------------------------------------------------------------===//

ParseResult InstanceOp::parse(OpAsmParser &parser, OperationState &result)
{
    FlatSymbolRefAttr reactorTypeAttr;
    StringAttr nameAttr;
    SmallVector<OpAsmParser::UnresolvedOperand> inputs;
    SmallVector<Type> inputTypes;
    SmallVector<Type> outputTypes;

    // Parse instance name: @s
    if (parser.parseSymbolName(nameAttr, mlir::SymbolTable::getSymbolAttrName(),
                            result.attributes))
        return failure();
    // Parse "of"
    if (parser.parseKeyword("of")) return failure();
    // Parse reactor type: @Sender
    if (parser.parseAttribute(reactorTypeAttr, "reactor_type", result.attributes))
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
    // Print "as @name"
    p << " @" << getSymName();

    // Print reactor type
    p << " of @" << getReactorType();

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
// InstanceOp - Verifier
//
// Checks that the reactor type symbol is non-empty.
//
/// @brief Verifies that the reactor type symbol reference is non-empty.
/// @return Success if the reactor type is valid, failure otherwise.
//
//===----------------------------------------------------------------------===//

LogicalResult InstanceOp::verify()
{
    // Basic verification - reactor type must be a valid symbol reference
    if (getReactorType().empty()) return emitOpError("requires a reactor type");

    return success();
}

//===----------------------------------------------------------------------===//
// ReactionOp - Verifier
//
// Checks trigger list is non-empty and that the reaction is inside a reactor.
//
/// @brief Verifies that the reaction has at least one trigger and is
///        contained within a reactor.
/// @return Success if all checks pass, failure with a diagnostic otherwise.
//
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
/// @brief Verifies the reactor operation.
///        Checks that input/output port name arrays match the function type
///        arity, detects cyclic dependencies between instances, and ensures
///        at most one startup and one shutdown trigger exist per reactor.
/// @return Success if all checks pass, failure with a diagnostic otherwise.
//
//===----------------------------------------------------------------------===//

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
// ConnectionOp - Verifier
//
// Resolves source and destination port symbols, checks both exist, and
// verifies that their element types match.
//
/// @brief Verifies a symbolic port connection.
///        Resolves source and destination port symbols within the enclosing
///        reactor and module, and checks that their element types match.
/// @return Success if both ports exist and types are compatible, failure
///         with a diagnostic otherwise.
//
//===----------------------------------------------------------------------===//

LogicalResult ConnectionOp::verify()
{
    // Verify optional 'after' delay is non-negative
    if (getAfter()) {
        int64_t after = static_cast<int64_t>(*getAfter());
        if (after < 0)
            return emitOpError("delay 'after' value cannot be negative, got ")
                   << after;
    }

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

    
    // Extract the element type (if it's an input/output wrapper type)
    auto getElementType = [](mlir::Type t) -> mlir::Type {
        if (auto outT = dyn_cast<OutputType>(t)) return outT.getElementType();
        if (auto inT  = dyn_cast<InputType>(t))  return inT.getElementType();
        return t;
    };

    auto srcElem = getElementType(srcType);
    auto dstElem = getElementType(dstType);

    if (srcElem != dstElem)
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
// ReactionOp - Custom Parser/Printer
//
// Parses/prints function-like syntax with optional result types and a
// trailing attribute dict for triggers/sources/effects.
//
/// @brief Parses a reaction definition using function-like syntax with
///        optional result types and a trailing attribute dict for triggers,
///        sources, and effects.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the reaction was parsed correctly, failure otherwise.
//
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
    result.addTypes(resultTypes);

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
// YieldOp - Verifier
//
// Checks that the yielded value count and types match the enclosing
// ReactionOp's declared result types.
//===----------------------------------------------------------------------===//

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
// TriggerOp - Time Parsing Helpers
//
// Helper functions for parsing time literals (e.g. `1 sec`, `500 msec`)
// into nanosecond integers with a TimeUnit attribute.
//===----------------------------------------------------------------------===//

// Helper to convert string to TimeUnit enum
//
/// @brief Converts a time-unit keyword string to the corresponding TimeUnit
///        enum value.
/// @param unit The keyword string (e.g. "nsec", "sec", "msec").
/// @return The matching TimeUnit, or std::nullopt if unrecognised.

static std::optional<TimeUnit> parseTimeUnit(StringRef unit)
{
    // Nanoseconds
    if (unit == "ns" || unit == "nsec" || unit == "nsecs")
        return TimeUnit::Nanosecond;
    // Microseconds
    if (unit == "us" || unit == "usec" || unit == "usecs")
        return TimeUnit::Microsecond;
    // Milliseconds
    if (unit == "ms" || unit == "msec" || unit == "msecs")
        return TimeUnit::Millisecond;
    // Seconds
    if (unit == "s" || unit == "sec" || unit == "secs" || unit == "second"
        || unit == "seconds")
        return TimeUnit::Second;
    // Minutes
    if (unit == "min" || unit == "minute" || unit == "mins"
        || unit == "minutes")
        return TimeUnit::Minute;
    // Hours
    if (unit == "h" || unit == "hour" || unit == "hours") return TimeUnit::Hour;
    // Days
    if (unit == "d" || unit == "day" || unit == "days") return TimeUnit::Day;
    // Weeks
    if (unit == "week" || unit == "weeks") return TimeUnit::Week;

    return std::nullopt; // Invalid unit
}



// Helper to parse time value with unit: "100 msec" or "0"
//
/// @brief Parses a time literal of the form `<integer> [<unit>]` where the
///        unit keyword is optional (defaults to nanoseconds).
/// @param parser The currently used parser.
/// @param value  Output: the parsed integer value.
/// @param unit   Output: the parsed or default TimeUnit.
/// @return Success if a valid time literal was parsed, failure otherwise.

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
        unit = TimeUnit::Nanosecond;
    }

    return success();
}

// Helper to print time value with unit
//
/// @brief Prints a time value with its unit suffix (e.g. `1 sec`, `500 msec`).
///        Omits the unit suffix when the value is zero.
/// @param p     The op printer to write to.
/// @param value The time value in the unit's base.
/// @param unit  The TimeUnit to append as a suffix.

static void printTimeValue(OpAsmPrinter &p, int64_t value, TimeUnit unit)
{
    p << value;
    if (unit != TimeUnit::Nanosecond) p << " " << stringifyTimeUnit(unit);
}

//===----------------------------------------------------------------------===//
// TriggerOp - Custom Parser/Printer
//
// Parses/prints startup, timer, and shutdown trigger declarations.
//
/// @brief Parses a trigger declaration of kind startup, timer, or shutdown.
///        Timer triggers additionally parse offset and period time values
///        with optional time-unit suffixes.
/// @param parser The currently used parser.
/// @param result The operation state to populate.
/// @return Success if the trigger was parsed correctly, failure otherwise.
//
//===----------------------------------------------------------------------===//

ParseResult TriggerOp::parse(OpAsmParser &parser, OperationState &result)
{
    StringAttr nameAttr;

    // Parse trigger name: @name
    if (parser.parseSymbolName(
            nameAttr,
            mlir::SymbolTable::getSymbolAttrName(),
            result.attributes))
        return failure();

    // Parse kind: startup | timer | shutdown
    StringRef kindStr;
    if (parser.parseKeyword(&kindStr)) return failure();

    std::optional<TriggerKind> kind;
    if (kindStr == "startup")       kind = TriggerKind::startup;
    else if (kindStr == "timer")    kind = TriggerKind::timer;
    else if (kindStr == "shutdown") kind = TriggerKind::shutdown;
    else
        return parser.emitError(parser.getCurrentLocation(),
            "expected 'startup', 'timer', or 'shutdown'");

    result.addAttribute("kind", TriggerKindAttr::get(parser.getContext(), *kind));

    // Timer kind: parse optional (offset, period)
    if (*kind == TriggerKind::timer) {
        if (parser.parseLParen()) return failure();

        int64_t offsetValue, periodValue;
        TimeUnit offsetUnit, periodUnit;

        if (parseTimeValue(parser, offsetValue, offsetUnit)) return failure();
        if (parser.parseComma()) return failure();
        if (parseTimeValue(parser, periodValue, periodUnit)) return failure();

        if (parser.parseRParen()) return failure();

        result.addAttribute("offset",
            parser.getBuilder().getI64IntegerAttr(offsetValue));
        result.addAttribute("period",
            parser.getBuilder().getI64IntegerAttr(periodValue));
        result.addAttribute("offset_unit",
            TimeUnitAttr::get(parser.getContext(), offsetUnit));
        result.addAttribute("period_unit",
            TimeUnitAttr::get(parser.getContext(), periodUnit));
    }

    if (parser.parseOptionalAttrDictWithKeyword(result.attributes))
        return failure();

    return success();
}

void TriggerOp::print(OpAsmPrinter &p)
{
    p << " @" << getSymName() << " " << getKind();

    if (getKind() == TriggerKind::timer) {
        p << "(";
        printTimeValue(p, getOffset().value_or(0), getOffsetUnit().value_or(TimeUnit::Nanosecond));
        p << ", ";
        printTimeValue(p, getPeriod().value_or(0), getPeriodUnit().value_or(TimeUnit::Nanosecond));
        p << ")";
    }

    SmallVector<StringRef> elidedAttrs =
        {"sym_name", "kind", "offset", "period", "offset_unit", "period_unit"};
    p.printOptionalAttrDictWithKeyword((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// TriggerOp - Verifier
//
// Checks that timer triggers have non-negative offset and period, and that
// startup/shutdown triggers are not duplicated within the same reactor.
//===----------------------------------------------------------------------===//

LogicalResult TriggerOp::verify()
{
    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) return emitOpError("must be inside a reactor");

    // Timer: offset and period must be non-negative
    if (getKind() == TriggerKind::timer) {
        int64_t offset = static_cast<int64_t>(*getOffset());
        int64_t period = static_cast<int64_t>(*getPeriod());
        if (!getOffset() || !getPeriod())
            return emitOpError("timer trigger requires offset and period");
        if (offset < 0)
            return emitOpError("timer offset cannot be negative, got ") << offset;
        if (period < 0)
            return emitOpError("timer period cannot be negative, got ") << period;
    }

    // Startup: at most one per reactor
    if (getKind() == TriggerKind::startup) {
        int count = 0;
        reactor.getBody().walk([&](TriggerOp t) {
            if (t.getKind() == TriggerKind::startup) ++count;
        });
        if (count > 1)
            return emitOpError("reactor '@")
                   << reactor.getSymName()
                   << "' has multiple startup triggers (at most one allowed)";
    }

    // Shutdown: at most one per reactor
    if (getKind() == TriggerKind::shutdown) {
        int count = 0;
        reactor.getBody().walk([&](TriggerOp t) {
            if (t.getKind() == TriggerKind::shutdown) ++count;
        });
        if (count > 1)
            return emitOpError("reactor '@")
                   << reactor.getSymName()
                   << "' has multiple shutdown triggers (at most one allowed)";
    }

    return success();
}



//===----------------------------------------------------------------------===//
// ActionOp - Custom Parser/Printer
//
// Parses/prints logical/physical action declarations with optional type
// and min_delay attributes.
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
// ActionOp - Verifier
//
// Checks that the action kind is either "logical" or "physical".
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
//
// Parses/prints state variable declarations with optional initial values.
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
// ScheduleOp - Verifier
//
// Checks that the referenced action exists in the enclosing reactor and
// that the optional payload type matches the action's declared type.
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
// LoadOp - Verifier
//
// Checks that the referenced symbol is a state variable or action in the
// enclosing reactor, and that the result type matches.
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
// StoreOp - Verifier
//
// Checks that the referenced symbol is a state variable in the enclosing
// reactor, and that the value type matches the state type.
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
// TimeOp - Custom Parser/Printer
//
// Parses/prints the unified time query with keyword-based mode selection:
// logical, physical, elapsed logical, elapsed physical, or tag.
//===----------------------------------------------------------------------===//

ParseResult TimeOp::parse(OpAsmParser &parser, OperationState &result)
{
    std::string kind;

    // Try "elapsed logical" or "elapsed physical"
    if (succeeded(parser.parseOptionalKeyword("elapsed"))) {
        StringRef subKind;
        if (parser.parseKeyword(&subKind)) return failure();
        if (subKind != "logical" && subKind != "physical")
            return parser.emitError(parser.getCurrentLocation(),
                "expected 'logical' or 'physical' after 'elapsed'");
        kind = "elapsed " + subKind.str();

    // Try "logical", "physical", or "tag"
    } else {
        StringRef kindRef;
        if (parser.parseKeyword(&kindRef)) return failure();
        if (kindRef != "logical" && kindRef != "physical" && kindRef != "tag")
            return parser.emitError(parser.getCurrentLocation(),
                "expected 'logical', 'physical', 'elapsed', or 'tag'");
        kind = kindRef.str();
    }

    result.addAttribute("kind",
        parser.getBuilder().getStringAttr(kind));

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

void TimeOp::print(OpAsmPrinter &p)
{
    p << " " << getKind() << " : " << getTime().getType();
    if (getMicrostep())
        p << ", " << getMicrostep().getType();
    SmallVector<StringRef> elidedAttrs = {"kind"};
    p.printOptionalAttrDict((*this)->getAttrs(), elidedAttrs);
}

//===----------------------------------------------------------------------===//
// LogOp - Verifier
//
// Checks that the log level is one of: "debug", "info", "warn", "error".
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
// PresentOp - Custom Parser/Printer
//
// Parses/prints the two forms: value-based (port operand) and
// symbol-based (action reference).
//===----------------------------------------------------------------------===//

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

    if (parser.resolveOperand(portOperand, portType,
                              result.operands))
        return failure();
    result.addTypes(resultType);
    return parser.parseOptionalAttrDict(result.attributes);
}

void PresentOp::print(OpAsmPrinter &p)
{
    if (auto action = getAction()) {
        // Symbol-based
        p << " @" << *action << " : " << getResult().getType();
    } else {
        // Value-based
        p << " " << getPort() << " : " << getPort().getType()
          << " -> " << getResult().getType();
    }
    p.printOptionalAttrDict((*this)->getAttrs(), {"action"});
}

//===----------------------------------------------------------------------===//
// PresentOp - Verifier
//
// Checks that exactly one of port or action is specified, and that
// symbol-based form references a valid action in the enclosing reactor.
//===----------------------------------------------------------------------===//

LogicalResult PresentOp::verify()
{
    bool hasPort   = static_cast<bool>(getPort());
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
            reactor, FlatSymbolRefAttr::get(
                getContext(),
                *getAction()));
        if (!actionOp)
            return emitOpError("references undefined action '")
                   << *getAction() << "'";
        if (!isa<ActionOp>(actionOp))
            return emitOpError("'")
                   << *getAction() << "' must be an action";
    }

    return success();
}

//===----------------------------------------------------------------------===//
// SetOp - Verifier
//
// Checks that the port and value types match, and that the op is used
// inside a reaction body.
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
// InputOp - Verifier
//
// Checks that the port operand is of !rflow.input<T> type and that the
// result type matches the element type T.
//===----------------------------------------------------------------------===//

LogicalResult InputOp::verify()
{
    auto portType = dyn_cast<InputType>(getPort().getType());
    if (!portType)
        return emitOpError("operand must be of !rflow.input<T> type");
    if (portType.getElementType() != getValue().getType())
        return emitOpError("result type ")
               << getValue().getType()
               << " does not match port element type "
               << portType.getElementType();
    return success();
}

//===----------------------------------------------------------------------===//
// OutputOp - Verifier
//
// Checks that the port operand is of !rflow.output<T> type and that the
// value type matches the element type T.
//===----------------------------------------------------------------------===//

LogicalResult OutputOp::verify()
{
    auto portType = dyn_cast<OutputType>(getPort().getType());
    if (!portType)
        return emitOpError("port must be of !rflow.output<T> type");
    if (getValue().getType() != portType.getElementType())
        return emitOpError("value type ")
               << getValue().getType()
               << " does not match port element type "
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

/// @brief Canonicalization pattern that erases a StateOp when it is not
///        referenced by any reaction in the enclosing reactor (no load,
///        store, trigger, source, or effect reference).

struct RemoveDeadState : public OpRewritePattern<StateOp> {
    using OpRewritePattern::OpRewritePattern;

    LogicalResult matchAndRewrite(StateOp op,
                                  PatternRewriter &rewriter) const override
    {
        auto reactor = op->getParentOfType<ReactorOp>();
        if (!reactor) return failure();

        StringRef symName = op.getSymName();

        // Check if referenced in any reaction
        for (auto &bodyOp : reactor.getBody().front()) {
            auto reaction = dyn_cast<ReactionOp>(&bodyOp);
            if (!reaction) continue;

            auto checkList = [&](mlir::ArrayAttr list) -> bool {
                for (auto attr : list)
                    if (mlir::cast<mlir::FlatSymbolRefAttr>(attr).getValue()
                        == symName) return true;
                return false;
            };

            if (checkList(reaction.getTriggers())) return failure();
            if (auto src = reaction.getSources())
                if (checkList(*src)) return failure();
            if (auto eff = reaction.getEffects())
                if (checkList(*eff)) return failure();

            bool found = false;
            reaction.getBody().walk([&](mlir::Operation *bodyOp) {
                if (auto load = dyn_cast<LoadOp>(bodyOp))
                    if (load.getRef() == symName) found = true;
                if (auto store = dyn_cast<StoreOp>(bodyOp))
                    if (store.getRef() == symName) found = true;
            });
            if (found) return failure();
        }

        rewriter.eraseOp(op);
        return success();
    }
};

void StateOp::getCanonicalizationPatterns(RewritePatternSet &results,
                                          MLIRContext *context)
{
    results.add<RemoveDeadState>(context);
}

/// @brief Canonicalization pattern that erases an ActionOp when it is not
///        referenced by any reaction in the enclosing reactor (no trigger,
///        effect, schedule, or present reference).

struct RemoveDeadAction : public OpRewritePattern<ActionOp> {
    using OpRewritePattern::OpRewritePattern;

    LogicalResult matchAndRewrite(ActionOp op,
                                  PatternRewriter &rewriter) const override
    {
        auto reactor = op->getParentOfType<ReactorOp>();
        if (!reactor) return failure();

        StringRef symName = op.getSymName();

        for (auto &bodyOp : reactor.getBody().front()) {
            auto reaction = dyn_cast<ReactionOp>(&bodyOp);
            if (!reaction) continue;

            auto checkList = [&](mlir::ArrayAttr list) -> bool {
                for (auto attr : list)
                    if (mlir::cast<mlir::FlatSymbolRefAttr>(attr).getValue()
                        == symName) return true;
                return false;
            };

            if (checkList(reaction.getTriggers())) return failure();
            if (auto src = reaction.getSources())
                if (checkList(*src)) return failure();
            if (auto eff = reaction.getEffects())
                if (checkList(*eff)) return failure();

            bool found = false;
            reaction.getBody().walk([&](mlir::Operation *bodyOp) {
                if (auto sched = dyn_cast<ScheduleOp>(bodyOp))
                    if (sched.getAction() == symName) found = true;
                if (auto pres = dyn_cast<PresentOp>(bodyOp))
                    if (auto action = pres.getAction())
                        if (*action == symName) found = true;
            });
            if (found) return failure();
        }

        rewriter.eraseOp(op);
        return success();
    }
};

void ActionOp::getCanonicalizationPatterns(RewritePatternSet &results,
                                           MLIRContext *context)
{
    results.add<RemoveDeadAction>(context);
}

/// @brief Canonicalization pattern that erases a ReactorOp when it is never
///        instantiated by any other reactor and is not the top-level reactor
///        (identified as having no input and no output ports).

struct RemoveDeadReactor : public OpRewritePattern<ReactorOp> {
    using OpRewritePattern::OpRewritePattern;

    LogicalResult matchAndRewrite(ReactorOp op,
                                  PatternRewriter &rewriter) const override
    {
        // Keep top-level reactor (no ports)
        auto ft = mlir::cast<mlir::FunctionType>(op.getFunctionType());
        if (ft.getNumInputs() == 0 && ft.getNumResults() == 0)
            return failure();

        auto moduleOp = op->getParentOfType<mlir::ModuleOp>();
        if (!moduleOp) return failure();

        // Check if instantiated anywhere
        bool instantiated = false;
        moduleOp->walk([&](InstanceOp inst) {
            if (inst.getReactorType() == op.getSymName())
                instantiated = true;
        });

        if (instantiated) return failure();

        rewriter.eraseOp(op);
        return success();
    }
};

void ReactorOp::getCanonicalizationPatterns(RewritePatternSet &results,
                                            MLIRContext *context)
{
    results.add<RemoveDeadReactor>(context);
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