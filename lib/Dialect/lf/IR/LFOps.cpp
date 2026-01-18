#include "Dialect/lf/IR/LFOps.h"

#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFTypes.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/Operation.h"
#include "mlir/IR/TypeUtilities.h"
#include "mlir/IR/BuiltinOps.h"  

#include <llvm/Support/LogicalResult.h>
#include <mlir/IR/BuiltinTypeInterfaces.h>
#include <mlir/IR/Diagnostics.h>
#include <mlir/IR/DialectRegistry.h>
#include <mlir/IR/ValueRange.h>

using namespace mlir;
using namespace mlir::lf;

//===----------------------------------------------------------------------===//
// InstanceOp
//===----------------------------------------------------------------------===//

LogicalResult InstanceOp::verify() {
    // Get the reactor symbol reference property of the reference
    auto reactorRef = getReactorTypeAttr();
    

    auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
    if (!moduleOp) {
        return emitOpError("must be inside a module");
    }
    
    // Look up reactor in the symbol table
    auto *reactorOp = SymbolTable::lookupNearestSymbolFrom(moduleOp, reactorRef);
    
    if (!reactorOp) {
        return emitOpError("references undefined reactor '")
               << reactorRef.getValue() << "'";
    }
    
    // Make sure that the reference is a ReactorOp
    if (!isa<ReactorOp>(reactorOp)) {
        return emitOpError("'") << reactorRef.getValue() 
               << "' is not a reactor";
    }
    
    return success();
}

//===----------------------------------------------------------------------===//
// ReactionOp
//===----------------------------------------------------------------------===//

LogicalResult ReactionOp::verify() {
    // Check triggers cannot be empty
    if (getTriggers().empty()) {
        return emitOpError("must have at least one trigger");
    }
    
    return success();
}

//===----------------------------------------------------------------------===//
// ConnectionOp
//===----------------------------------------------------------------------===//

LogicalResult ConnectionOp::verify() {
    auto sourceRef = getSourceAttr();
    auto destRef = getDestinationAttr();
    
    // Find the module
    auto moduleOp = getOperation()->getParentOfType<mlir::ModuleOp>();
    if (!moduleOp) {
        return emitOpError("must be inside a module");
    }
    
    // Find the current reactor
    auto parentReactor = getOperation()->getParentOfType<ReactorOp>();
    if (!parentReactor) {
        return emitOpError("must be inside a reactor");
    }
    
    // Auxiliary Function: Parse Symbolic References and Verify Port Types
    auto resolvePortRef = [&](SymbolRefAttr ref, bool isSource) -> LogicalResult {
        auto nestedRefs = ref.getNestedReferences();
        
        if (nestedRefs.empty()) {
            // Simple symbolic references, look for directly in the current reactor
            auto *portOp = SymbolTable::lookupSymbolIn(parentReactor, ref);
            if (!portOp) {
                return emitOpError(isSource ? "source '" : "destination '")
                       << ref << "' not found";
            }
            
            if (isSource && !isa<OutputOp>(portOp)) {
                return emitOpError("source '") << ref << "' must be an output port";
            }
            if (!isSource && !isa<InputOp>(portOp)) {
                return emitOpError("destination '") << ref << "' must be an input port";
            }
        } else {
            // Nested symbol references (e.g., @s::@out)
            // The first part is the instance name, and the second part is the port name
            auto instanceName = ref.getRootReference();
            auto portName = nestedRefs[0].getAttr();
            
            // Find instance in current reactor
            auto *instanceOp = SymbolTable::lookupSymbolIn(parentReactor, instanceName);
            if (!instanceOp) {
                return emitOpError("instance '@") << instanceName.getValue() << "' not found";
            }
            
            auto instance = dyn_cast<InstanceOp>(instanceOp);
            if (!instance) {
                return emitOpError("'@") << instanceName.getValue() << "' is not an instance";
            }
            
            // Find the reactor type of the instance
            auto reactorTypeName = instance.getReactorTypeAttr();
            auto *reactorOp = SymbolTable::lookupSymbolIn(moduleOp, reactorTypeName);
            if (!reactorOp) {
                return emitOpError("reactor '@") << reactorTypeName.getValue() << "' not found";
            }
            
            auto reactor = dyn_cast<ReactorOp>(reactorOp);
            if (!reactor) {
                return emitOpError("'@") << reactorTypeName.getValue() << "' is not a reactor";
            }
            
            // Find the port in the referenced reactor
            auto *portOp = SymbolTable::lookupSymbolIn(reactor, portName);
            if (!portOp) {
                return emitOpError(isSource ? "source port '@" : "destination port '@")
                       << portName.getValue() << "' not found in reactor '@"
                       << reactorTypeName.getValue() << "'";
            }
            
            // Check port type
            if (isSource && !isa<OutputOp>(portOp)) {
                return emitOpError("source '") << ref << "' must be an output port";
            }
            if (!isSource && !isa<InputOp>(portOp)) {
                return emitOpError("destination '") << ref << "' must be an input port";
            }
        }
        
        return success();
    };
    
    // 验证源端口
    if (failed(resolvePortRef(sourceRef, /*isSource=*/true))) {
        return failure();
    }
    
    // 验证目标端口
    if (failed(resolvePortRef(destRef, /*isSource=*/false))) {
        return failure();
    }
    
    return success();
}

#define GET_OP_CLASSES
#include "Dialect/lf/IR/LFOps.cpp.inc"

void LFDialect::registerOps() {
  addOperations<
#define GET_OP_LIST
#include "Dialect/lf/IR/LFOps.cpp.inc"
      >();
}