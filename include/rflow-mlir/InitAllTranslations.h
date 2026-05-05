/// Registers all rflow dialect translations.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#pragma once
#include "rflow-mlir/Target/DumpReactors/DumpReactors.h"
#include "rflow-mlir/Target/ReactorUC/ReactorUC.h"

namespace mlir {

/// @brief Registers all available rflow dialect translations.
///        Currently registers the dump-reactors translation.
inline void registerAllRFlowTranslations()
{
    static bool initOnce = []() {
        rflow::registerDumpReactorsTranslation();
        rflow::registerEmitReactorUCTranslation();
        return true;
    }();
    (void)initOnce;
}
} // namespace mlir
