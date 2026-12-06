#pragma once
/*
* SkipRedundantConstants (p84 port, lean: no LinearPreDecode, no lamp hook). Detours on the D3D9 device's
* Set{Vertex,Pixel}ShaderConstantF drop an upload when every register already holds exactly those values.
* The game does no such filtering (NiDX9RenderState::SetPixelShaderConstantF 0xE89910 and
* NiD3DRenderState::SetVertexShaderConstantF 0xE89B10 are bare pass-throughs), so most uploads are repeats.
* Same picture, less CPU work per draw call. Installed at the first frame the setting is on (no restart needed), then
* read live.
* The shadow copy is wiped whenever the device may have lost or overwritten constants behind the filter: Reset,
* ResetEx (D3D9Ex), state block End/Apply; calls made while a state block records, or from another thread, pass
* through untouched (another thread pauses the filter and wipes the copy after 30 quiet frames).
*/
#include <d3d9.h>
#include "OptCounters.h"
#include <emmintrin.h>

namespace ConstantFilter {

	typedef HRESULT(STDMETHODCALLTYPE* SetConstantsFn)(IDirect3DDevice9*, UINT, const float*, UINT);
	typedef HRESULT(STDMETHODCALLTYPE* ResetFn)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
	typedef HRESULT(STDMETHODCALLTYPE* ResetExFn)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*, D3DDISPLAYMODEEX*);
	typedef HRESULT(STDMETHODCALLTYPE* DeviceFn)(IDirect3DDevice9*);
	typedef HRESULT(STDMETHODCALLTYPE* EndStateBlockFn)(IDirect3DDevice9*, IDirect3DStateBlock9**);
	typedef HRESULT(STDMETHODCALLTYPE* ApplyFn)(IDirect3DStateBlock9*);

	enum { Registers = 256 };
	struct Copy {
		float value[Registers][4];
		bool known[Registers];
	};

	inline bool Installed = false;		// install attempted (once)
	inline bool Hooked = false;			// detours are in
	inline bool Broken = false;
	inline bool Enabled = false;		// setting, read live each frame
	inline bool Recording = false;		// between BeginStateBlock and EndStateBlock
	inline bool IsEx = false;			// the device is a D3D9Ex device
	inline DWORD Thread = 0;			// the render thread
	inline volatile LONG ForeignTick = 0;
	inline LONG SeenForeignTick = 0;
	inline bool Foreign = false;
	inline unsigned QuietFrames = 0;
	inline Copy Vertex = {}, Pixel = {};
	inline SetConstantsFn OrigVertex = nullptr, OrigPixel = nullptr;
	inline ResetFn OrigReset = nullptr;
	inline ResetExFn OrigResetEx = nullptr;
	inline DeviceFn OrigBeginStateBlock = nullptr;
	inline EndStateBlockFn OrigEndStateBlock = nullptr;
	inline ApplyFn OrigApply = nullptr;
	inline unsigned StatFrames = 0, StatPauses = 0;
	inline double StatVertexCalls = 0, StatVertexSkipped = 0, StatPixelCalls = 0, StatPixelSkipped = 0, StatWipes = 0;

	inline void Wipe() {
		memset(Vertex.known, 0, sizeof(Vertex.known));
		memset(Pixel.known, 0, sizeof(Pixel.known));
		StatWipes += 1;
	}

	// True when the registers already hold this data; otherwise records it as the new content.
	inline bool Redundant(Copy& copy, UINT start, const float* data, UINT count) {
		if (!data || start >= Registers || start + count > Registers) {
			for (UINT i = start; i < Registers && i < start + count; i++) copy.known[i] = false;
			return false;
		}
		// One register per SSE compare. Integer compare on purpose: bit-exact like memcmp (-0.0 and NaN included).
		UINT i = 0;
		for (; i < count; i++) {
			if (!copy.known[start + i]) break;
			const __m128i held = _mm_loadu_si128(reinterpret_cast<const __m128i*>(copy.value[start + i]));
			const __m128i sent = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data + i * 4));
			if (_mm_movemask_epi8(_mm_cmpeq_epi32(held, sent)) != 0xFFFF) break;
		}
		if (i == count) return count > 0;
		// the registers before i already hold their data
		for (; i < count; i++) {
			_mm_storeu_si128(reinterpret_cast<__m128i*>(copy.value[start + i]), _mm_loadu_si128(reinterpret_cast<const __m128i*>(data + i * 4)));
			copy.known[start + i] = true;
		}
		return false;
	}

	// 1 = filter this call, 0 = pass through and forget the registers, -1 = pass through untouched.
	inline int Use() {
		if (Recording || !Thread) return -1;
		if (GetCurrentThreadId() != Thread) { InterlockedIncrement(&ForeignTick); return -1; }
		if (!Enabled || Broken) return 0;
		if (Foreign || ForeignTick != SeenForeignTick) { if (!Foreign) StatPauses++; Foreign = true; return 0; }
		return 1;
	}

	inline HRESULT STDMETHODCALLTYPE HookVertex(IDirect3DDevice9* self, UINT start, const float* data, UINT count) {
		const int use = Use();
		if (use > 0) {
			StatVertexCalls += 1;
			OPT_COUNT(FilterCalls);
			if (Redundant(Vertex, start, data, count)) { StatVertexSkipped += 1; OPT_COUNT(FilterSkipped); return D3D_OK; }
		}
		else if (use == 0) for (UINT i = start; i < Registers && i < start + count; i++) Vertex.known[i] = false;
		return OrigVertex(self, start, data, count);
	}

	inline HRESULT STDMETHODCALLTYPE HookPixel(IDirect3DDevice9* self, UINT start, const float* data, UINT count) {
		const int use = Use();
		if (use > 0) {
			StatPixelCalls += 1;
			OPT_COUNT(FilterCalls);
			if (Redundant(Pixel, start, data, count)) { StatPixelSkipped += 1; OPT_COUNT(FilterSkipped); return D3D_OK; }
		}
		else if (use == 0) for (UINT i = start; i < Registers && i < start + count; i++) Pixel.known[i] = false;
		return OrigPixel(self, start, data, count);
	}

	inline void StateLost() {
		if (GetCurrentThreadId() == Thread) Wipe(); else InterlockedIncrement(&ForeignTick);
	}

	inline HRESULT STDMETHODCALLTYPE HookReset(IDirect3DDevice9* self, D3DPRESENT_PARAMETERS* parameters) {
		StateLost();
		const HRESULT result = OrigReset(self, parameters);
		StateLost();
		return result;
	}

	inline HRESULT STDMETHODCALLTYPE HookResetEx(IDirect3DDevice9* self, D3DPRESENT_PARAMETERS* parameters, D3DDISPLAYMODEEX* mode) {
		StateLost();
		const HRESULT result = OrigResetEx(self, parameters, mode);
		StateLost();
		return result;
	}

	inline HRESULT STDMETHODCALLTYPE HookBeginStateBlock(IDirect3DDevice9* self) {
		const HRESULT result = OrigBeginStateBlock(self);
		if (SUCCEEDED(result)) Recording = true;
		return result;
	}

	inline HRESULT STDMETHODCALLTYPE HookEndStateBlock(IDirect3DDevice9* self, IDirect3DStateBlock9** block) {
		Recording = false;
		StateLost();
		const HRESULT result = OrigEndStateBlock(self, block);
		StateLost();
		return result;
	}

	inline HRESULT STDMETHODCALLTYPE HookApply(IDirect3DStateBlock9* self) {
		StateLost();	// Apply overwrites constants behind the filter
		const HRESULT result = OrigApply(self);
		StateLost();
		return result;
	}

	inline void Install(IDirect3DDevice9* device) {
		if (Installed || !device) return;
		Installed = true;
		void** vtable = *(void***)device;
		OrigReset = (ResetFn)vtable[16];
		OrigBeginStateBlock = (DeviceFn)vtable[60];
		OrigEndStateBlock = (EndStateBlockFn)vtable[61];
		OrigVertex = (SetConstantsFn)vtable[94];
		OrigPixel = (SetConstantsFn)vtable[109];
		IDirect3DDevice9Ex* ex = nullptr;
		if (SUCCEEDED(device->QueryInterface(__uuidof(IDirect3DDevice9Ex), (void**)&ex)) && ex) {
			IsEx = true;
			OrigResetEx = (ResetExFn)vtable[132];
			ex->Release();
		}
		IDirect3DStateBlock9* block = nullptr;
		if (SUCCEEDED(device->CreateStateBlock(D3DSBT_PIXELSTATE, &block)) && block) {
			OrigApply = (ApplyFn)(*(void***)block)[5];
			block->Release();
		}
		if (!OrigApply) { Logger::Log("SkipRedundantConstants: no state block to hook; filter not installed."); Broken = true; return; }
		DetourTransactionBegin();
		DetourUpdateThread(GetCurrentThread());
		DetourAttach(&(PVOID&)OrigReset, (PVOID)&HookReset);
		if (IsEx && OrigResetEx) DetourAttach(&(PVOID&)OrigResetEx, (PVOID)&HookResetEx);
		DetourAttach(&(PVOID&)OrigBeginStateBlock, (PVOID)&HookBeginStateBlock);
		DetourAttach(&(PVOID&)OrigEndStateBlock, (PVOID)&HookEndStateBlock);
		DetourAttach(&(PVOID&)OrigApply, (PVOID)&HookApply);
		DetourAttach(&(PVOID&)OrigVertex, (PVOID)&HookVertex);
		DetourAttach(&(PVOID&)OrigPixel, (PVOID)&HookPixel);
		const LONG result = DetourTransactionCommit();
		if (result != NO_ERROR) { Broken = true; Logger::Log("SkipRedundantConstants: detours failed (%ld); filter off.", result); return; }
		Hooked = true;
		Wipe();
		Logger::Log("SkipRedundantConstants: installed (device is %s).", IsEx ? "D3D9Ex, ResetEx hooked" : "plain D3D9");
	}

	// Once per frame at the start of the world render, on the render thread.
	inline void BeginFrame(IDirect3DDevice9* device) {
		Thread = GetCurrentThreadId();
		static bool first = true;
		if (first) { first = false; Logger::Log("SkipRedundantConstants: BeginFrame reached, setting %d", (int)TheSettingManager->SettingsMain.Main.SkipRedundantConstants); }
		const bool setting = TheSettingManager->SettingsMain.Main.SkipRedundantConstants;
		if (!Installed && setting) Install(device);
		if (!Hooked) return;
		if (setting && !Enabled) Wipe();
		Enabled = setting;
		const LONG foreignTick = ForeignTick;
		if (foreignTick != SeenForeignTick) {
			if (!Foreign) StatPauses++;
			SeenForeignTick = foreignTick;
			Foreign = true;
			QuietFrames = 0;
		}
		else if (Foreign && ++QuietFrames >= 30) { Foreign = false; Wipe(); }
		if (TheSettingManager->SettingsMain.Profiler.Enabled && ++StatFrames >= 240) {
			const double perFrame = 1.0 / StatFrames;
			Logger::Log("CONSTANT FILTER %s: pixel %.0f calls, %.0f skipped (%.0f%%) | vertex %.0f calls, %.0f skipped (%.0f%%) per frame | copy wiped %.1f times per frame | paused for another thread %u times so far",
				Broken ? "OFF (detours failed)" : !Enabled ? "off" : Foreign ? "paused (another thread)" : "on", StatPixelCalls * perFrame, StatPixelSkipped * perFrame,
				StatPixelCalls > 0 ? 100.0 * StatPixelSkipped / StatPixelCalls : 0.0, StatVertexCalls * perFrame, StatVertexSkipped * perFrame,
				StatVertexCalls > 0 ? 100.0 * StatVertexSkipped / StatVertexCalls : 0.0, StatWipes * perFrame, StatPauses);
			StatFrames = 0;
			StatVertexCalls = StatVertexSkipped = StatPixelCalls = StatPixelSkipped = StatWipes = 0;
		}
	}
}
