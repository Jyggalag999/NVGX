#pragma once

// Compute through our DXVK build (INvgxDxvkExt, nvgx_dxvk_ext.h). Effects that need it call DxvkExt::Get():
// NULL on native D3D9, stock DXVK, an older build of ours, or if the load-time self-test failed.
// Shaders are GLSL in src/core/Compute, compiled into the DLL by tools/build_spv.py.

#include <string>
#include "nvgx_dxvk_ext.h"

namespace DxvkExt {
	// X1: what each compute switch actually did. An effect reports the path it finished this frame; a report older than two
	// seconds is dropped (effect off, no frame), so the menu shows idle rather than a stale answer. Cleared on device reset.
	enum class Path { Pixel, Compute, Failed };
	void			ReportPath(const char* key, const char* owner, Path path, const char* reason = nullptr);
	std::string		PathText(const char* key);	// "" when nothing reported lately; else e.g. "now: Compute (SunShadows)"
	std::string		PathSummary();	// every recent report as one line for the profiler: "BloomCompute(Bloom)=cs BlurCompute(SunShadows)=ps ..." (cs compute, ps pixel passes, FAIL compute failed); "" when none
	void			ResetPaths();
	void			Initialize(IDirect3DDevice9* Device);	// once, at render manager setup
	INvgxDxvkExt*	Get();
	bool			HasSampler();	// NVGX_BIND_SAMPLER_LINEAR (NVGX_DXVK_CAP_SAMPLER)

	// Includes/BlurDepth.hlsl's two DepthBlur passes in compute (Compute/Blur.comp): Source blurred along x into Temp, then
	// along y into Result. Temp and Result are CreateStorageTexture textures of Source's size. Pixels deeper than EndFade get
	// Source's value, so this only replaces passes whose target already holds Source. Radius in pixels per tap step.
	const float		MaxDepthBlurRadius = 10.5f;	// the shader's margin around a run of pixels; wider is faster drawn
	bool			CreateDepthBlur();	// false without the extension, or if the shader cannot be made
	bool			DepthBlur(IDirect3DTexture9* Source, IDirect3DTexture9* Depth, IDirect3DTexture9* Temp, IDirect3DTexture9* Result,
						UINT Width, UINT Height, float Radius, float DepthDrop, float EndFade, float FarZ);
}
