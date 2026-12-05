/// Registers all rflow dialect translations.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#pragma once
#include "laminar/Target/DumpReactors/DumpReactors.h"
#include "laminar/Target/RFlowToReactorUC/ReactorUC.h"
#include "laminar/Target/RFlowToReactionBodies/RFlowToReactionBodies.h"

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
