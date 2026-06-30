#ifndef RFLOW_OPS_TD
#define RFLOW_OPS_TD

include "rflow-mlir/Dialect/RFlow/RFlowEnums.td"
include "rflow-mlir/Dialect/RFlow/IR/RFlowAttributes.td"
include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.td"
include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.td"

include "mlir/IR/OpBase.td"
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

    // Define the inputs: an i64 SSA value and an i64 Attribute for the offset
    let arguments = (ins
       I64:$time_val,
       I64Attr:$offset
    );

    let assemblyFormat = [{
      $time_val `,` custom<TimeOffset>($offset) attr-dict
    }];

    let hasVerifier = 1;
}

def QSRIR_WaitUntilLess : QSRIR_Op<"wait_until_less", []> {
    let summary = "operation that halts the execution until the specified variable is less than the operand";

    let description = [{
        Delays the execution until the specified variable is less than the operand

        Syntax:
```mlir
        qsrir.wait_until_less %x, %y
```
    }];

    // Define the inputs: an i64 SSA value and an i64 Attribute for the offset
    let arguments = (ins
       I64:$monitored_variable,
       I64:$compared_value
    );

    let assemblyFormat = [{
      $time_val `,` $compared_value attr-dict
    }];

    let hasVerifier = 1;
}

def QSRIR_WaitUntilGreater : QSRIR_Op<"wait_until_greater", []> {
    let summary = "operation that halts the execution until the specified variable is greater than the operand";

    let description = [{
        Delays the execution until the specified variable is greater than the operand

        Syntax:
```mlir
        qsrir.wait_until_greater %x, %y
```
    }];

    // Define the inputs: an i64 SSA value and an i64 Attribute for the offset
    let arguments = (ins
       I64:$monitored_variable,
       I64:$compared_value
    );

    let assemblyFormat = [{
      $time_val `,` $compared_value attr-dict
    }];

    let hasVerifier = 1;
}

#endif// RFLOW_OPS