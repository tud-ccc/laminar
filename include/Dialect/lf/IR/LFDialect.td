#ifndef LF_DIALECT_TD
#define LF_DIALECT_TD

include "mlir/IR/DialectBase.td"

def LF_Dialect : Dialect {
  
  let name = "lf";
  
  let cppNamespace = "::mlir::lf";
  
  let summary = "Lingua Franca Dialect";
  
  let description = [{
    The Lingua Franca dialect implements the core constructs of the Lingua
    Franca language within MLIR.
  }];

  
  let extraClassDeclaration = [{
        void registerOps();
        void registerTypes();
        void registerAttributes();
    }];

  let useDefaultAttributePrinterParser = 1;

  let useDefaultTypePrinterParser = 1;
}


#endif // LF_IR_LFDIALECT_TD