#ifndef RHPAL_OPS_TD
#define RHPAL_OPS_TD

include "laminar/Dialect/RHPAL/IR/RHPALBase.td"

include "mlir/Dialect/LLVMIR/LLVMOpBase.td"
include "mlir/IR/OpBase.td"
include "mlir/IR/BuiltinAttributes.td"
include "mlir/IR/OpAsmInterface.td"
include "mlir/IR/SymbolInterfaces.td"
include "mlir/Interfaces/SideEffectInterfaces.td"

def RHPAL_SetCompareTimeOp : RHPAL_Op<"set_compare_time", []> {
    let summary = "This writes the compare time into a register which is consumed by the delay_until or wait_until";

    let description = [{
```mlir
        rhpal.set_compare_time %compare_time
```
    }];

    let arguments = (ins
       I64:$compare_time
    );

    let assemblyFormat = [{
      $compare_time attr-dict
    }];
}

def RHPAL_DelayUntilOp : RHPAL_Op<"delay_until", []> {
    let summary = "Suspend execution until physical time reaches the compare time";

    let description = [{
Has the side effect of consuming the previously configured register (configured by set_compare_time) hence these are not allowed to be re-ordered

        Syntax:
```mlir
        rhpal.delay_until
```
    }];

    let arguments = (ins
    );

    let assemblyFormat = [{
      attr-dict
    }];
}

def RHPAL_WaitUntilOp : RHPAL_Op<"wait_until", []> {
    let summary = "Suspend execution until physical time reaches the compare time or an intterupt occurs";

    let description = [{
Has the side effect of consuming the previously configured register (configured by set_compare_time) hence these are not allowed to be re-ordered

        Syntax:
```mlir
        rhpal.wait_until
```
    }];

    let arguments = (ins
    );

    let assemblyFormat = [{
      attr-dict
    }];
}



def RHPAL_AwaitOp : RHPAL_Op<"await", []> {
    let summary = "This awaits a rallypoint, will unblock the execution when a signal is received";

    let description = [{
```mlir
        rhpal.await %rallypoint
```
    }];

    let arguments = (ins
       Index:$rallypoint
    );

    let assemblyFormat = [{
      $rallypoint attr-dict
    }];
}

def RHPAL_SignalOp : RHPAL_Op<"signal", []> {
    let summary = "This signals a neighbor that blocks on an await to resume executing";

    let description = [{
```mlir
        rhpal.signal %rallypoint
```
    }];

    let arguments = (ins
       Index:$rallypoint
    );

    let assemblyFormat = [{
      $rallypoint attr-dict
    }];
}

def RHPAL_PortalConfigureBasePtrOp : RHPAL_Op<"portal_conf_base_ptr", []> {
    let summary = "This writes the base pointer of a receive or send memory portal";

    let description = [{
The address needs to be in specific regions based on if its a receive or send portal.

```mlir
        rhpal.portal_conf_base_ptr %base_pointer : !llvm.ptr
```
    }];

    let arguments = (ins
       LLVM_AnyPointer:$base_pointer
    );

    let assemblyFormat = [{
      $base_pointer `:` type($base_pointer) attr-dict
    }];
}

def RHPAL_PortalConfigureSizeOp : RHPAL_Op<"portal_conf_size", []> {
    let summary = "This writes the size of a receive or send memory portal";

    let description = [{
    Size needs to be a power of two. This is verified when the size is a constant.
```mlir
        rhpal.portal_conf_size %size
```
    }];

    let arguments = (ins
       Index:$size
    );

    let hasVerifier = 1;

    let assemblyFormat = [{
      $size attr-dict
    }];
}

def RHPAL_SendPortalSetupOp : RHPAL_Op<"send_portal", []> {
    let summary = "This writes the portal id, consumes the previously configured size, and establishes the send portal";

    let description = [{
```mlir
        rhpal.send_portal %portal_id
```
    }];

    let arguments = (ins
       Index:$portal_id
    );

    let assemblyFormat = [{
      $portal_id attr-dict
    }];
}

def RHPAL_ReceivePortalSetupOp : RHPAL_Op<"receive_portal", []> {
    let summary = "This writes the portal id, consumes the previously configured size, and establishes a receive portal";

    let description = [{
```mlir
        rhpal.receive_portal %portal_id
```
    }];

    let arguments = (ins
       Index:$portal_id
    );

    let assemblyFormat = [{
      $portal_id attr-dict
    }];
}

#endif // RHPAL_OPS_TD
