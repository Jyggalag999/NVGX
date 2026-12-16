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
	const UINT width = TheRenderManager->width, height = TheRenderManager->height;
	if (HistorySurface && width == historyWidth && height == historyHeight) return true;
	if (HistorySurface) { HistorySurface->Release(); HistorySurface = nullptr; }
	if (HistoryTexture) { HistoryTexture->Release(); HistoryTexture = nullptr; }
	if (width != historyWidth || height != historyHeight) texturesFailed = false;
	historyWidth = width;
	historyHeight = height;
	historyValid = false;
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
	drawnShiftX = drawnShiftY = 0.0f;
	if (Enabled && Effect) EnsureTextures();
	if (!WillResolveThisFrame()) return;
	NiCamera* camera = WorldSceneGraph ? WorldSceneGraph->camera : nullptr;
	if (!camera || camera->Frustum.Ortho) return;

	const int index = (jitterIndex % 8) + 1;
	const float jitterX = Halton(index, 2) - 0.5f;
	const float jitterY = Halton(index, 3) - 0.5f;
	frustumShiftX = jitterX * (camera->Frustum.Right - camera->Frustum.Left) / (float)TheRenderManager->width;
	frustumShiftY = jitterY * (camera->Frustum.Top - camera->Frustum.Bottom) / (float)TheRenderManager->height;
	drawnShiftX = frustumShiftX;
	drawnShiftY = frustumShiftY;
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

	const double now = TheFrameRateManager->Time;
	const auto& state = TheShaderManager->GameState;
	const auto& view = TheRenderManager->viewMatrix;
	const auto& projection = TheRenderManager->projMatrix;
	const D3DXVECTOR4 move = TheRenderManager->CameraPosition - prevCameraPosition;
	const auto& priorView = Constants.PrevViewTransform;
	const float forward = historyValid ? view._13 * priorView._13 + view._23 * priorView._23 + view._33 * priorView._33 : 1.0f;
	if (!historyValid || state.isCellChanged || state.PipBoyIsOn || now <= lastResolve || now - lastResolve > 0.2 ||
		move.x * move.x + move.y * move.y + move.z * move.z > 90000.0f || forward < 0.7f ||
		fabsf(projection._11 - Constants.PrevProjection.x) > 0.2f * projection._11 ||
		fabsf(projection._22 - Constants.PrevProjection.y) > 0.2f * projection._22)
		historyValid = false;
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
			GpuScope passScope(Device, PassProfileName(p));
			if (FAILED(Device->SetRenderTarget(0, destination)) || FAILED(Effect->BeginPass(p))) { ok = false; break; }
			RebindSlotTextures();
			const HRESULT draw = Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			if (FAILED(Effect->EndPass()) || FAILED(draw)) { ok = false; break; }
			if (chained) { if (direct) chain.CommitFinal(); else chain.Commit(); }
			else if (RenderedSurface && RenderedSurface != RenderTarget) Device->StretchRect(RenderTarget, NULL, RenderedSurface, NULL, D3DTEXF_LINEAR);
			// the resolved frame (before sharpening) becomes the history
			if (p == 0 && FAILED(Device->StretchRect(chained ? TheTextureManager->RenderedSurface : RenderTarget, NULL, HistorySurface, NULL, D3DTEXF_NONE)))
				ok = false;
		}
		ok = SUCCEEDED(EndEffect()) && ok;
	}
	Device->SetRenderTarget(0, RenderTarget);

	if (ok) {
		RememberCamera();
		historyValid = true;
		lastResolve = now;
		jitterIndex = (jitterIndex + 1) % 8;
	}
	else historyValid = false;
	renderTime = timer.LogTime("EffectRecord::Render TAA");
}
