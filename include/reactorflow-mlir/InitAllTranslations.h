/// Registers all rflow dialect translations.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#pragma once
#include "reactorflow-mlir/Target/DumpReactors/DumpReactors.h"

namespace mlir {
inline void registerAllRflowTranslations()
{
    static bool initOnce = []() {
        rflow::registerDumpReactorsTranslation();
        return true;
    }();
    (void)initOnce;
}
} // namespace mlir