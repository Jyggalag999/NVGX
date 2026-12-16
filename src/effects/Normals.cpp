#include "Normals.h"
#include "../core/GpuProfiler.h"

void NormalsEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_NormalsData", &Constants.Data);
}
	
void NormalsEffect::RegisterTextures() {
	// Readers only use rgb (expand(rgb)); alpha is never read. 10 bits per axis is the usual G-buffer normal precision.
	D3DFORMAT format = D3DFMT_A16B16G16R16F;
	if (TheSettingManager->SettingsMain.Main.NormalsPacked10) {
		IDirect3D9* d3d = nullptr;
		IDirect3DDevice9* dev = TheRenderManager->device;
		D3DDISPLAYMODE mode;
		if (dev && SUCCEEDED(dev->GetDirect3D(&d3d)) && SUCCEEDED(dev->GetDisplayMode(0, &mode))) {
			if (SUCCEEDED(d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, mode.Format, D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_FILTER, D3DRTYPE_TEXTURE, D3DFMT_A2B10G10R10)))
				format = D3DFMT_A2B10G10R10;
			else
				Logger::Log("[Normals] A2B10G10R10 not supported as a filtered render target; keeping 16-bit floats");
		}
		if (d3d) d3d->Release();
	}
	TheTextureManager->InitTexture("TESR_NormalsBuffer", &Textures.NormalsTexture, &Textures.NormalsSurface, TheRenderManager->width, TheRenderManager->height, format);
}

void NormalsEffect::RenderNormals(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget) {
	if (!Enabled || !Effect || !Textures.NormalsSurface) return;
	GpuScope gpuScope(Device, Name);
	Effect->SetTechnique(Effect->GetTechnique(0));
	SetCT();
	UINT passes = 0;
	if (FAILED(BeginEffect(&passes))) return;
	// Build normals in the shared buffer, blur horizontally into scratch, then back vertically.
	// Before the frame chain starts, the source copy is idle and has the normals format and extent.
	IDirect3DSurface9* blurSurface = TheTextureManager->SourceSurface;
	IDirect3DTexture9* blurTexture = TheTextureManager->SourceTexture;
	const bool separate = blurSurface && blurTexture && blurSurface != RenderTarget && blurSurface != Textures.NormalsSurface;
	// NormalsSinglePass: the depth reconstruction alone, no blur (two full-screen passes less)
	const UINT count = (separate && passes >= 3 && !TheSettingManager->SettingsMain.Main.NormalsSinglePass) ? 3 : (std::min)(passes, 1u);
	for (UINT pass = 0; pass < count; ++pass) {
		Device->SetTexture(1, nullptr);
		if (FAILED(Device->SetRenderTarget(0, pass == 1 ? blurSurface : Textures.NormalsSurface))) break;
		if (FAILED(Effect->BeginPass(pass))) break;
		if (pass) Device->SetTexture(1, pass == 1 ? Textures.NormalsTexture : blurTexture);
		const HRESULT draw = Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
		Effect->EndPass();
		if (FAILED(draw)) break;
	}
	EndEffect();
	Device->SetTexture(1, nullptr);
	Device->SetRenderTarget(0, RenderTarget);
}