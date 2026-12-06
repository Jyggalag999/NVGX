#include <algorithm>

#include "TAA.h"
#include "../core/GpuProfiler.h"

void TAAEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_TAAData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_TAAPrevProjection", &Constants.PrevProjection);
	TheShaderManager->RegisterConstant("TESR_TAACameraDelta", &Constants.CameraDelta);
	TheShaderManager->RegisterConstant("TESR_TAAWeapon", &Constants.Weapon);
	TheShaderManager->RegisterConstant("TESR_TAASharpen", &Constants.Sharpen);
	TheShaderManager->RegisterConstant("TESR_TAAPrevViewTransform", (D3DXVECTOR4*)&Constants.PrevViewTransform);
}

bool TAAEffect::EnsureTextures() {
	if (HistorySurface) return true;
	if (texturesFailed) return false;
	TheTextureManager->InitTexture("TESR_TAAHistoryBuffer", &HistoryTexture, &HistorySurface, TheRenderManager->width, TheRenderManager->height, D3DFMT_A16B16G16R16F);
	texturesFailed = !HistorySurface;
	if (texturesFailed) Logger::Log("[ERROR] TAA : could not create its history buffer; TAA stays off");
	return !texturesFailed;
}

void TAAEffect::UpdateSettings() {
	const char* s = "Shaders.TAA.Main";
	const float weight = TheSettingManager->GetSettingF(s, "HistoryWeight");
	Settings.HistoryWeight = weight > 0.0f ? std::clamp(weight, 0.5f, 0.97f) : 0.9f;
	const float gamma = TheSettingManager->GetSettingF(s, "ClipGamma");
	Settings.ClipGamma = gamma > 0.0f ? std::clamp(gamma, 0.5f, 2.5f) : 1.0f;
	Settings.Jitter = TheSettingManager->GetSettingI(s, "Jitter") != 0;
	Settings.WeaponTAA = std::clamp(TheSettingManager->GetSettingF(s, "WeaponTAA"), 0.0f, 1.0f);
	Settings.Sharpness = std::clamp(TheSettingManager->GetSettingF(s, "Sharpness"), 0.0f, 1.0f);
	Settings.MipBias = std::clamp(TheSettingManager->GetSettingF(s, "MipBias"), -1.5f, 0.0f);
}

void TAAEffect::UpdateConstants() {
	Constants.Data.x = Settings.HistoryWeight;
	Constants.Data.y = Settings.ClipGamma;
	Constants.Weapon = D3DXVECTOR4(Settings.WeaponTAA, 0.0f, 0.0f, 0.0f);
	Constants.Sharpen = D3DXVECTOR4(Settings.Sharpness, 0.0f, 0.0f, 0.0f);
}

bool TAAEffect::ShouldRender() {
	return !TheSettingManager->Original();
}

void TAAEffect::SetMipBias(float bias) {
	DWORD value = *(DWORD*)&bias;
	for (DWORD sampler = 0; sampler < 16; sampler++)
		TheRenderManager->device->SetSamplerState(sampler, D3DSAMP_MIPMAPLODBIAS, value);
}

void TAAEffect::RememberCamera() {
	Constants.PrevViewTransform = TheRenderManager->viewMatrix;
	Constants.PrevProjection = D3DXVECTOR4(TheRenderManager->projMatrix._11, TheRenderManager->projMatrix._22, 0.0f, 0.0f);
	prevCameraPosition = TheRenderManager->CameraPosition;
}

static float Halton(int index, int base) {
	float result = 0.0f;
	float fraction = 1.0f / (float)base;
	while (index > 0) {
		result += (float)(index % base) * fraction;
		index /= base;
		fraction /= (float)base;
	}
	return result;
}

bool TAAEffect::WillResolveThisFrame() {
	return Enabled && Effect != nullptr && ShouldRender() && Settings.Jitter && HistorySurface &&
		TheSettingManager->SettingsMain.Main.RenderEffects && Player && Player->parentCell &&
		!TheShaderManager->GameState.OverlayIsOn;
}

void TAAEffect::BeginJitter(bool firstWorld) {
	EndJitter();
	if (Enabled && Effect && !HistorySurface) EnsureTextures();
	if (!WillResolveThisFrame()) return;
	NiCamera* camera = WorldSceneGraph ? WorldSceneGraph->camera : nullptr;
	if (!camera || camera->Frustum.Ortho) return;

	const int index = (jitterIndex % 8) + 1;
	const float jitterX = Halton(index, 2) - 0.5f;
	const float jitterY = Halton(index, 3) - 0.5f;
	frustumShiftX = jitterX * (camera->Frustum.Right - camera->Frustum.Left) / (float)TheRenderManager->width;
	frustumShiftY = jitterY * (camera->Frustum.Top - camera->Frustum.Bottom) / (float)TheRenderManager->height;
	camera->Frustum.Left += frustumShiftX;
	camera->Frustum.Right += frustumShiftX;
	camera->Frustum.Top += frustumShiftY;
	camera->Frustum.Bottom += frustumShiftY;
	jitterCamera = camera;
	jitterActive = true;
	TheRenderManager->SetupSceneCamera();

	if (Settings.MipBias < 0.0f) {
		SetMipBias(Settings.MipBias);
		mipBiasActive = true;
	}
}

void TAAEffect::EndJitter() {
	if (mipBiasActive) {
		SetMipBias(0.0f);
		mipBiasActive = false;
	}
	if (!jitterActive) return;
	if (jitterCamera) {
		jitterCamera->Frustum.Left -= frustumShiftX;
		jitterCamera->Frustum.Right -= frustumShiftX;
		jitterCamera->Frustum.Top -= frustumShiftY;
		jitterCamera->Frustum.Bottom -= frustumShiftY;
	}
	jitterActive = false;
	jitterCamera = nullptr;
	frustumShiftX = 0.0f;
	frustumShiftY = 0.0f;
	TheRenderManager->SetupSceneCamera();
}

void TAAEffect::Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) {
	if (!Enabled || Effect == nullptr || !ShouldRender() || !EnsureTextures()) {
		historyValid = false;
		renderTime = 0.0f;
		return;
	}

	auto timer = TimeLogger();
	GpuScope gpuScope(Device, Name);

	if (TheShaderManager->GameState.isCellChanged) historyValid = false;
	if (!historyValid) RememberCamera();
	const D3DXVECTOR4 delta = TheRenderManager->CameraPosition - prevCameraPosition;
	Constants.CameraDelta = D3DXVECTOR4(delta.x, delta.y, delta.z, 0.0f);
	Constants.Data.z = historyValid ? 1.0f : 0.0f;

	FrameChain& chain = TheShaderManager->Chain;
	const bool chained = chain.Owns(RenderTarget, RenderedSurface);
	if (!chained && SourceBuffer && usesSourceBuffer && SourceBuffer != RenderTarget)
		Device->StretchRect(RenderTarget, NULL, SourceBuffer, NULL, D3DTEXF_LINEAR);

	Effect->SetTechnique(Effect->GetTechnique(0));
	SetCT();
	UINT passes = 0;
	bool ok = false;
	if (SUCCEEDED(BeginEffect(&passes))) {
		ok = passes >= 2;
		for (UINT p = 0; p < passes; p++) {
			const bool last = p == passes - 1;
			IDirect3DSurface9* destination;
			bool direct = false;
			if (chained) {
				direct = last && chain.IsDirectFinal(this);
				destination = direct ? chain.FinalSurface() : chain.Output();
			}
			else destination = RenderTarget;
			Device->SetRenderTarget(0, destination);
			GpuScope passScope(Device, PassProfileName(p));
			Effect->BeginPass(p);
			RebindSlotTextures();
			Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			Effect->EndPass();
			if (chained) { if (direct) chain.CommitFinal(); else chain.Commit(); }
			else if (RenderedSurface && RenderedSurface != RenderTarget) Device->StretchRect(RenderTarget, NULL, RenderedSurface, NULL, D3DTEXF_LINEAR);
			// the resolved frame (before sharpening) becomes the history
			if (p == 0) Device->StretchRect(chained ? TheTextureManager->RenderedSurface : RenderTarget, NULL, HistorySurface, NULL, D3DTEXF_NONE);
		}
		EndEffect();
	}
	Device->SetRenderTarget(0, RenderTarget);

	if (ok) {
		RememberCamera();
		historyValid = true;
		jitterIndex = (jitterIndex + 1) % 8;
	}
	else historyValid = false;
	renderTime = timer.LogTime("EffectRecord::Render TAA");
}
