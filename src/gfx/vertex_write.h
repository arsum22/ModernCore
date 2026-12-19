// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

namespace mc::gfx {

// [SimThread] Only active inside an external RenderWare instancer on this thread.
struct VertexWriteObserver {
	void (*notify)(void *);
	void *context;
};
inline thread_local VertexWriteObserver g_vertexWriteObserver{};

inline void NotifyVertexWrite()
{
	if (g_vertexWriteObserver.notify)
		g_vertexWriteObserver.notify(g_vertexWriteObserver.context);
}

} // namespace mc::gfx
