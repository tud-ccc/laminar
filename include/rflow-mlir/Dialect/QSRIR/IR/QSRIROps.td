#ifndef QSRIR_OPS_TD
#define QSRIR_OPS_TD

include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.td"

include "rflow-mlir/Dialect/RFlow/RFlowEnums.td"
include "rflow-mlir/Dialect/RFlow/IR/RFlowAttributes.td"
include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.td"
include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.td"

include "mlir/IR/OpBase.td"
include "mlir/IR/BuiltinAttributes.td"
include "mlir/IR/OpAsmInterface.td"
include "mlir/IR/SymbolInterfaces.td"
include "mlir/Interfaces/SideEffectInterfaces.td"


def QSRIR_DelayUntilOp : QSRIR_Op<"delay_until", []> {
    let summary = "operation that halts the execution until some physical time is reached";

    let description = [{
        Delays the execution until physical time has reached the specified logical time

        Syntax:
```mlir
        qsrir.delay_until %x, 100ns
```
    }];

    let arguments = (ins
       I64:$time_val,
       I64:$offset
    );

    let assemblyFormat = [{
      $time_val `,` $offset attr-dict
    }];

    let hasVerifier = 1;
}

def QSRIR_WaitUntilLessOp : QSRIR_Op<"wait_until_less", []> {
    let summary = "operation that halts the execution until the specified variable is less than the operand";

    let description = [{
        Delays the execution until the specified variable is less than the operand

        Syntax:
```mlir
        qsrir.wait_until_less %x, %y
```
    }];

    let arguments = (ins
       I64:$monitored_variable,
       I64:$compared_value
    );

    let assemblyFormat = [{
      $monitored_variable `,` $compared_value attr-dict
    }];

    let hasVerifier = 1;
}

def QSRIR_WaitUntilGreaterOp : QSRIR_Op<"wait_until_greater", []> {
    let summary = "operation that halts the execution until the specified variable is greater than the operand";

    let description = [{
        Delays the execution until the specified variable is greater than the operand

        Syntax:
```mlir
        qsrir.wait_until_greater %x, %y
```
    }];

    let arguments = (ins
       I64:$monitored_variable,
       I64:$compared_value
    );

    let assemblyFormat = [{
      $monitored_variable `,` $compared_value attr-dict
    }];

    let hasVerifier = 1;
}


def QSRIR_ExecuteOp : QSRIR_Op<"execute", []> {
    let summary = "operand that invokes the execution of a reaction";

    let description = [{
        Executes as a reaction

        Syntax:
```mlir
        qsrir.execute %x
```
    }];

    let arguments = (ins
       SymbolRefAttr:$reaction
    );

    let assemblyFormat = [{
      $reaction attr-dict
    }];

    //let hasVerifier = 1;
}

#endif// QSRIR_OPS
