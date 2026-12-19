// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma comment(lib, "build/obj/moderncore_test.lib")
#pragma comment(lib, "delayimp.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "winhttp.lib")
#include "gfx/d3d11_device9.h"
#include "retained/ped_skin_batch.h"
#include "core/config.h"
#include <cmath>
#include <cstdio>
#include <memory>

namespace {
using namespace mc;
using namespace mc::gfx;
using Batch = retained::PedSkinBatcher;
using Device = ProxyD3D11Device9;
struct GeometryAccess {
	friend const retained::CachedSkinnedGeometry *Extract(GeometryAccess, Batch &, Device &, rw::RpGeometry &, rw::RpSkin &);
};
template<auto Get>
struct ExtractAccess {
	friend const retained::CachedSkinnedGeometry *Extract(GeometryAccess, Batch &batch, Device &device,
	                                                     rw::RpGeometry &geometry, rw::RpSkin &skin)
	{
		return (batch.*Get)(&device, &geometry, &skin);
	}
};
template struct ExtractAccess<&Batch::GetOrExtract>;
struct Fixture {
	friend void Begin(Fixture, Device &, FrameCmdBuffer *, unsigned);
	friend void Queue(Fixture, Batch &, const rw::RwMatrix &, float);
};
template<auto Frame, auto Cmd, auto Jobs, auto Draws, auto Mats, auto Total>
struct Access {
	friend void Begin(Fixture, Device &dev, FrameCmdBuffer *cmd, unsigned frame)
	{
		(dev.*Frame).store(frame, std::memory_order_relaxed);
		dev.*Cmd = cmd;
		if (cmd) cmd->Reset(frame);
	}
	friend void Queue(Fixture, Batch &batch, const rw::RwMatrix &identity, float x)
	{
		auto root = identity;
		root.pos.x = x;
		const auto index = (batch.*Total)++;
		(batch.*Mats).push_back(root);
		(batch.*Draws).push_back({});
		(batch.*Draws).back().boneOffset = index;
		(batch.*Jobs).push_back({ &identity, 1u, index, 1u, index, index, 1u, root, false, false });
	}
};
template struct Access<&Device::m_frameId, &Device::m_curCmd, &Batch::m_jobs, &Batch::m_draws,
                       &Batch::m_snapMats, &Batch::m_totalBones>;

bool RestartMesh(bool destroy)
{
	auto cmd = std::make_unique<FrameCmdBuffer>();
	auto device = std::make_unique<Device>(nullptr, nullptr, D3DPRESENT_PARAMETERS{}, 0u, D3DDEVTYPE_HAL, 0u);
	auto batch = std::make_unique<Batch>();
	uint16_t indices[] = {0, 1, 2};
	struct { rw::RpMeshHeader header; rw::RpMesh mesh; } meshes = {{0, 1, 1, 3, 0}, {indices, 3, nullptr}};
	rw::RwV3d verts[3] = {{0,0,0}, {1,0,0}, {0,1,0}};
	rw::RpMorphTarget morph{};
	morph.verts = verts;
	rw::RpGeometry geom{};
	geom.numVertices = 3;
	geom.mesh = &meshes.header;
	geom.morphTarget = &morph;
	uint32_t bones[3]{};
	float weights[12] = {1,0,0,0, 1,0,0,0, 1,0,0,0};
	rw::RwMatrix bind{};
	bind.right.x = bind.up.y = bind.at.z = 1;
	rw::RpSkin skin{};
	skin.boneData = {1, 1, nullptr, &bind};
	skin.vertexMaps = {1, bones, weights};
	auto get = [&]() { return Extract(GeometryAccess{}, *batch, *device, geom, skin); };
	Begin(Fixture{}, *device, cmd.get(), 1);
	const auto *first = get();
	if (!first) return false;
	const auto vb = first->baseVertex, ib = first->firstIndex;
	// No cache misses between upload and reuse. Both models can occur in the same replay.
	Begin(Fixture{}, *device, cmd.get(), 40);
	if (get() != first) return false;
	if (destroy) batch->EvictGeometry(&geom);
	++meshes.header.serialNum;
	verts[0].x = 7;
	const auto *next = get();
	if (!next) return false;
	const bool isolated = next->baseVertex != vb && next->firstIndex != ib;
	std::printf("skin replace destroy=%d old=%u/%u new=%u/%u\n", destroy, vb, ib, next->baseVertex, next->firstIndex);
	Begin(Fixture{}, *device, cmd.get(), 55);
	++meshes.header.serialNum;
	const auto *before = get();
	const bool held = before && before->baseVertex != vb && before->firstIndex != ib;
	Begin(Fixture{}, *device, cmd.get(), 56);
	++meshes.header.serialNum;
	const auto *last = get();
	const bool recycled = last && last->baseVertex == vb && last->firstIndex == ib;
	Begin(Fixture{}, *device, nullptr, 0);
	return isolated && held && recycled;
}

bool Run(bool split)
{
	auto cmd = std::make_unique<FrameCmdBuffer>();
	auto device = std::make_unique<Device>(nullptr, nullptr, D3DPRESENT_PARAMETERS{}, 0u, D3DDEVTYPE_HAL, 0u);
	auto batch = std::make_unique<Batch>();
	rw::RwMatrix identity{};
	identity.right.x = identity.up.y = identity.at.z = 1.0f;
	bool ok = true;
	// Repeating the third pose cannot change its carry. A stop, teleport, spike or missing pose breaks history.
	constexpr float positions[] = {0.f, .1f, .2f, .3f, .4f, .4f, .5f, 30.f, 30.1f, 30.2f, 30.3f, 0.f, 30.5f, 30.6f};
	constexpr float expected[] = {0.f, 0.f, -.1f, -.15f, -.175f, 0.f, -.1f, 0.f, -.1f, -.1f, -.15f, 0.f, 0.f, -.1f};
	for (unsigned frame = 1; frame < sizeof(positions) / sizeof(*positions); ++frame) {
		Begin(Fixture{}, *device, cmd.get(), frame);
		if (frame == 11) continue;
		const bool repeat = frame == 3 || frame == 5 || frame == 7 || frame == 8;
		Queue(Fixture{}, *batch, identity, positions[frame]);
		if (repeat) {
			if (split) batch->Flush(device.get());
			Queue(Fixture{}, *batch, identity, positions[frame]);
		}
		batch->Flush(device.get());
		batch->PatchHandoffUPrev(device.get(), frame == 8 ? -1.f : 0.5f);
		unsigned seen = 0;
		for (size_t off = 0; off < cmd->CmdBytes();) {
			const auto *hdr = reinterpret_cast<const CmdHeader *>(cmd->CmdData() + off);
			if (!hdr->size || hdr->size > cmd->CmdBytes() - off) return false;
			off += hdr->size;
			if (hdr->op != CmdOp::RetainedSkinnedBatch) continue;
			const auto &b = *reinterpret_cast<const CmdRetainedSkinnedBatch *>(hdr + 1);
			const auto *draws = reinterpret_cast<const SkinnedDrawSubmit *>(cmd->ArenaPtr(b.itemArenaOff));
			const auto *bones = reinterpret_cast<const float *>(cmd->ArenaPtr(b.boneArenaOff));
			for (unsigned i = 0; i < b.itemCount; ++i) {
				++seen;
				const auto &draw = draws[i];
				if (draw.prevBoneOffset >= b.boneFloat4Count / 3u) return false;
				const float delta = draw.prevBoneOffset == draw.boneOffset ? 0.f : bones[draw.prevBoneOffset * 12u + 4u];
				if (!std::isfinite(delta) || std::fabs(delta - expected[frame]) > 1e-5f) {
					std::printf("FAIL split=%d frame=%u draw=%u delta=%.4f expected=%.4f\n",
					            split, frame, seen, delta, expected[frame]);
					ok = false;
				}
			}
		}
		if (seen != (repeat ? 2u : 1u)) ok = false;
	}
	Begin(Fixture{}, *device, nullptr, 0);
	return ok;
}
}

int main()
{
	mc::g_cfg.cameraInterp = true;
	mc::g_cfg.simHz = 100;
	mc::SetMaxFps(0u, false);
	const bool same = Run(false);
	const bool split = Run(true);
	const bool replace = RestartMesh(false);
	const bool destroy = RestartMesh(true);
	if (!replace || !destroy) return 1;
	if (same && split) std::puts("Skin history: repeated submissions share one previous pose and one carry");
	return same && split ? 0 : 1;
}
