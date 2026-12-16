#include "AvgLuma.h"
#include "../core/GpuProfiler.h"

void AvgLumaEffect::RegisterTextures() {
	TheTextureManager->InitTexture("TESR_AvgLumaBuffer", &Textures.AvgLumaTexture, &Textures.AvgLumaSurface, 1, 1, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("NVR_AvgLumaScratch", &nextTexture, &nextSurface, 1, 1, D3DFMT_A16B16G16R16F);
	if (Textures.AvgLumaSurface) TheRenderManager->device->ColorFill(Textures.AvgLumaSurface, nullptr, 0);
}

void AvgLumaEffect::RenderMeter(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget) {
	if (!Enabled || !Effect || !Textures.AvgLumaSurface || !nextSurface) return;
	GpuScope gpuScope(Device, Name);
	Effect->SetTechnique(Effect->GetTechnique(0));
	const double now = TheFrameRateManager->Time;
	const bool seed = lastSample < 0.0 || now <= lastSample || now - lastSample > 0.5 ||
		(TheShaderManager->GameState.isCellChanged && (!TheShaderManager->GameState.isExterior || !wasExterior));	// walking over an exterior cell border is no cut
	wasExterior = TheShaderManager->GameState.isExterior;
	Effect->SetFloat(Effect->GetParameterByName(NULL, "NVR_SeedMeter"), seed ? 1.0f : 0.0f);
	SetCT();
	UINT passes = 0;
	if (FAILED(BeginEffect(&passes))) return;
	bool published = false;
	if (passes == 1 && SUCCEEDED(Device->SetRenderTarget(0, nextSurface)) && SUCCEEDED(Effect->BeginPass(0))) {
		const HRESULT draw = Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
		published = SUCCEEDED(Effect->EndPass()) && SUCCEEDED(draw);
	}
	published = SUCCEEDED(EndEffect()) && published;
	Device->SetRenderTarget(0, RenderTarget);
	if (published) {
		std::swap(Textures.AvgLumaTexture, nextTexture);
		std::swap(Textures.AvgLumaSurface, nextSurface);
		lastSample = now;
	}
}