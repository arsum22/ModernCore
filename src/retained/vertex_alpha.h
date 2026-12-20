// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

namespace mc::retained {

// The prelit flag controls whether the shader sees the mesh's vertex alpha.
inline bool VertAlphaBlends(bool hasVertexAlpha, bool hasPrelit)
{
	return hasVertexAlpha && hasPrelit;
}

} // namespace mc::retained
