#pragma once
// Developer builds only: two measurements for the performance pass. Neither changes the picture.
//  Overdraw: with the GPU profiler on, every 600th world scene wraps each depth-writing object draw in an occlusion query;
//    pixels passed / screen pixels = how many layers the opaque world is shaded ("[Overdraw] opaque avg N layers").
//    Hidden object culling sits that one frame out (its queries would nest inside these).
//  D3D threads: with an empty file Data\NVSE\plugins\NVGX_threadlog present at start, counts the main device methods per
//    calling thread and logs them every 600 frames ("[D3DThreads]"). Chains to whatever the device vtable holds.
#ifdef NVR_DEV
#include <d3d9.h>
#include <vector>
#include "GpuProfiler.h"
#include "HiddenObjectCulling.h"
#include "PlaceName.h"

namespace Overdraw {
	inline std::vector<IDirect3DQuery9*> Queries;
	inline size_t Used = 0;
	inline bool Sampling = false, Waiting = false, Open = false;
	inline UInt32 Worlds = 0;
	inline double Pixels = 0;		// samples of the render target
	inline UINT Width = 0, Height = 0;	// screen size

	// After HiddenObjectCulling::BeginWorld.
	inline void BeginWorld(IDirect3DDevice9* device) {
		if (Waiting) {
			DWORD total = 0, one = 0;
			static std::vector<DWORD> answers;
			answers.clear();
			for (size_t i = 0; i < Used; i++) {
				if (Queries[i]->GetData(&one, sizeof(one), 0) != S_OK) return;	// next frame
				answers.push_back(one);
			}
			// A query now and then answers about 2^30 or 2^31 samples, which no single draw can cover (RX 7900 XTX): left out.
			double sum = 0;
			unsigned junk = 0;
			for (DWORD a : answers) {
				if (a >= 0x20000000u) ++junk;
				else sum += a;
			}
			char location[128];
			Place::Name(location, sizeof(location));
			if (Used && Pixels > 0) Logger::Log("[Overdraw] opaque avg %.2f layers (%u depth-writing draws, %u junk answers left out) loc='%s'", sum / Pixels, (unsigned)Used, junk, location);
			Waiting = false;
		}
		if (!device || !GpuProfiler::Active()) return;
		if (++Worlds < 600) return;
		Worlds = 0;
		IDirect3DSurface9* back = nullptr;
		if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back) return;
		D3DSURFACE_DESC desc = {};
		back->GetDesc(&desc);
		back->Release();
		Width = desc.Width;
		Height = desc.Height;
		Pixels = 0;		// set by the first counted draw (its target's sample count)
		Used = 0;
		Sampling = true;
		HiddenObjectCulling::Active = false;
	}

	inline void EndWorld() {
		if (!Sampling) return;
		Sampling = false;
		Waiting = true;
	}

	inline void BeforeDraw(IDirect3DDevice9* device) {
		if (!Sampling || HiddenObjectCulling::Suspended || Used >= 8192) return;
		DWORD zwrite = 0;
		device->GetRenderState(D3DRS_ZWRITEENABLE, &zwrite);
		if (!zwrite) return;
		// Only draws into a screen-sized target: shadow, reflection and other small passes are not part of the ratio.
		IDirect3DSurface9* target = nullptr;
		if (FAILED(device->GetRenderTarget(0, &target)) || !target) return;
		D3DSURFACE_DESC desc = {};
		target->GetDesc(&desc);
		target->Release();
		if (desc.Width != Width || desc.Height != Height) return;
		if (Pixels <= 0) Pixels = (double)desc.Width * desc.Height * (desc.MultiSampleType >= D3DMULTISAMPLE_2_SAMPLES ? (int)desc.MultiSampleType : 1);
		if (Used == Queries.size()) {
			IDirect3DQuery9* q = nullptr;
			if (FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &q))) return;
			Queries.push_back(q);
		}
		Queries[Used]->Issue(D3DISSUE_BEGIN);
		Open = true;
	}

	inline void AfterDraw() {
		if (!Open) return;
		Open = false;
		Queries[Used++]->Issue(D3DISSUE_END);
	}
}

namespace D3DThreads {
	// IDirect3DDevice9 vtable slots.
	struct Method { int slot; const char* name; };
	inline const Method Methods[] = { { 17, "Present" }, { 23, "CreateTexture" }, { 26, "CreateVertexBuffer" }, { 41, "BeginScene" },
		{ 57, "SetRenderState" }, { 65, "SetTexture" }, { 81, "DrawPrimitive" }, { 82, "DrawIndexedPrimitive" },
		{ 94, "SetVSConstantF" }, { 100, "SetStreamSource" }, { 109, "SetPSConstantF" } };
	constexpr int kMethods = sizeof(Methods) / sizeof(Methods[0]), kThreads = 12;
	inline void* Original[kMethods] = {};
	inline void* Hooked[kMethods] = {};
	inline UInt32 Rehooks = 0;
	inline volatile LONG ThreadIds[kThreads] = {}, Counts[kThreads][kMethods] = {};
	inline bool Installed = false;

	inline void Count(int method) {
		const LONG id = (LONG)GetCurrentThreadId();
		for (int t = 0; t < kThreads; t++) {
			if (ThreadIds[t] != id && InterlockedCompareExchange(&ThreadIds[t], id, 0) != 0 && ThreadIds[t] != id) continue;
			InterlockedIncrement(&Counts[t][method]);
			return;
		}
	}

	template <int M, class... A> HRESULT __stdcall Hook(IDirect3DDevice9* device, A... args) {
		Count(M);
		return ((HRESULT(__stdcall*)(IDirect3DDevice9*, A...))Original[M])(device, args...);
	}

	template <int M, class... A> void Patch(void** vtable, HRESULT(__stdcall IDirect3DDevice9::*)(A...)) {
		Original[M] = vtable[Methods[M].slot];
		Hooked[M] = (void*)&Hook<M, A...>;
		SafeWrite32((UInt32)&vtable[Methods[M].slot], (UInt32)Hooked[M]);
	}

	// Tried once, on the first frame.
	inline void Install(IDirect3DDevice9* device) {
		static bool tried = false;
		if (tried || !device) return;
		tried = true;
		if (GetFileAttributesA("Data\\NVSE\\plugins\\NVGX_threadlog") == INVALID_FILE_ATTRIBUTES) return;
		void** vtable = *(void***)device;
		Patch<0>(vtable, &IDirect3DDevice9::Present);
		Patch<1>(vtable, &IDirect3DDevice9::CreateTexture);
		Patch<2>(vtable, &IDirect3DDevice9::CreateVertexBuffer);
		Patch<3>(vtable, &IDirect3DDevice9::BeginScene);
		Patch<4>(vtable, &IDirect3DDevice9::SetRenderState);
		Patch<5>(vtable, &IDirect3DDevice9::SetTexture);
		Patch<6>(vtable, &IDirect3DDevice9::DrawPrimitive);
		Patch<7>(vtable, &IDirect3DDevice9::DrawIndexedPrimitive);
		Patch<8>(vtable, &IDirect3DDevice9::SetVertexShaderConstantF);
		Patch<9>(vtable, &IDirect3DDevice9::SetStreamSource);
		Patch<10>(vtable, &IDirect3DDevice9::SetPixelShaderConstantF);
		Installed = true;
		Logger::Log("[D3DThreads] counting device calls per thread; main thread %u", GetCurrentThreadId());
	}

	// Native Direct3D 9 rewrites vtable entries with its own functions (state changes), which silently dropped the hooks after
	// the first report. Hook again, but only over a pointer inside d3d9.dll: another hooker's pointer may already chain to us.
	// Calls made between a rewrite and the next frame are not counted.
	inline void Rehook(IDirect3DDevice9* device) {
		void** vtable = *(void***)device;
		const HMODULE d3d9 = GetModuleHandleA("d3d9.dll");
		for (int m = 0; m < kMethods; m++) {
			void* now = vtable[Methods[m].slot];
			if (now == Hooked[m]) continue;
			HMODULE owner = nullptr;
			if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)now, &owner) || owner != d3d9) continue;
			Original[m] = now;
			SafeWrite32((UInt32)&vtable[Methods[m].slot], (UInt32)Hooked[m]);
			Rehooks++;
		}
	}

	// Once per frame.
	inline void Frame(IDirect3DDevice9* device) {
		Install(device);
		static UInt32 frames = 0;
		if (!Installed) return;
		Rehook(device);
		if (++frames < 600) return;
		frames = 0;
		Logger::Log("[D3DThreads] hooks put back %u times in the last 600 frames", Rehooks);
		Rehooks = 0;
		for (int t = 0; t < kThreads && ThreadIds[t]; t++) {
			char line[512];
			int used = _snprintf_s(line, sizeof(line), _TRUNCATE, "[D3DThreads] thread %ld:", ThreadIds[t]);
			for (int m = 0; m < kMethods; m++) {
				const LONG n = InterlockedExchange(&Counts[t][m], 0);
				if (!n || used < 0) continue;
				const int w = _snprintf_s(line + used, sizeof(line) - used, _TRUNCATE, " %s %ld", Methods[m].name, n);
				used = w < 0 ? -1 : used + w;
			}
			Logger::Log("%s", line);
		}
	}
}
#endif
