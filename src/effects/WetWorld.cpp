#include <algorithm>
#include <cmath>

#include "WetWorld.h"
#include "../core/GpuProfiler.h"
#include "../core/DxvkExt.h"
#include "../core/Compute/HiZ.spv.h"
#include "../core/Compute/SsrArgs.spv.h"
#include "../core/Compute/SsrClassify.spv.h"
#include "../core/Compute/SsrTrace.spv.h"

// One actor: a ring under a foot each time it has moved a step, left and right of its path in turn.
void WetWorldEffect::TrackStep(UInt32 id, float x, float y, float z, float heading, float size, double now) {
	auto found = stepTracks.find(id);
	if (found == stepTracks.end()) {
		stepTracks[id] = { x, y, false };
		return;
	}
	StepTrack& track = found->second;
	const float dx = x - track.x, dy = y - track.y;
	const float dist = sqrtf(dx * dx + dy * dy);
	if (dist < 45.0f * size) return;
	track.x = x;
	track.y = y;
	if (dist > 270.0f * size) return;	// moved by a script or fast travel
	const float side = (track.left ? -8.0f : 8.0f) * size;	// beside the path (heading is clockwise from +Y)
	track.left = !track.left;
	stepRings[stepNext] = { x + cosf(heading) * side, y - sinf(heading) * side, z, now };
	stepNext = (stepNext + 1) % StepSlots;
}

// Collects steps of the player and nearby actors while there are puddles, and packs the live rings for the shader.
void WetWorldEffect::UpdateSteps() {
	const double now = TheFrameRateManager->Time;
	const bool active = Enabled && footstepRipples && Constants.Data.z > 0.1f && TheShaderManager->GameState.isExterior && Player && Tes && Tes->gridCellArray;
	if (!active) {
		stepTracks.clear();
		for (StepRing& ring : stepRings) ring.born = -StepLife;
		Constants.StepData.x = 0.0f;
		return;
	}
	if (now - lastStepWalk >= 0.05) {
		lastStepWalk = now;
		if (stepTracks.size() > 256) stepTracks.clear();
		const float px = Player->pos.x, py = Player->pos.y, reach = 1500.0f;
		GridCellArray* cells = Tes->gridCellArray;
		const UInt32 count = cells->size * cells->size;
		for (UInt32 i = 0; i < count; i++) {
			TESObjectCELL* cell = cells->GetCell(i);
			if (!cell || cell->IsInterior()) continue;
			for (TList<TESObjectREFR>::Entry* entry = &cell->objectList.First; entry; entry = entry->next) {
				TESObjectREFR* ref = entry->item;
				if (!ref || ref == Player || !ref->baseForm) continue;
				const UInt8 type = ref->baseForm->formType;
				if (type != TESForm::FormType::kFormType_NPC && type != TESForm::FormType::kFormType_Creature) continue;
				if (fabsf(ref->pos.x - px) > reach || fabsf(ref->pos.y - py) > reach || !ref->GetNode()) continue;
				TrackStep(ref->refID, ref->pos.x, ref->pos.y, ref->pos.z, ref->rot.z, std::clamp(ref->scale, 0.5f, 2.0f), now);
			}
		}
		TrackStep(Player->refID, px, py, Player->pos.z, Player->rot.z, 1.0f, now);	// last: in a crowd its ring is the newest
	}
	int used = 0;
	for (const StepRing& ring : stepRings) {
		const double age = (now - ring.born) / StepLife;
		if (ring.born <= 0.0 || age < 0.0 || age >= 1.0) continue;
		Constants.Steps[used++] = D3DXVECTOR4(ring.x, ring.y, ring.z, (float)age);
	}
	Constants.StepData = D3DXVECTOR4((float)used, 55.0f, 0.32f, 0.0f);
	if (used && !stepLogged) {
		stepLogged = true;
		Logger::Log("WetWorld: first footstep ring at %.0f %.0f (%i actors followed)", Constants.Steps[0].x, Constants.Steps[0].y, (int)stepTracks.size());
	}
}

void WetWorldEffect::UpdateConstants() {
	// Rain fall & puddles
	if (TheShaderManager->GameState.isRainy && Constants.PuddlesAnimator.switched == false) {
		// it just started raining
		Constants.PuddlesAnimator.switched = true;
		Constants.PuddlesAnimator.Start(increaseRate, 1);
		Logger::Log("WetWorld: rain started, puddles %.2f -> full over %.2f game hours", Constants.PuddlesAnimator.GetValue(), increaseRate);
	}
	else if (!TheShaderManager->GameState.isRainy && Constants.PuddlesAnimator.switched) {
		// it just stopped raining
		Constants.PuddlesAnimator.switched = false;
		Constants.PuddlesAnimator.Start(decreaseRate, 0);
		Logger::Log("WetWorld: rain stopped, puddles %.2f -> dry over %.2f game hours", Constants.PuddlesAnimator.GetValue(), decreaseRate);
	}
	Constants.Data.x = TheShaderManager->Effects.Rain->Constants.Data.x;
	Constants.Data.y = TheShaderManager->GameState.isRainy;
	Constants.Data.z = Constants.PuddlesAnimator.GetValue();
	// the ground is wet while snow melts after a storm (SnowAccumulation depth: Melt to wet)
	Constants.Data.z = (std::max)(Constants.Data.z, TheShaderManager->Effects.SnowAccumulation->meltWet);

	BloodStainsEffect* blood = TheShaderManager->Effects.BloodStains;
	if (blood && !blood->Enabled) blood->Constants.Params.x = 0.0f;	// switched off: its constants are not updated any more

	if (Constants.Data.x || Constants.Data.z) TheShaderManager->orthoRequired = true; // mark ortho map calculation as necessary
	UpdateSteps();
}

void WetWorldEffect::UpdateSettings() {
	increaseRate = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "Increase");
	decreaseRate = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "Decrease");

	Constants.Coeffs.x = max(TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleRoughness"), 0.001f);
	Constants.Coeffs.y = max(TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "WetRoughness"), 0.001f);
	Constants.Coeffs.z = max(TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "Reflection"), 0.0001f); // 0 means "not sent" to the shader (full reflection), so off is sent as a tiny value
	Constants.Data.w = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "Amount");
	Constants.Look.x = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleWater");
	Constants.Look.y = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleTint");
	Constants.Look.z = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleWaveScale");
	Constants.Look.w = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleWaveStrength");
	Constants.Tint.x = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleTintColorR");
	Constants.Tint.y = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleTintColorG");
	Constants.Tint.z = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleTintColorB");
	// Quality picks the expensive options together; a key set to its own value (not the "follow Quality" one) wins.
	const int quality = std::clamp(TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "Quality"), 1, 3); // 1 Low, 2 Medium, 3 High
	int reflectionMode = TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "ReflectionMode"); // 0 sky only, 1 screen space, 2-5 debug views
	if (reflectionMode < 0) reflectionMode = quality >= 2 ? 1 : 0;
	int reflectionSteps = TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "ReflectionSteps");
	if (reflectionSteps <= 0) reflectionSteps = quality == 2 ? 12 : 24;
	float reflectionDistance = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "ReflectionDistance"); // metres
	if (reflectionDistance <= 0.0f) reflectionDistance = quality == 2 ? 100.0f : 200.0f;
	Constants.Tint.w = (float)reflectionMode;
	Constants.Coeffs.w = (float)reflectionSteps;
	Constants.Ray.x = reflectionDistance * 75.0f;	// game units
	// puddle water levels: flat puddle depth; hollows up to about 320 units wide fill, low ground searched over 720 units;
	// patch noise about 220 units across; a hollow's brim is never more than PuddleMaxRise above the low ground
	Constants.Level = D3DXVECTOR4(std::clamp(TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleDepth"), 0.0f, 20.0f), 720.0f, 220.0f,
		std::clamp(TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleMaxRise"), 1.0f, 60.0f));
	Constants.Wet.x = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "WetLook");
	Constants.Wet.y = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "WetDarkening");
	Constants.Wet.z = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "WetSaturation");
	Constants.Wet.w = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "WetSheen");
	keepComposite = TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "KeepComposite") != 0;
	hiZTrace = TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "ReflectionTrace") == 1;
	hiZComputeSetting = TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "HiZCompute") != 0;
	ssrSetting = TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "SsrCompute") != 0;
	litSetting = TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "ReflectionLit") != 0;
	footstepRipples = TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "FootstepRipples") != 0;
}

void WetWorldEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_WetWorldCoeffs", &Constants.Coeffs);
	TheShaderManager->RegisterConstant("TESR_WetWorldData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_WetWorldLook", &Constants.Look);
	TheShaderManager->RegisterConstant("TESR_WetWorldWet", &Constants.Wet);
	TheShaderManager->RegisterConstant("TESR_WetWorldTint", &Constants.Tint);
	TheShaderManager->RegisterConstant("TESR_WetWorldLevel", &Constants.Level);
	TheShaderManager->RegisterConstant("TESR_WetWorldRay", &Constants.Ray);
	TheShaderManager->RegisterConstant("TESR_WetWorldLights", &Constants.Lights);
	TheShaderManager->RegisterConstant("TESR_WetWorldSteps", &Constants.Steps[0]);
	TheShaderManager->RegisterConstant("TESR_WetWorldStepData", &Constants.StepData);
}

void WetWorldEffect::RegisterTextures() {
	// created on first use at the ortho map's size (EnsureMask); the name must exist before the effect is loaded
	TheTextureManager->RegisterTexture("TESR_WetMaskBuffer", (IDirect3DBaseTexture9**)&MaskTexture);
	TheTextureManager->RegisterTexture("TESR_ReflectionSource", (IDirect3DBaseTexture9**)&ReflectionTexture);
	TheTextureManager->RegisterTexture("TESR_HiZBuffer", (IDirect3DBaseTexture9**)&TraceTexture);
}

void WetWorldEffect::ReleaseHiZ() {
	for (int i = 0; i < HiZLevels; i++) {
		if (HiZLevelSurface[i]) { HiZLevelSurface[i]->Release(); HiZLevelSurface[i] = nullptr; }
		if (HiZLevelTexture[i]) { HiZLevelTexture[i]->Release(); HiZLevelTexture[i] = nullptr; }
	}
	if (HiZTexture) { HiZTexture->Release(); HiZTexture = nullptr; }
	hiZWidth = hiZHeight = 0;
}

bool WetWorldEffect::EnsureHiZ(IDirect3DDevice9* Device) {
	const UInt32 width = TheRenderManager->width, height = TheRenderManager->height;
	const bool compute = UseHiZCompute();
	if (HiZTexture && hiZWidth == width && hiZHeight == height && hiZStorage == compute) return true;
	ReleaseHiZ();
	hiZStorage = compute;
	UINT w = max(width / 2, 1u), h = max(height / 2, 1u);
	const HRESULT created = compute
		? DxvkExt::Get()->CreateStorageTexture(w, h, HiZLevels, D3DFMT_R32F, &HiZTexture)
		: Device->CreateTexture(w, h, HiZLevels, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, &HiZTexture, NULL);
	if (FAILED(created)) {
		if (compute) { hiZComputeFailed = true; return EnsureHiZ(Device); }
		static bool reported = false;
		if (!reported) Logger::Log("[ERROR] : WetWorld could not create the Hi-Z pyramid");
		reported = true;
		return false;
	}
	for (int i = 0; i < HiZLevels; i++, w = max(w / 2, 1u), h = max(h / 2, 1u)) {
		hiZSize[i] = D3DXVECTOR2((float)w, (float)h);
		if (compute) continue;	// written straight into the mip chain
		if (FAILED(Device->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, &HiZLevelTexture[i], NULL))) { ReleaseHiZ(); return false; }
		HiZLevelTexture[i]->GetSurfaceLevel(0, &HiZLevelSurface[i]);
	}
	hiZWidth = width;
	hiZHeight = height;
	Logger::Log("WetWorld Hi-Z pyramid: %i levels from %i x %i (%s)", HiZLevels, (int)hiZSize[0].x, (int)hiZSize[0].y, compute ? "one compute dispatch" : "D3D9 passes");
	return true;
}

bool WetWorldEffect::UseHiZCompute() {
	INvgxDxvkExt* ext = DxvkExt::Get();
	if ((!hiZComputeSetting && !UseSsrCompute()) || hiZComputeFailed || !ext) return false;
	if (!HiZShader) {
		const NvgxBindingType bindings[8] = { NVGX_BIND_CONSTANTS, NVGX_BIND_SAMPLED, NVGX_BIND_STORAGE, NVGX_BIND_STORAGE,
			NVGX_BIND_STORAGE, NVGX_BIND_STORAGE, NVGX_BIND_STORAGE, NVGX_BIND_STORAGE };
		if (FAILED(ext->CreateComputeShader(SpvHiZ, sizeof(SpvHiZ), bindings, 8, 16, &HiZShader))) {
			Logger::Log("[ERROR] : WetWorld could not create the Hi-Z compute shader, using the D3D9 passes");
			hiZComputeFailed = true;
			return false;
		}
	}
	return true;
}

// All six levels in one dispatch: one group per texel of the last level (HiZ.comp).
bool WetWorldEffect::DispatchHiZ() {
	static_assert(HiZLevels == 6, "HiZ.comp writes six levels");
	const struct { int width, height; float farZ, unused; } constants = { (int)hiZWidth, (int)hiZHeight, TheRenderManager->CameraData.y, 0.0f };
	NvgxResource resources[2 + HiZLevels] = {};
	resources[1] = { TheShaderManager->Effects.CombineDepth->Textures.CombinedDepthTexture, NULL, NVGX_ALL_MIPS };
	for (int i = 0; i < HiZLevels; i++) resources[2 + i] = { HiZTexture, NULL, (uint32_t)i };
	if (SUCCEEDED(DxvkExt::Get()->Dispatch(HiZShader, resources, 2 + HiZLevels, &constants, sizeof(constants),
		(uint32_t)hiZSize[HiZLevels - 1].x, (uint32_t)hiZSize[HiZLevels - 1].y, 1)))
		return true;
	Logger::Log("[ERROR] : WetWorld Hi-Z dispatch failed, using the D3D9 passes");
	hiZComputeFailed = true;
	return false;
}

// Technique 2: pass 0 makes the half-res level from the depth buffer, pass 1 each further level from the one before (nearest depth wins).
bool WetWorldEffect::BuildHiZ(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget) {
	D3DXHANDLE technique = Effect->GetTechnique(2);
	if (!technique || !EnsureHiZ(Device)) return false;
	GpuScope scope(Device, "WetWorld.HiZ");
	if (hiZStorage) return DispatchHiZ();	// on failure this frame traces in fixed steps, the next one rebuilds with D3D9
	Effect->SetTechnique(technique);
	SetCT();
	D3DVIEWPORT9 original = {};
	Device->GetViewport(&original);
	UINT passes = 0;
	if (FAILED(BeginEffect(&passes))) return false;
	D3DXHANDLE source = Effect->GetParameterByName(NULL, "NVR_HiZSource");
	D3DXVECTOR2 from((float)hiZWidth, (float)hiZHeight);
	for (int i = 0; i < HiZLevels && passes == 2; i++) {
		D3DXVECTOR4 sizes(from.x, from.y, hiZSize[i].x, hiZSize[i].y);
		Effect->SetVector(source, &sizes);
		Device->SetRenderTarget(0, HiZLevelSurface[i]);	// also sets the viewport to the level's size
		Effect->BeginPass(i ? 1 : 0);
		Device->SetTexture(14, i ? HiZLevelTexture[i - 1] : nullptr);
		Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
		Effect->EndPass();
		from = hiZSize[i];
	}
	EndEffect();
	Device->SetTexture(14, nullptr);
	Device->SetRenderTarget(0, RenderTarget);
	Device->SetViewport(&original);
	for (int i = 0; i < HiZLevels; i++) {
		IDirect3DSurface9* level = nullptr;
		if (FAILED(HiZTexture->GetSurfaceLevel(i, &level))) return false;
		HRESULT copied = Device->StretchRect(HiZLevelSurface[i], NULL, level, NULL, D3DTEXF_NONE);
		level->Release();
		if (FAILED(copied)) return false;
	}
	return passes == 2;
}

bool WetWorldEffect::UseSsrCompute() {
	INvgxDxvkExt* ext = DxvkExt::Get();
	if (!ssrSetting || ssrFailed || !ext) return false;
	if (SsrShader[2]) return true;
	const NvgxBindingType args[] = { NVGX_BIND_BUFFER };
	const NvgxBindingType classify[] = { NVGX_BIND_CONSTANTS, NVGX_BIND_SAMPLED, NVGX_BIND_SAMPLED, NVGX_BIND_STORAGE, NVGX_BIND_BUFFER };
	const NvgxBindingType trace[] = { NVGX_BIND_CONSTANTS, NVGX_BIND_SAMPLED, NVGX_BIND_SAMPLED, NVGX_BIND_STORAGE, NVGX_BIND_BUFFER };
	if (FAILED(ext->CreateComputeShader(SpvSsrArgs, sizeof(SpvSsrArgs), args, 1, 0, &SsrShader[0])) ||
		FAILED(ext->CreateComputeShader(SpvSsrClassify, sizeof(SpvSsrClassify), classify, 5, sizeof(SsrClassifyConstants), &SsrShader[1])) ||
		FAILED(ext->CreateComputeShader(SpvSsrTrace, sizeof(SpvSsrTrace), trace, 5, sizeof(SsrTraceConstants), &SsrShader[2]))) {
		Logger::Log("[ERROR] : WetWorld could not create the reflection compute shaders, tracing in the pixel shader");
		ssrFailed = true;
		return false;
	}
	return true;
}

void WetWorldEffect::ReleaseSsr() {
	if (SsrRays) { SsrRays->Release(); SsrRays = nullptr; }
	if (SsrTiles) { SsrTiles->Release(); SsrTiles = nullptr; }
	ssrWidth = ssrHeight = 0;
}

bool WetWorldEffect::EnsureSsr(IDirect3DDevice9* Device) {
	const UInt32 width = TheRenderManager->width, height = TheRenderManager->height;
	if (SsrRays && ssrWidth == width && ssrHeight == height) return true;
	ReleaseSsr();
	INvgxDxvkExt* ext = DxvkExt::Get();
	const UINT w = (width + 1) / 2, h = (height + 1) / 2;
	if (FAILED(ext->CreateStorageTexture(w, h, 1, D3DFMT_A32B32G32R32F, &SsrRays)) ||
		FAILED(ext->CreateBuffer((4 + ((w + 7) / 8) * ((h + 7) / 8)) * sizeof(UINT), &SsrTiles))) {
		Logger::Log("[ERROR] : WetWorld could not create the reflection ray targets, tracing in the pixel shader");
		ReleaseSsr();
		ssrFailed = true;
		return false;
	}
	ssrWidth = width;
	ssrHeight = height;
	Logger::Log("WetWorld reflections: traced in compute, %u x %u rays", w, h);
	return true;
}

// Empty the tile list, pick the texels with water (indirect arguments for the tiles that hold one), trace those tiles.
bool WetWorldEffect::DispatchSsr(IDirect3DDevice9* Device) {
	if (!EnsureSsr(Device)) return false;
	GpuScope scope(Device, "WetWorld.Ssr");
	INvgxDxvkExt* ext = DxvkExt::Get();
	const D3DXMATRIX& proj = TheRenderManager->projMatrix;
	const D3DXMATRIX& view = TheRenderManager->viewMatrix;
	const D3DXVECTOR4& camera = TheRenderManager->CameraPosition;
	const int halfWidth = (ssrWidth + 1) / 2, halfHeight = (ssrHeight + 1) / 2;
	const float farZ = TheRenderManager->CameraData.y;

	SsrClassifyConstants classify = {};
	classify.Ortho = TheShaderManager->Effects.ShadowsExteriors->ShadowMaps[ShadowsExteriorEffect::MapOrtho].ShadowCameraToLight;
	classify.Right = D3DXVECTOR4(view._11, view._21, view._31, 0.0f);
	classify.Up = D3DXVECTOR4(view._12, view._22, view._32, 0.0f);
	classify.Forward = D3DXVECTOR4(view._13, view._23, view._33, 0.0f);
	classify.Camera = D3DXVECTOR4(camera.x, camera.y, camera.z, TheShaderManager->Effects.ShadowsExteriors->Constants.OrthoData.x * 0.9f);
	classify.Level = Constants.Level;
	classify.Size[0] = ssrWidth; classify.Size[1] = ssrHeight; classify.Size[2] = halfWidth; classify.Size[3] = halfHeight;
	classify.ViewScale = D3DXVECTOR2(1.0f / proj._11, 1.0f / proj._22);
	classify.FarZ = farZ;
	classify.Fill = std::clamp(Constants.Data.z, 0.0f, 1.0f);

	SsrTraceConstants trace = {};
	trace.Project = D3DXVECTOR4(0.5f + 0.5f * proj._31, 0.5f - 0.5f * proj._32, 0.5f * proj._11, -0.5f * proj._22);
	trace.UpView = D3DXVECTOR4(view._31, view._32, view._33, 0.0f);
	memcpy(trace.Size, classify.Size, sizeof(trace.Size));
	trace.ViewScale = classify.ViewScale;
	trace.NearZ = TheRenderManager->CameraData.x;
	trace.FarZ = farZ;
	trace.RayLength = (std::min)(Constants.Ray.x > 0.0f ? Constants.Ray.x : 15000.0f, farZ * 0.5f);
	trace.Iterations = (int)Constants.Ray.z;

	IDirect3DTexture9* depth = TheShaderManager->Effects.CombineDepth->Textures.CombinedDepthTexture;
	const NvgxResource tiles = { NULL, SsrTiles, 0 };
	const NvgxResource classifyResources[] = { {}, { depth, NULL, NVGX_ALL_MIPS }, { MaskTexture, NULL, NVGX_ALL_MIPS }, { SsrRays, NULL, 0 }, tiles };
	const NvgxResource traceResources[] = { {}, { depth, NULL, NVGX_ALL_MIPS }, { HiZTexture, NULL, NVGX_ALL_MIPS }, { SsrRays, NULL, 0 }, tiles };
	if (SUCCEEDED(ext->Dispatch(SsrShader[0], &tiles, 1, NULL, 0, 1, 1, 1)) &&
		SUCCEEDED(ext->Dispatch(SsrShader[1], classifyResources, 5, &classify, sizeof(classify), (halfWidth + 7) / 8, (halfHeight + 7) / 8, 1)) &&
		SUCCEEDED(ext->DispatchIndirect(SsrShader[2], traceResources, 5, &trace, sizeof(trace), SsrTiles, 0)))
		return true;
	Logger::Log("[ERROR] : WetWorld reflection dispatch failed, tracing in the pixel shader");
	ssrFailed = true;
	return false;
}

// Technique 3: last frame's lit picture, moved to where this frame's pixels are (half res).
bool WetWorldEffect::BuildLitSource(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget) {
	SceneHistory& history = TheShaderManager->History;
	D3DXHANDLE technique = Effect->GetTechnique(3);
	D3DSURFACE_DESC desc = {};
	if (!technique || !history.Usable() || !history.DepthTexture || history.DepthFar <= 0.0f || FAILED(history.Surface->GetDesc(&desc))) return false;
	D3DSURFACE_DESC previous = {};
	if (!LitSurface || litFormat != desc.Format || FAILED(LitSurface->GetDesc(&previous)) || previous.Width != desc.Width || previous.Height != desc.Height) {
		if (LitSurface) { LitSurface->Release(); LitSurface = nullptr; }
		if (LitTexture) { LitTexture->Release(); LitTexture = nullptr; }
		if (FAILED(Device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT, &LitTexture, NULL))) return false;
		LitTexture->GetSurfaceLevel(0, &LitSurface);
		litFormat = desc.Format;
	}
	GpuScope scope(Device, "WetWorld.LitSource");
	// view position -> last frame's uv: the clip x, y and w columns of the reprojection, with the uv mapping folded in
	const D3DXMATRIX& m = history.Reproject;
	const D3DXVECTOR4 w(m._14, m._24, m._34, m._44);
	const D3DXVECTOR4 u = D3DXVECTOR4(m._11, m._21, m._31, m._41) * 0.5f + w * 0.5f;
	const D3DXVECTOR4 v = D3DXVECTOR4(m._12, m._22, m._32, m._42) * -0.5f + w * 0.5f;
	Effect->SetTechnique(technique);
	SetCT();
	Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_HistoryU"), &u);
	Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_HistoryV"), &v);
	Effect->SetVector(Effect->GetParameterByName(NULL, "NVR_HistoryW"), &w);
	Effect->SetFloat(Effect->GetParameterByName(NULL, "NVR_HistoryFar"), history.DepthFar);
	D3DVIEWPORT9 original = {};
	Device->GetViewport(&original);
	UINT passes = 0;
	if (FAILED(BeginEffect(&passes))) return false;
	Device->SetRenderTarget(0, LitSurface);
	Effect->BeginPass(0);
	Device->SetTexture(12, history.DepthTexture);
	Device->SetTexture(15, history.Texture);
	Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
	Effect->EndPass();
	EndEffect();
	Device->SetTexture(12, nullptr);
	Device->SetTexture(15, nullptr);
	Device->SetRenderTarget(0, RenderTarget);
	Device->SetViewport(&original);
	return true;
}

void WetWorldEffect::ReleaseMask() {
	if (MaskSurface) { MaskSurface->Release(); MaskSurface = nullptr; }
	if (MaskTexture) { MaskTexture->Release(); MaskTexture = nullptr; }
	if (TempSurface) { TempSurface->Release(); TempSurface = nullptr; }
	if (TempTexture) { TempTexture->Release(); TempTexture = nullptr; }
	for (int i = 0; i < 2; i++) {
		if (FloodSurface[i]) { FloodSurface[i]->Release(); FloodSurface[i] = nullptr; }
		if (FloodTexture[i]) { FloodTexture[i]->Release(); FloodTexture[i] = nullptr; }
	}
	maskResolution = 0;
	maskValid = false;
}

bool WetWorldEffect::EnsureMask(IDirect3DDevice9* Device, int Resolution) {
	if (MaskTexture && TempTexture && maskResolution == Resolution) return true;
	ReleaseMask();
	if (FAILED(Device->CreateTexture(Resolution, Resolution, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &MaskTexture, NULL)) ||
		FAILED(Device->CreateTexture(Resolution, Resolution, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &TempTexture, NULL)) ||
		FAILED(Device->CreateTexture(max(Resolution / 2, 1), max(Resolution / 2, 1), 1, D3DUSAGE_RENDERTARGET, D3DFMT_G32R32F, D3DPOOL_DEFAULT, &FloodTexture[0], NULL)) ||
		FAILED(Device->CreateTexture(max(Resolution / 2, 1), max(Resolution / 2, 1), 1, D3DUSAGE_RENDERTARGET, D3DFMT_G32R32F, D3DPOOL_DEFAULT, &FloodTexture[1], NULL))) {
		Logger::Log("[ERROR] : WetWorld could not create the puddle mask targets (%i x %i)", Resolution, Resolution);
		ReleaseMask();
		return false;
	}
	MaskTexture->GetSurfaceLevel(0, &MaskSurface);
	TempTexture->GetSurfaceLevel(0, &TempSurface);
	for (int i = 0; i < 2; i++) FloodTexture[i]->GetSurfaceLevel(0, &FloodSurface[i]);
	maskResolution = Resolution;
	Logger::Log("WetWorld puddle mask: %i x %i (ortho map size)", Resolution, Resolution);
	return true;
}

/*
* Renders the puddle mask (technique 0: crease test + two blurs) into the mask target, in ortho UV space.
*/
void WetWorldEffect::UpdateMask(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget) {
	GpuScope maskScope(Device, "WetWorld.Mask");
	Effect->SetTechnique(Effect->GetTechnique(0));
	SetCT();
	UINT Passes = 0;
	if (SUCCEEDED(BeginEffect(&Passes))) {
		for (UINT p = 0; p < Passes; p++) {
			// pass 0 reads the ortho map into temp, then the passes ping-pong (s0 is the previous pass); the last one ends in the mask
			Device->SetRenderTarget(0, (p & 1) ? MaskSurface : TempSurface);
			Effect->BeginPass(p);
			if (p) Device->SetTexture(0, (p & 1) ? TempTexture : MaskTexture);
			Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			Effect->EndPass();
		}
		EndEffect();
		FloodMask(Device);
	}
	Device->SetRenderTarget(0, RenderTarget);
}

// Technique 6: fills the hollows to their lowest way out. Pass 0 starts from the level passes' temp target (it still holds the
// average around each texel), pass 1 runs FloodSteps times, pass 2 writes only the mask's red channel.
void WetWorldEffect::FloodMask(IDirect3DDevice9* Device) {
	D3DXHANDLE technique = Effect->GetTechnique(6);
	if (!technique) return;
	const float maskTexel = Constants.Ray.y;
	Constants.Ray.y = 0.5f / max(maskResolution / 2, 1);	// half a texel of the fill
	Effect->SetTechnique(technique);
	SetCT();
	UINT passes = 0;
	if (SUCCEEDED(BeginEffect(&passes))) {
		int now = 0;
		for (UINT p = 0; p < passes; p++) {
			const int draws = p == 1 ? FloodSteps : 1;
			Device->SetRenderTarget(0, p == 2 ? MaskSurface : FloodSurface[p == 0 ? now : now ^ 1]);
			Effect->BeginPass(p);
			for (int i = 0; i < draws; i++) {
				if (i) Device->SetRenderTarget(0, FloodSurface[now ^ 1]);
				Device->SetTexture(0, p ? FloodTexture[now] : TempTexture);
				Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
				if (p == 1) now ^= 1;
			}
			Effect->EndPass();
		}
		EndEffect();
	}
	Constants.Ray.y = maskTexel;
}

void WetWorldEffect::Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) {
	if (!Enabled || Effect == nullptr || !ShouldRender()) {
		renderTime = 0.0f;
		return;
	}
	GpuScope gpuScope(Device, Name);

	const int resolution = TheShaderManager->Effects.ShadowsExteriors->Settings.OrthoMap.Resolution;
	if (resolution > 0 && EnsureMask(Device, resolution)) {
		// the mask follows the ortho map (same UV space): rebuild when it was redrawn, or when the rain amount (the crease radius) moved
		const float amount = Constants.Data.z;
		Constants.Ray.y = 0.5f / resolution;	// half a mask texel, for the level passes
		if (!maskValid || lastOrthoRedraw != TheShadowManager->OrthoRedrawCount || fabsf(amount - lastPuddleAmount) > 0.05f) {
			UpdateMask(Device, RenderTarget);
			GpuProfiler::AddCount("WetWorld mask rebuilds", 1);	// W1b: compare with "Ortho redraws" while walking
			maskValid = true;
			lastOrthoRedraw = TheShadowManager->OrthoRedrawCount;
			lastPuddleAmount = amount;
		}
	}
	else return; // no mask target: nothing sensible to draw

	// what the TAA jitter adds to a pixel's reconstructed height, per unit of depth
	const TAAEffect* taa = TheShaderManager->Effects.TAA;
	const D3DXMATRIX& view = TheRenderManager->viewMatrix;
	Constants.StepData.w = taa ? view._31 * taa->DrawnShiftX() + view._32 * taa->DrawnShiftY() : 0.0f;

	// screen-space reflection options: where a hit reads its colour, and the Hi-Z march (not for the debug views, 2 and up)
	ReflectionTexture = TheTextureManager->SourceTexture;
	if (LitReflections() && BuildLitSource(Device, RenderTarget)) ReflectionTexture = LitTexture;
	const bool reflections = (int)Constants.Tint.w == 1;
	const bool compute = reflections && UseSsrCompute();
	Constants.Ray.z = (float)std::clamp((int)Constants.Coeffs.w * 3, 32, 96);	// Hi-Z iterations follow ReflectionSteps
	const bool hiZ = reflections && (hiZTrace || compute) && BuildHiZ(Device, RenderTarget);
	const bool traced = compute && hiZ && DispatchSsr(Device);
	TraceTexture = traced ? SsrRays : HiZTexture;
	// X1: the paths that really finished this frame (the menu shows them next to the switches)
	if (reflections && (hiZComputeSetting || ssrSetting))
		DxvkExt::ReportPath("HiZCompute", "WetWorld", hiZ && hiZStorage ? DxvkExt::Path::Compute : hiZComputeFailed ? DxvkExt::Path::Failed : DxvkExt::Path::Pixel);
	if (reflections && ssrSetting)
		DxvkExt::ReportPath("SsrCompute", "WetWorld", traced ? DxvkExt::Path::Compute : ssrFailed ? DxvkExt::Path::Failed : DxvkExt::Path::Pixel,
			traced || ssrFailed ? nullptr : !hiZ ? "no Hi-Z this frame" : "the ray was not traced");

	EffectRecord::Render(Device, RenderTarget, RenderedSurface, traced ? 5 : hiZ ? 4 : 1, ClearRenderTarget, SourceBuffer); // scene shading: technique 1, 4 with the Hi-Z march, 5 with the rays traced
}

bool WetWorldEffect::ShouldRender() { 
	// a puddle level under 0.2% is invisible: skip the whole effect (and its Hi-Z pyramid) instead of running it for the long tail of the fade
	return (Constants.Data.x > 0.0f || Constants.Data.z > 0.002f) && TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater;
};