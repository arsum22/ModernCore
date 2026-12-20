// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include <initializer_list>
#include "core/rw_types.h"
#include "core/gta_addrs.h"
#include "retained/capture_policy.h"
#include "retained/instance_prelight.h"

namespace {
int failures;
void Check(bool ok, const char *why)
{
	if (!ok) { ++failures; std::printf("FAIL %s\n", why); }
}

void CheckNativeColorTransition()
{
	using namespace mc;
	rw::RpGeometry geom{};
	rw::RpAtomic atomic{};
	atomic.geometry = &geom;
	rw::RwRGBA colors[3]{};
	rw::RpMeshHeader mesh{0, 1, 0xffff, 3, 0};
	geom.mesh = &mesh;
	geom.numVertices = 3;
	geom.numMorphTargets = 1;
	geom.preLitLum = colors;
	geom.flags = rw::kRpGeomTextured | rw::kRpGeomPrelit;
	// The prior two-stream layout has no writable COLOR0. Neither the buffers
	// nor the COM declaration may be dereferenced when inspecting the metadata.
	rw::D3D9GeometryEntry entry{};
	geom.repEntry = &entry;
	entry.size = 0x40 + 0x24;
	entry.owner = &geom;
	entry.ownerRef = &geom.repEntry;
	entry.destroyNotify = gta::kRwResEntryDestroy;
	entry.serialNumber = mesh.serialNum;
	entry.numMeshes = mesh.numMeshes;
	entry.streams[0] = {reinterpret_cast<void *>(1), 0, 20, 0x12, 1, 0};
	entry.streams[1] = {reinterpret_cast<void *>(2), 0, 12, 4, 1, 0};
	entry.vertexDeclaration = reinterpret_cast<void *>(3);
	entry.totalVertices = 3;
	uintptr_t callbacks[] = {gta::kD3D9DefaultInstance, gta::kD3D9DefaultReinstance};
	geom.lockedSinceLastInst = rw::kPrelightLock;
	retained::FinishRigidCapture(atomic, true);
	auto validate = [&] { return retained::InvalidateStalePrelight(geom, callbacks); };
	Check(validate(), "stale instance not invalidated");
	Check(geom.lockedSinceLastInst == rw::kPrelightLock, "lost pending native prelight update");
	Check(entry.serialNumber != mesh.serialNum, "native fallback reuses a layout with no writable COLOR0");
	Check(!validate(), "duplicate invalidation while pending");
	// Simulate RW's full instance. Both legal color stream placements stay valid.
	entry.serialNumber = mesh.serialNum;
	for (auto &stream : entry.streams) {
		stream.geometryFlags |= rw::kPrelightLock;
		for (int frame = 0; frame < 8; ++frame) {
			retained::FinishRigidCapture(atomic, true);
			Check(!validate() && entry.serialNumber == mesh.serialNum, "valid color layout rebuilt every frame");
		}
		stream.geometryFlags ^= rw::kPrelightLock;
	}
	for (auto &callback : callbacks) {
		++callback;
		Check(!validate(), "custom pipeline invalidated");
		--callback;
	}
	geom.flags |= 0x01000000u;
	Check(!validate(), "native geometry invalidated");
	geom.flags &= ~0x01000000u;
	geom.numMorphTargets = 2;
	Check(!validate(), "atomic-owned morph layout invalidated");
	geom.numMorphTargets = 1;
	geom.lockedSinceLastInst = 0;
	Check(!validate(), "clean geometry invalidated");
	geom.lockedSinceLastInst = rw::kPrelightLock;
	entry.ownerRef = nullptr;
	Check(!validate(), "foreign instance invalidated");
	entry.ownerRef = &geom.repEntry;
	--entry.size;
	Check(!validate(), "unexpected header size accepted");
	++entry.size;
	Check(validate(), "native draw without prior retained capture left unsafe");
}
}

int main()
{
	using namespace mc;
	using namespace mc::retained;
	CheckNativeColorTransition();
	static InstancePrelightCache cache;
	rw::RpGeometry geom{};
	geom.flags = 0x2eu;
	rw::RpAtomic tree{};
	tree.geometry = &geom;
	rw::RwRGBA night{15, 15, 15, 255}, custom{108, 108, 108, 255};
	geom.preLitLum = &night;
	int entry = 1, second = 2;
	// Arizona can substitute gray during instancing and restore the night table before rendering.
	// A preceding custom shader used to send just one of these two draws through the client.
	{
		InstancePrelightProbe probe(geom);
		geom.preLitLum = &custom;
		gfx::NotifyVertexWrite();
		geom.preLitLum = &night;
		geom.repEntry = &entry;
		probe.Finish(cache, tree);
	}
	Check(cache.WasOverridden(geom), "debug session started after instancing lost the color override");
	for (bool shader : {true, false}) {
		const bool useClient = shader || cache.Route(tree, true, false) == PrelightRoute::Client;
		Check((useClient ? custom.r : geom.preLitLum->r) == 108, "external vertex color changed with the preceding shader");
	}
	Check(cache.Route(tree, false, false) == PrelightRoute::Ordinary, "native GTA pipeline changed");
	cache.Evict(&geom);
	Check(!cache.WasOverridden(geom), "eviction retained a stale override");
	Check(cache.Route(tree, true, false) == PrelightRoute::Client, "unknown existing instance was trusted");
	geom.repEntry = nullptr;
	Check(cache.Route(tree, true, false) == PrelightRoute::Observe, "missed initial upload");
	{
		InstancePrelightProbe probe(geom);
		gfx::NotifyVertexWrite();
		geom.repEntry = &second;
		probe.Finish(cache, tree);
	}
	Check(cache.Route(tree, true, false) == PrelightRoute::Ordinary, "unchanged client instancing lost batching");
	Check(cache.Route(tree, true, true) == PrelightRoute::Client, "client-owned dual color streams recaptured");
	geom.repEntry = &entry;
	Check(cache.Route(tree, true, false) == PrelightRoute::Client, "replacement buffer inherited trust");
	geom.repEntry = &second;
	geom.preLitLum = &custom;
	Check(cache.Route(tree, true, false) == PrelightRoute::Client, "changed source inherited trust");
	geom.preLitLum = &night;
	cache.Clear();
	Check(cache.Route(tree, true, false) == PrelightRoute::Client, "reset preserved stale buffer trust");
	{
		InstancePrelightProbe outer(geom);
		{
			InstancePrelightProbe inner(geom);
			geom.preLitLum = &custom;
			gfx::NotifyVertexWrite();
			Check(inner.Changed(), "nested override lost");
		}
		Check(!outer.Changed(), "nested instance contaminated its parent");
		gfx::NotifyVertexWrite();
		Check(outer.Changed(), "outer observer was not restored");
		geom.preLitLum = &night;
	}
	geom.flags |= rw::kRpGeomNormals;
	Check(cache.Route(tree, true, true) == PrelightRoute::Ordinary, "meshes with normals changed");
	std::printf("instance_prelight failures=%d\n", failures);
	return failures ? 1 : 0;
}
