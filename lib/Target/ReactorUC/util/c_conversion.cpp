//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/EmitC/IR/EmitC.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/BuiltinTypes.h"
#include "mlir/IR/IRMapping.h"
#include "mlir/IR/Region.h"
#include "mlir/IR/Verifier.h"
#include "mlir/Target/Cpp/CppEmitter.h"
#include "llvm/ADT/TypeSwitch.h"

/// Convert RFlow operations to EmitC equivalents in the given region.
/// Returns true if conversion succeeded.
static bool convertRFlowToEmitC(mlir::Region &region, mlir::OpBuilder &builder) {
    llvm::SmallVector<mlir::Operation*, 16> opsToErase;

    for (mlir::Block &block : region) {
        for (mlir::Operation &op : llvm::make_early_inc_range(block)) {
            builder.setInsertionPoint(&op);

            llvm::TypeSwitch<mlir::Operation*>(&op)
                .Case<mlir::rflow::LoadOp>([&](mlir::rflow::LoadOp loadOp) {
                    // rflow.load %state -> just use the state value directly
                    // In EmitC context, we treat this as reading a variable
                    loadOp.getResult().replaceAllUsesWith(loadOp.getState());
                    opsToErase.push_back(loadOp);
                })
                .Case<mlir::rflow::StoreOp>([&](mlir::rflow::StoreOp storeOp) {
                    // rflow.store %val to %state -> emitc.assign %state = %val
                    builder.create<mlir::emitc::AssignOp>(
                        storeOp.getLoc(),
                        storeOp.getState(),
                        storeOp.getValue()
                    );
                    opsToErase.push_back(storeOp);
                })
                .Case<mlir::rflow::YieldOp>([&](mlir::rflow::YieldOp yieldOp) {
                    // rflow.yield %vals -> emitc.return %vals
                    builder.create<mlir::emitc::ReturnOp>(
                        yieldOp.getLoc(),
                        yieldOp.getOperands().empty() ? mlir::Value() : yieldOp.getOperands().front()
                    );
                    opsToErase.push_back(yieldOp);
                })
                .Case<mlir::rflow::InputOp>([&](mlir::rflow::InputOp inputOp) {
                    // rflow.input %port -> just use the port value directly
                    inputOp.getResult().replaceAllUsesWith(inputOp.getPort());
                    opsToErase.push_back(inputOp);
                })
                .Default([](mlir::Operation*) {
                    // Keep other operations (arith, scf, etc.) as-is
                });
        }
    }

    // Erase converted operations
    for (mlir::Operation *op : opsToErase) {
        op->erase();
    }

    return true;
}

static auto convert_to_c(mlir::Region &sourceRegion, mlir::MLIRContext *ctx, llvm::raw_ostream& os) -> code_gen_status {
    // Load required dialects into the context
    ctx->loadDialect<mlir::emitc::EmitCDialect>();
    ctx->loadDialect<mlir::arith::ArithDialect>();

    // 1. Create a temporary module to house the code
    mlir::OpBuilder builder(ctx);
    mlir::ModuleOp tempModule = mlir::ModuleOp::create(builder.getUnknownLoc());
    builder.setInsertionPointToEnd(tempModule.getBody());

    // 2. Create an EmitC function to wrap the region
    auto funcType = builder.getFunctionType(
        sourceRegion.getArgumentTypes(),
        sourceRegion.front().getTerminator()->getOperandTypes()
    );

    auto funcOp = builder.create<mlir::emitc::FuncOp>(
        builder.getUnknownLoc(), "generated_func", funcType
    );

    // 3. Clone the source region into the EmitC function
    mlir::IRMapping mapper;
    sourceRegion.cloneInto(&funcOp.getRegion(), mapper);

    // 4. Convert RFlow operations to EmitC equivalents
    if (!convertRFlowToEmitC(funcOp.getRegion(), builder)) {
        return FAILED;
    }

    // 5. Translate the Module to C++ string
    if (mlir::failed(mlir::emitc::translateToCpp(tempModule, os))) {
        return FAILED;
    }

    return SUCCESS;
}