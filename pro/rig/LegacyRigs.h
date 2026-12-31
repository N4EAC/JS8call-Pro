// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "rig/RigController.h"
namespace js8pro {
inline constexpr int commanderRigModel = 9900, hrdRigModel = 9901;
inline constexpr int omniRigOneModel = 9902, omniRigTwoModel = 9903;
void initializeLegacyRigRuntime();
void shutdownLegacyRigRuntime();
std::unique_ptr<RigBackend> makeLegacyRigBackend();
#ifdef _WIN32
std::unique_ptr<RigBackend> makeOmniRigBackend();
#endif
}
