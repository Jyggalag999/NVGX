#include "AmbientLight.h"
#include "../core/GpuProfiler.h"
#include "../core/DxvkExt.h"
#include "../core/Compute/Ssgi.spv.h"

// The night guard of the compute bounce: how much of GIStrength is left outdoors at night, and the linear brightness below
// which a surface gives nothing back.
static const float GINightShare = 0.35f;
static const float GIDimFloor = 0.02f;
static const float GIThickness = 0.25f;	// how thick surfaces are taken to be, as a share of Radius

// Ported from NVR Unofficial Optimized (p84), GPL: half-resolution GTAO-style occlusion with a depth-aware blur and a
// temporal keep, native D3D9 only. Passes (technique AmbientLight): 0 prepare, 1 estimate, 2 blur X, 3 blur Y,
// 4 accumulate, 5 apply. Technique AmbientLightSmooth (2 passes) smooths the normals the estimate reads.

void AmbientLightEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_AmbientLightData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_AmbientLightData2", &Constants.Data2);
}

void AmbientLightEffect::UpdateSettings() {
	const char* s = "Shaders.AmbientLight.Main";
	Constants.Data.x = std::clamp(TheSettingManager->GetSettingF(s, "Radius"), 10.0f, 1000.0f);
	Constants.Data.y = std::clamp(TheSettingManager->GetSettingF(s, "OcclusionStrength"), 0.0f, 4.0f);
	Constants.Data.z = 0.0f;
	Constants.Data.w = std::clamp(TheSettingManager->GetSettingF(s, "DrawDistance"), 500.0f, 50000.0f);
	Constants.Data2.x = std::clamp(TheSettingManager->GetSettingF(s, "DarkestOcclusion"), 0.0f, 1.0f);
	Constants.Data2.y = std::clamp(TheSettingManager->GetSettingF(s, "BrightnessFade"), 0.0f, 4.0f);
	Constants.Data2.z = std::clamp(TheSettingManager->GetSettingF(s, "BlurRadius"), 0.5f, 4.0f);
	Constants.Data2.w = (float)std::clamp(TheSettingManager->GetSettingI(s, "DebugView"), 0, 12);
	giStrength = std::clamp(TheSettingManager->GetSettingF(s, "GIStrength"), 0.0f, 2.0f);
	giCompute = TheSettingManager->GetSettingI(s, "GICompute") != 0;
	temporal = TheSettingManager->GetSettingI(s, "Temporal") != 0;
	noEdgeOutline = TheSettingManager->GetSettingI(s, "NoEdgeOutline") != 0;
	normalSmoothing = std::clamp(TheSettingManager->GetSettingI(s, "NormalSmoothing"), 0, 64);
	normalSmoothingWorld = std::clamp(TheSettingManager->GetSettingF(s, "NormalSmoothingWorld"), 0.0f, 64.0f);
	horizonBias = std::clamp(TheSettingManager->GetSettingF(s, "HorizonBias"), 0.0f, 45.0f);
}

void AmbientLightEffect::EnsureBuffers() {
	if (buffersTried) return;
	buffersTried = true;
	const int width = (TheRenderManager->width + 1) / 2;
	const int height = (TheRenderManager->height + 1) / 2;
	// The prep target only holds view depth (r) and the packed normal (g), so two 32-bit channels keep the same values at half
	// the size (CompactPrep).
	if (TheSettingManager->GetSettingI("Shaders.AmbientLight.Main", "CompactPrep") != 0)
		TheTextureManager->InitTexture("NVR_AmbientLightPrep", &prepTexture, &prepSurface, width, height, D3DFMT_G32R32F);
	if (!prepSurface)
		TheTextureManager->InitTexture("NVR_AmbientLightPrep", &prepTexture, &prepSurface, width, height, D3DFMT_A32B32G32R32F);
	TheTextureManager->InitTexture("NVR_AmbientLight0", &bufferTexture[0], &bufferSurface[0], width, height, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("NVR_AmbientLight1", &bufferTexture[1], &bufferSurface[1], width, height, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("NVR_AmbientLightHistory0", &historyTexture[0], &historySurface[0], width, height, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("NVR_AmbientLightHistory1", &historyTexture[1], &historySurface[1], width, height, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("NVR_AmbientLightOcclusion0", &occlusionHistory[0], &occlusionHistorySurface[0], width, height, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("NVR_AmbientLightOcclusion1", &occlusionHistory[1], &occlusionHistorySurface[1], width, height, D3DFMT_A16B16G16R16F);
}

bool AmbientLightEffect::EnsureComputeGI(UINT Width, UINT Height) {
	INvgxDxvkExt* ext = DxvkExt::Get();
	if (!ext || giFailed) return false;
	if (giShader && giTexture) return true;
	const NvgxBindingType bindings[] = { NVGX_BIND_CONSTANTS, NVGX_BIND_SAMPLED, NVGX_BIND_SAMPLED, NVGX_BIND_SAMPLED, NVGX_BIND_STORAGE };
	if (FAILED(ext->CreateComputeShader(SpvSsgi, sizeof(SpvSsgi), bindings, 5, 96, &giShader)) ||
		FAILED(ext->CreateStorageTexture(Width, Height, 1, D3DFMT_A16B16G16R16F, &giTexture))) {
		Logger::Log("[ERROR] : AmbientLight could not set up the compute bounced light, using the pixel shader");
		giFailed = true;
		return false;
	}
	Logger::Log("AmbientLight: bounced light in compute, %u x %u", Width, Height);
	return true;
}

// Compute/Ssgi.comp: the bounced light from the prepare target and last frame's picture, with the estimate's occlusion
// copied beside it, so the blur reads giTexture in place of the estimate's target.
bool AmbientLightEffect::DispatchComputeGI(UINT Width, UINT Height) {
	const struct { D3DXMATRIX reproject; D3DXVECTOR4 projection, guard; } constants = {
		TheShaderManager->History.Reproject,
		D3DXVECTOR4(TheRenderManager->projMatrix._11, TheRenderManager->projMatrix._22, Constants.Data.x, Constants.Data.w),
		D3DXVECTOR4(GIDimFloor, GIThickness * Constants.Data.x, 0.0f, 0.0f) };
	static_assert(sizeof(constants) == 96, "Ssgi.comp constants");
	const NvgxResource resources[] = { {}, { prepTexture, NULL, NVGX_ALL_MIPS }, { bufferTexture[0], NULL, NVGX_ALL_MIPS },
		{ TheShaderManager->History.Texture, NULL, NVGX_ALL_MIPS }, { giTexture, NULL, 0 } };
	if (SUCCEEDED(DxvkExt::Get()->Dispatch(giShader, resources, 5, &constants, sizeof(constants), (Width + 7) / 8, (Height + 7) / 8, 1)))
		return true;
	Logger::Log("[ERROR] : AmbientLight dispatch failed, using the pixel shader");
	giFailed = true;
	return false;
}

bool AmbientLightEffect::ShouldRender() {
	return Enabled && Effect && !TheShaderManager->GameState.isUnderwater && !TheSettingManager->Original();
}

// Prepare (view depth + normal) and the normal smoothing, both at half resolution. Returns true when the prepare
// target holds the smoothed result, so the main technique skips its own prepare pass.
bool AmbientLightEffect::RenderPrepare(IDirect3DDevice9* Device) {
	prepared = false;
	if (normalSmoothing <= 0 || !Effect) return false;
	D3DXHANDLE technique = Effect->GetTechniqueByName("AmbientLight");
	D3DXHANDLE smooth = Effect->GetTechniqueByName("AmbientLightSmooth");
	D3DVIEWPORT9 original = {};
	D3DSURFACE_DESC half = {};
	D3DXTECHNIQUE_DESC description = {};
	if (!technique || !smooth || !prepTexture || !prepSurface || !bufferTexture[1] || !bufferSurface[1] ||
		FAILED(Effect->GetTechniqueDesc(smooth, &description)) || description.Passes != 2 || FAILED(Device->GetViewport(&original)) ||
		FAILED(bufferSurface[1]->GetDesc(&half))) return false;
	D3DVIEWPORT9 reduced = original;
	reduced.Width = half.Width;
	reduced.Height = half.Height;
	D3DXVECTOR4 layout((float)half.Width / original.Width, (float)half.Height / original.Height, 1.0f / half.Width, 1.0f / half.Height);
	D3DXVECTOR4 edges((float)normalSmoothing, horizonBias * (3.14159265f / 180.0f), normalSmoothingWorld, 0.0f);
	IDirect3DSurface9* depthSurface = nullptr;
	Device->GetDepthStencilSurface(&depthSurface);
	Device->SetDepthStencilSurface(nullptr);
	IDirect3DSurface9* target = nullptr;
	Device->GetRenderTarget(0, &target);
	Effect->SetTechnique(technique);
	SetCT();
	Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_ALLayout"), &layout);
	Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_ALEdges"), &edges);
	Device->SetTexture(5, nullptr);
	Device->SetTexture(6, nullptr);
	Device->SetTexture(15, TheTextureManager->DepthTextureViewModel);
	UINT passes = 0;
	HRESULT result = Device->SetRenderTarget(0, prepSurface);
	if (SUCCEEDED(result)) result = Device->SetViewport(&reduced);
	if (SUCCEEDED(result)) result = BeginEffect(&passes);
	if (SUCCEEDED(result)) {
		result = Effect->BeginPass(0);
		if (SUCCEEDED(result)) {
			result = Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			Effect->EndPass();
		}
		EndEffect();
	}
	if (SUCCEEDED(result)) {
		Effect->SetTechnique(smooth);
		result = BeginEffect(&passes);
		if (SUCCEEDED(result)) {
			for (UINT p = 0; p < 2 && SUCCEEDED(result); ++p) {
				Device->SetTexture(5, p == 0 ? prepTexture : nullptr);
				Device->SetTexture(6, p == 1 ? bufferTexture[1] : nullptr);
				result = Device->SetRenderTarget(0, p == 0 ? bufferSurface[1] : prepSurface);
				if (SUCCEEDED(result)) result = Effect->BeginPass(p);
				if (FAILED(result)) break;
				result = Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
				Effect->EndPass();
			}
			EndEffect();
		}
		Effect->SetTechnique(technique);
	}
	Device->SetTexture(5, nullptr);
	Device->SetTexture(6, nullptr);
	Device->SetTexture(15, nullptr);
	Device->SetRenderTarget(0, target);
	if (target) target->Release();
	Device->SetViewport(&original);
	Device->SetDepthStencilSurface(depthSurface);
	if (depthSurface) depthSurface->Release();
	prepared = SUCCEEDED(result);
	return prepared;
}

void AmbientLightEffect::Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget,
	IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget,
	IDirect3DSurface9* SourceBuffer) {
	if (!ShouldRender()) { renderTime = 0; historyValid = false; return; }
	EnsureBuffers();
	IDirect3DTexture9* scene = TheTextureManager->RenderedTexture;
	D3DXTECHNIQUE_DESC description = {};
	D3DVIEWPORT9 original = {};
	D3DSURFACE_DESC half = {};
	D3DXHANDLE technique = Effect->GetTechniqueByName("AmbientLight");
	if (!scene || !prepTexture || !prepSurface || !bufferTexture[0] || !bufferTexture[1] || !bufferSurface[0] ||
		!bufferSurface[1] || !historyTexture[0] || !historyTexture[1] || !historySurface[0] || !historySurface[1] ||
		!occlusionHistory[0] || !occlusionHistory[1] || !occlusionHistorySurface[0] || !occlusionHistorySurface[1] || !technique ||
		FAILED(Effect->GetTechniqueDesc(technique, &description)) || description.Passes != 6 ||
		FAILED(Device->GetViewport(&original)) || FAILED(bufferSurface[0]->GetDesc(&half))) {
		static bool reported = false;
		if (!reported) Logger::Log("AmbientLight: buffers missing or AmbientLight.fx.hlsl is not the matching version (6 passes), effect skipped.");
		reported = true;
		renderTime = 0;
		return;
	}
	auto timer = TimeLogger();
	GpuScope gpuScope(Device, Name);
	FrameChain& chain = TheShaderManager->Chain;
	const bool chained = chain.Owns(RenderTarget, RenderedSurface);
	IDirect3DSurface9* finalTarget = chained ? chain.Output() : RenderTarget;
	D3DVIEWPORT9 reduced = original;
	reduced.Width = half.Width;
	reduced.Height = half.Height;
	D3DXVECTOR4 layout((float)half.Width / original.Width, (float)half.Height / original.Height, 1.0f / half.Width, 1.0f / half.Height);
	IDirect3DSurface9* depthSurface = nullptr;
	Device->GetDepthStencilSurface(&depthSurface);
	Device->SetDepthStencilSurface(nullptr);

	prepared = RenderPrepare(Device);
	Effect->SetTechnique(technique);
	SetCT();
	Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_ALLayout"), &layout);
	{
		D3DXVECTOR4 edges((float)normalSmoothing, horizonBias * (3.14159265f / 180.0f), normalSmoothingWorld, 0.0f);
		Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_ALEdges"), &edges);
		D3DXVECTOR4 flags(0.0f, noEdgeOutline ? 1.0f : 0.0f, 0.0f, 0.0f);
		Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_ALFlags"), &flags);
	}
	const double now = TheFrameRateManager->Time;
	const bool continuous = historyValid && now - lastTime >= 0.0 && now - lastTime < 0.5 && !TheShaderManager->GameState.isCellChanged;
	const int readIndex = historyIndex, writeIndex = historyIndex ^ 1;
	{
		static const float HistoryShare = 0.9f;
		static const float MotionPixels = 4.0f;
		D3DXVECTOR4 temporalData(temporal && continuous ? HistoryShare : 0.0f, MotionPixels, (float)(frameNumber % 1024), 0.0f);
		D3DXMATRIX reproject;
		D3DXMatrixIdentity(&reproject);
		if (continuous) ViewReprojection(TheRenderManager->viewMatrix, TheRenderManager->InvViewMatrix, lastView, lastInvView, lastProj, &reproject);
		Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_ALTemporal"), &temporalData);
		Effect->SetMatrix(Effect->GetParameterByName(NULL, "NVR_ALReproject"), &reproject);
	}
	const bool gi = giStrength > 0.0f && TheShaderManager->History.Usable();
	// debug views 3 to 11 show the estimate's own output
	const bool computeGI = gi && giCompute && (Constants.Data2.w < 2.5f || Constants.Data2.w > 11.5f) &&
		EnsureComputeGI(half.Width, half.Height);
	bool computed = false;
	{
		// with the compute bounce the estimate pass makes the occlusion alone; the strength is set after the dispatch
		D3DXVECTOR4 giData(gi && !computeGI ? giStrength : 0.0f, 0.0f, 0.0f, 0.0f);
		D3DXMATRIX toScene;
		if (gi) toScene = TheShaderManager->History.Reproject;
		else D3DXMatrixIdentity(&toScene);
		Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_ALGI"), &giData);
		Effect->SetMatrix(Effect->GetParameterByName(NULL, "NVR_ALSceneReproject"), &toScene);
	}
	// A debug view replaces the picture, so the usual capture after this effect would feed the view back into the bounce and
	// fade it to black. Keep the picture as it was before this effect instead.
	if (giStrength > 0.0f && Constants.Data2.w > 0.5f) TheShaderManager->History.Capture(Device, TheTextureManager->RenderedSurface);
	DWORD writeMask1 = 0xF;
	Device->GetRenderState(D3DRS_COLORWRITEENABLE1, &writeMask1);
	Device->SetRenderState(D3DRS_COLORWRITEENABLE1, 0xF);
	UINT passes = 0;
	HRESULT result = BeginEffect(&passes);
	if (SUCCEEDED(result)) {
		for (UINT p = 0; p < 6 && SUCCEEDED(result); ++p) {
			if (p == 0 && prepared) continue;
			const bool apply = p == 5;
			IDirect3DSurface9* destination = apply ? finalTarget : p == 0 ? prepSurface : p == 4 ? historySurface[writeIndex] :
				bufferSurface[p == 2 ? 1 : 0];
			Device->SetTexture(5, nullptr);
			Device->SetTexture(6, nullptr);
			Device->SetTexture(7, nullptr);
			Device->SetTexture(8, nullptr);
			result = Device->SetRenderTarget(0, destination);
			if (SUCCEEDED(result)) result = Device->SetRenderTarget(1, p == 4 ? occlusionHistorySurface[writeIndex] : nullptr);
			if (SUCCEEDED(result)) result = Device->SetViewport(apply ? &original : &reduced);
			if (p == 2 && computeGI && SUCCEEDED(result) && (computed = DispatchComputeGI(half.Width, half.Height))) {
				// night guard: less of it outdoors at night
				D3DXVECTOR4 giData(giStrength * TheShaderManager->GetTransitionValue(1.0f, GINightShare, 1.0f), 0.0f, 0.0f, 0.0f);
				Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_ALGI"), &giData);
			}
			if (SUCCEEDED(result)) result = Effect->BeginPass(p);
			if (FAILED(result)) break;
			if (p > 0) Device->SetTexture(5, prepTexture);
			Device->SetTexture(15, TheTextureManager->DepthTextureViewModel);
			if (p == 2) Device->SetTexture(6, computed ? giTexture : bufferTexture[0]);
			else if (p == 3) Device->SetTexture(6, bufferTexture[1]);
			else if (p == 4) Device->SetTexture(6, bufferTexture[0]);
			else if (p == 5) Device->SetTexture(6, bufferTexture[0]);
			if (p == 4) Device->SetTexture(7, historyTexture[readIndex]);
			else if (p == 5) Device->SetTexture(7, historyTexture[writeIndex]);
			if (p == 4) Device->SetTexture(11, occlusionHistory[readIndex]);
			else if (p == 5) Device->SetTexture(11, occlusionHistory[writeIndex]);
			Device->SetTexture(1, scene);
			if (p == 1 && gi && !computeGI) Device->SetTexture(8, TheShaderManager->History.Texture);
			result = Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			HRESULT endResult = Effect->EndPass();
			if (SUCCEEDED(result)) result = endResult;
		}
		EndEffect();
	}
	Device->SetTexture(5, nullptr);
	Device->SetTexture(6, nullptr);
	Device->SetTexture(7, nullptr);
	Device->SetTexture(8, nullptr);
	Device->SetTexture(11, nullptr);
	Device->SetTexture(15, nullptr);
	Device->SetRenderTarget(1, nullptr);
	Device->SetRenderState(D3DRS_COLORWRITEENABLE1, writeMask1);
	Device->SetTexture(1, TheTextureManager->SourceTexture);
	prepared = false;
	if (gi && giCompute && DxvkExt::Get())
		DxvkExt::ReportPath("GICompute", "AmbientLight", computed ? DxvkExt::Path::Compute : giFailed ? DxvkExt::Path::Failed : DxvkExt::Path::Pixel,
			computed || giFailed ? nullptr : "debug view or buffers not ready");
	if (SUCCEEDED(result)) {
		historyIndex = writeIndex;
		historyValid = true;
		lastView = TheRenderManager->viewMatrix;
		lastInvView = TheRenderManager->InvViewMatrix;
		lastProj = TheRenderManager->projMatrix;
		lastTime = now;
		frameNumber++;
	}
	else historyValid = false;
	Device->SetRenderTarget(0, RenderTarget);
	Device->SetViewport(&original);
	Device->SetDepthStencilSurface(depthSurface);
	if (depthSurface) depthSurface->Release();
	if (SUCCEEDED(result)) {
		if (chained) chain.Commit();
		else Device->StretchRect(RenderTarget, NULL, RenderedSurface, NULL, D3DTEXF_NONE);
	}
	else {
		static bool reported = false;
		if (!reported) Logger::Log("AmbientLight: render failed (%08lx).", result);
		reported = true;
	}
	renderTime = timer.LogTime("AmbientLight::Render");
}
