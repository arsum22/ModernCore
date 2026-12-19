// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include <initializer_list>
#include "core/rw_types.h"
#include "retained/instance_prelight.h"

namespace {
int failures;
void Check(bool ok, const char *why)
{
	if (!ok) { ++failures; std::printf("FAIL %s\n", why); }
}
}

int main()
{
	using namespace mc;
	using namespace mc::retained;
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
