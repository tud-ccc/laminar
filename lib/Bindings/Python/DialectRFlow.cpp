//===- DialectRFlow.cpp - Pybind module for RFlow dialect API support
//---------===//
//
// @author  Jiahong Bi (jiahong.bi@tu-dresden.de)
//===----------------------------------------------------------------------===//

#include "mlir-c/IR.h"
#include "mlir-c/Support.h"
#include "mlir/Bindings/Python/Diagnostics.h"
#include "mlir/Bindings/Python/Nanobind.h"
#include "mlir/Bindings/Python/NanobindAdaptors.h"
#include "rflow-mlir-c/Dialect/RFlow.h"

#include <string>

namespace nb = nanobind;

using namespace nanobind::literals;

using namespace llvm;
using namespace mlir;
using namespace mlir::python;
using namespace mlir::python::nanobind_adaptors;

static void populateDialectRFlowSubmodule(nb::module_ m)
{
    //===--------------------------------------------------------------------===//
    // RFlow dialect registration
    //===--------------------------------------------------------------------===//
    auto rflow = m.def_submodule("rflow");

    rflow.def(
        "register_dialect",
        [](MlirContext context, bool load) {
            MlirDialectHandle handle = mlirGetDialectHandle__rflow__();
            mlirDialectHandleRegisterDialect(handle, context);
            if (load) mlirDialectHandleLoadDialect(handle, context);
        },
        nb::arg("context").none() = nb::none(),
        nb::arg("load") = true);

    //===--------------------------------------------------------------------===//
    // InputType
    //===--------------------------------------------------------------------===//
    auto inputType = mlir_type_subclass(m, "InputType", mlirTypeIsAInputType);

    inputType.def_classmethod(
        "get",
        [](nb::object cls, MlirContext context, MlirType elementType) {
            CollectDiagnosticsToStringScope scope(context);
            MlirType type = mlirInputTypeGet(elementType);
            if (mlirTypeIsNull(type))
                throw nb::value_error(scope.takeMessage().c_str());
            return cls(type);
        },
        nb::arg("cls"),
        nb::arg("context").none() = nb::none(),
        nb::arg("element_type"));

    //===--------------------------------------------------------------------===//
    // OutputType
    //===--------------------------------------------------------------------===//
    auto outputType =
        mlir_type_subclass(m, "OutputType", mlirTypeIsAOutputType);

    outputType.def_classmethod(
        "get",
        [](nb::object cls, MlirContext context, MlirType elementType) {
            CollectDiagnosticsToStringScope scope(context);
            MlirType type = mlirOutputTypeGet(elementType);
            if (mlirTypeIsNull(type))
                throw nb::value_error(scope.takeMessage().c_str());
            return cls(type);
        },
        nb::arg("cls"),
        nb::arg("context").none() = nb::none(),
        nb::arg("element_type"));
}

NB_MODULE(_mlirDialectsRFlow, m)
{
    m.doc() = "RFlow dialect.";

    populateDialectRFlowSubmodule(m);
}
