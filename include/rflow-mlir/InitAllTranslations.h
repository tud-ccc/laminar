/// Registers all rflow dialect translations.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#pragma once
#include "rflow-mlir/Target/DumpReactors/DumpReactors.h"
#include "rflow-mlir/Target/RFlowToReactorUC/ReactorUC.h"
#include "rflow-mlir/Target/RFlowToReactionBodies/RFlowToReactionBodies.h"

namespace mlir {

/// @brief Registers all available rflow dialect translations.
inline void registerAllRFlowTranslations() {
  static bool initOnce = []() {
    rflow::registerDumpReactorsTranslation();
    rflow::registerEmitRFlowToReactorUCTranslation();
    rflow::registerEmitReactionBodies();
    return true;
  }();
  (void)initOnce;
}
} // namespace mlir
