#include "Dialect/lf/IR/LFOps.h"

#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFTypes.h"

#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/Operation.h"
#include "mlir/IR/TypeUtilities.h"
#include "mlir/IR/BuiltinOps.h"  

#include "mlir/Dialect/Arith/IR/Arith.h"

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
    
    // verify source port
    if (failed(resolvePortRef(sourceRef, /*isSource=*/true))) {
        return failure();
    }
    
    // verify destination port
    if (failed(resolvePortRef(destRef, /*isSource=*/false))) {
        return failure();
    }
    
    return success();
}

//===----------------------------------------------------------------------===//
// ActionOp
//===----------------------------------------------------------------------===//

LogicalResult ActionOp::verify() {
    auto kind = getKind();
    if (kind != "logical" && kind != "physical") {
        return emitOpError("kind must be 'logical' or 'physical', got '")
               << kind << "'";
    }
    
    // physical actions must have min_delay
    if (kind == "logical" && getMinDelay()) {
        return emitOpError("logical action should not have min_delay");
    }
    
    return success();
}

//===----------------------------------------------------------------------===//
// ScheduleOp
//===----------------------------------------------------------------------===//

LogicalResult ScheduleOp::verify() {
    auto actionRef = getActionAttr();
    
    // Find the parent reactor
    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) {
        return emitOpError("must be inside a reactor");
    }
    
    // Look up the action in the symbol table
    auto *actionOp = SymbolTable::lookupSymbolIn(reactor, actionRef);
    if (!actionOp) {
        return emitOpError("references undefined action '@")
               << actionRef.getValue() << "'";
    }
    
    if (!isa<ActionOp>(actionOp)) {
        return emitOpError("'@") << actionRef.getValue() << "' is not an action";
    }
    
    return success();
}

//===----------------------------------------------------------------------===//
// GetOp
//===----------------------------------------------------------------------===//

LogicalResult GetOp::verify() {
    auto portRef = getPortAttr();
    
    // Find the parent reactor
    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) {
        return emitOpError("must be inside a reactor");
    }
    
    // Look up the port in the symbol table
    auto *portOp = SymbolTable::lookupSymbolIn(reactor, portRef);
    if (!portOp) {
        return emitOpError("references undefined port '@")
               << portRef.getValue() << "'";
    }
    
    // Check that the port is an input, state, or action
    if (!isa<InputOp, StateOp, ActionOp>(portOp)) {
        return emitOpError("'@") << portRef.getValue() 
               << "' must be an input port, state, or action";
    }
    
    return success();
}

//===----------------------------------------------------------------------===//
// SetOp
//===----------------------------------------------------------------------===//

LogicalResult SetOp::verify() {
    auto portRef = getPortAttr();
    
    // Find the parent reactor
    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) {
        return emitOpError("must be inside a reactor");
    }
    
    // Look up the port in the symbol table
    auto *portOp = SymbolTable::lookupSymbolIn(reactor, portRef);
    if (!portOp) {
        return emitOpError("references undefined port '@")
               << portRef.getValue() << "'";
    }
    
    // Check that the port is an output or state
    if (!isa<OutputOp, StateOp>(portOp)) {
        return emitOpError("'@") << portRef.getValue() 
               << "' must be an output port or state";
    }
    
    return success();
}

//===----------------------------------------------------------------------===//
// DelayOp
//===----------------------------------------------------------------------===//

LogicalResult DelayOp::verify() {
    // check that 'after' is non-negative
    auto afterAttr = getAfterAttr();
    if (!afterAttr)
    return emitOpError("requires 'after' attribute");

    mlir::APInt v = afterAttr.getValue();         // APInt
    if (v.isNegative()) {
        return emitOpError("delay 'after' cannot be negative");
    }
        
    // verify source and destination ports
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
    
    // verify the source port (must be output)
    auto nestedRefs = sourceRef.getNestedReferences();
    if (!nestedRefs.empty()) {
        auto instanceName = sourceRef.getRootReference();
        auto *instanceOp = SymbolTable::lookupSymbolIn(parentReactor, instanceName);
        if (!instanceOp || !isa<InstanceOp>(instanceOp)) {
            return emitOpError("source instance '@") << instanceName.getValue() 
                   << "' not found";
        }
    }

    // verify the destination port (must be input)
    nestedRefs = destRef.getNestedReferences();
    if (!nestedRefs.empty()) {
        auto instanceName = destRef.getRootReference();
        auto *instanceOp = SymbolTable::lookupSymbolIn(parentReactor, instanceName);
        if (!instanceOp || !isa<InstanceOp>(instanceOp)) {
            return emitOpError("destination instance '@") << instanceName.getValue() 
                   << "' not found";
        }
    }
    
    return success();
}

//===----------------------------------------------------------------------===//
// LogOp
//===----------------------------------------------------------------------===//

LogicalResult LogOp::verify() {
    auto level = getLevel();
    if (level != "debug" && level != "info" && level != "warn" && level != "error") {
        return emitOpError("level must be 'debug', 'info', 'warn', or 'error', got '")
               << level << "'";
    }
    return success();
}

//===----------------------------------------------------------------------===//
// PresentOp
//===----------------------------------------------------------------------===//

LogicalResult PresentOp::verify() {
    auto portRef = getPortAttr();
    
    // find the parent reactor
    auto reactor = getOperation()->getParentOfType<ReactorOp>();
    if (!reactor) {
        return emitOpError("must be inside a reactor");
    }

    //  reactor contains port
    auto *portOp = SymbolTable::lookupSymbolIn(reactor, portRef);
    if (!portOp) {
        return emitOpError("references undefined port '@")
               << portRef.getValue() << "'";
    }

    // PresentOp can check input port or action
    if (!isa<InputOp, ActionOp>(portOp)) {
        return emitOpError("'@") << portRef.getValue() 
               << "' must be an input port or action";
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