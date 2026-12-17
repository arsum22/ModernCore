// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

namespace mc::sim {

// Installs SSE2 RenderWare math (RwV3dTransformPoint/Points/Vector/Vectors, RwV3dLength, RwV2dLength,
// _rwSqrt, _rwInvSqrt, RwMatrixMultiply, iterative _rwFrameSyncHierarchyLTM) and CCollision::TestLineSphere.
void InstallRwMathOpt();

} // namespace mc::sim
