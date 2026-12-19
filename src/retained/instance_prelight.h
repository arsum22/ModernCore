// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "../core/rw_types.h"
#include "../gfx/vertex_write.h"

namespace mc::retained {

enum class PrelightRoute : uint8_t { Ordinary, Observe, Client };

// [SimThread] Only reuse a client instance after seeing it upload the geometry's own
// prelight array. An unobserved instance or a hash collision stays with its owner.
class InstancePrelightCache {
	struct Entry {
		const rw::RpGeometry *geom;
		const void *instance;
		const rw::RwRGBA *colors;
		bool overridden;
	};
	Entry m_entries[8192]{};

	Entry &Slot(const rw::RpGeometry *geom)
	{
		const auto key = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(geom) >> 4u);
		return m_entries[(key * 2654435761u) >> 19];
	}

public:
	PrelightRoute Route(const rw::RpAtomic &atomic, bool externalInstance, bool externalReinstance)
	{
		const auto *geom = atomic.geometry;
		if ((!externalInstance && !externalReinstance) || !geom ||
		    (geom->flags & (rw::kRpGeomPrelit | rw::kRpGeomNormals)) != rw::kRpGeomPrelit ||
		    !(geom->flags & (rw::kRpGeomTextured | rw::kRpGeomTextured2)) || !geom->preLitLum)
			return PrelightRoute::Ordinary;

		// A custom reinstance callback can populate both COLOR0 and COLOR1 independently.
		if (externalReinstance || geom->numMorphTargets > 1 || atomic.repEntry)
			return PrelightRoute::Client;
		if (!geom->repEntry) return PrelightRoute::Observe;
		const auto &e = Slot(geom);
		return e.geom == geom && e.instance == geom->repEntry && e.colors == geom->preLitLum && !e.overridden
			? PrelightRoute::Ordinary : PrelightRoute::Client;
	}

	bool WasOverridden(const rw::RpGeometry &geom)
	{
		const auto &e = Slot(&geom);
		return e.geom == &geom && e.instance == geom.repEntry && e.overridden;
	}

	void Remember(const rw::RpGeometry *geom, bool overridden)
	{
		Slot(geom) = {geom, geom->repEntry, geom->preLitLum, overridden};
	}

	void Evict(const rw::RpGeometry *geom)
	{
		auto &e = Slot(geom);
		if (e.geom == geom) e = {};
	}

	void Clear()
	{
		for (auto &e : m_entries) e = {};
	}
};

class InstancePrelightProbe {
	const rw::RpGeometry &m_geom;
	const rw::RwRGBA *m_colors;
	gfx::VertexWriteObserver m_previous;
	bool m_written = false;
	bool m_changed = false;

	static void OnWrite(void *context)
	{
		auto &probe = *static_cast<InstancePrelightProbe *>(context);
		probe.m_written = true;
		probe.m_changed |= probe.m_geom.preLitLum != probe.m_colors;
	}

public:
	explicit InstancePrelightProbe(const rw::RpGeometry &geom)
		: m_geom(geom), m_colors(geom.preLitLum), m_previous(gfx::g_vertexWriteObserver)
	{
		// The client restores preLitLum before its render callback. Inspect the source at VB unlock.
		gfx::g_vertexWriteObserver = {OnWrite, this};
	}

	~InstancePrelightProbe() { gfx::g_vertexWriteObserver = m_previous; }
	InstancePrelightProbe(const InstancePrelightProbe &) = delete;
	InstancePrelightProbe &operator=(const InstancePrelightProbe &) = delete;

	bool Finish(InstancePrelightCache &cache, const rw::RpAtomic &atomic) const
	{
		if (!m_written || atomic.geometry != &m_geom || !m_geom.repEntry ||
		    m_geom.preLitLum != m_colors) return false;
		cache.Remember(&m_geom, m_changed);
		return !m_changed;
	}

	bool Changed() const { return m_changed; }
};

} // namespace mc::retained
