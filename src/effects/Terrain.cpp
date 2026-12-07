#include "Terrain.h"
#include "../core/GpuProfiler.h"
#include <string>

void TerrainShaders::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_TerrainData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_TerrainExtraData", &Constants.ExtraData);
	TheShaderManager->RegisterConstant("TESR_TerrainParallaxData", &ParallaxConstants.Data);
	TheShaderManager->RegisterConstant("TESR_TerrainParallaxExtraData", &ParallaxConstants.ExtraData);
	TheShaderManager->RegisterConstant("TESR_TerrainParallaxIso", &ParallaxIso);
	TheShaderManager->RegisterConstant("TESR_TerrainVariationData", &VariationData);
	TheShaderManager->RegisterConstant("TESR_TerrainVariationExtra", &VariationExtra);
	TheShaderManager->RegisterConstant("TESR_TerrainBlendData", &BlendData);
	TheShaderManager->RegisterConstant("TESR_TerrainBlendExtra", &BlendExtra);
	TheShaderManager->RegisterConstant("TESR_TerrainBlendShape", &BlendShape);
	TheShaderManager->RegisterConstant("TESR_TerrainBlendProj", &BlendProj);
}

// Terrain Blending: one INTZ copy of the world depth at the first land draw of the frame (so it holds what was drawn before the land),
// read by the land shaders to fade the land over objects that stick into it.
void TerrainShaders::BeginWorldScene() {
	BlendDepthState = 0;
	BlendWorldDepth = nullptr;
	BindsBeforeCopy = 0;
#ifdef NVR_DEV
	DevBeforeN = DevAfterN = DevBindsAfter = DevLandDraws = DevLandDrawsLate = 0;
	DevProjCopy[0] = DevProjCopy[1] = DevProjLate[0] = DevProjLate[1] = 0.0f;
#endif
	TerrainShaders* terrain = TheShaderManager->Shaders.Terrain;
	if (!terrain || !terrain->BlendingSettings.Enabled || !TheTextureManager->TerrainBlendDepthTexture || !TheShaderManager->GameState.isExterior) return;
	IDirect3DSurface9* depth = nullptr;
	TheRenderManager->device->GetDepthStencilSurface(&depth);
	if (!depth) return;
	BlendWorldDepth = depth;	// compared by pointer only (reflection / shadow passes use other depth surfaces)
	depth->Release();
	BlendDepthState = 1;
}

void TerrainShaders::EndWorldScene() {
#ifdef NVR_DEV
	DevEndFrame();
#endif
	BlendDepthState = 0;
	BlendWorldDepth = nullptr;
}

bool TerrainShaders::CopySceneDepth() {
	if (BlendDepthState == 0 || !BlendWorldDepth) return false;
	IDirect3DSurface9* current = nullptr;
	TheRenderManager->device->GetDepthStencilSurface(&current);
	const bool mainScene = current && current == BlendWorldDepth;
	if (current) current->Release();
	if (!mainScene) return false;

	if (BlendDepthState == 1) {
		static unsigned frames = 0;
		const bool log = frames < 3 || frames % 3600 == 0;
		frames++;
		if (BindsBeforeCopy == 0) {	// nothing drawn before the land: nothing to blend with, skip the copy
			BlendDepthState = 3;
			if (log) Logger::Log("[Terrain] Blending: the first land draw came with 0 other shader binds before it: no copy, no blending this frame");
		}
		else {
			GpuScope gpu(TheRenderManager->device, "Terrain blend depth copy");
			TheRenderManager->ResolveDepthBuffer(TheTextureManager->TerrainBlendDepthTexture);
			BlendDepthState = 2;
#ifdef NVR_DEV
			DevProjCopy[0] = TheRenderManager->projMatrix._33;
			DevProjCopy[1] = TheRenderManager->projMatrix._43;
#endif
			if (log) Logger::Log("[Terrain] Blending: depth copied at the first land draw, after %u other shader binds", BindsBeforeCopy);
		}
	}
	return BlendDepthState == 2;
}

#ifdef NVR_DEV
// Dev log for the Nexus report "terrain blending breaks up close, first person only". Logs a summary of the world scene when it changes
// (at most every 15 frames, heartbeat every 600, 3000 lines): binds before / after the depth copy, land draws that come after objects
// drawn after the copy (those objects get no blend), and the projection used to linearise depth (copy time vs the land constant).
static void DevAdd(const char** list, unsigned& n, const char* name) {
	for (unsigned i = 0; i < n; i++) if (list[i] == name) return;
	if (n < 32) list[n++] = name;
}

void TerrainShaders::DevNoteBind(const char* name, bool land) {
	if (BlendDepthState == 0 || !name) return;
	if (land) {
		DevLandDraws++;
		if (BlendDepthState == 2 && DevBindsAfter > 0) {
			DevLandDrawsLate++;
			DevProjLate[0] = TheRenderManager->projMatrix._33;
			DevProjLate[1] = TheRenderManager->projMatrix._43;
		}
	}
	else if (BlendDepthState == 1) DevAdd(DevBefore, DevBeforeN, name);
	else { DevAdd(DevAfter, DevAfterN, name); DevBindsAfter++; }
}

void TerrainShaders::DevEndFrame() {
	static unsigned frame = 0, lastLogged = 0, lines = 0;
	static std::string lastKey;
	frame++;
	if (BlendDepthState == 0 || lines >= 3000) return;
	TerrainShaders* terrain = TheShaderManager->Shaders.Terrain;
	const float c33 = terrain ? terrain->BlendProj.x : 0.0f, c43 = terrain ? terrain->BlendProj.y : 0.0f;
	std::string before, after;
	for (unsigned i = 0; i < DevBeforeN; i++) { before += DevBefore[i]; before += ' '; }
	for (unsigned i = 0; i < DevAfterN; i++) { after += DevAfter[i]; after += ' '; }
	char buf[160];
	snprintf(buf, sizeof(buf), "fp%d s%d late%d %.4g %.4g %.4g %.4g|", DevFirstPerson, BlendDepthState, DevLandDrawsLate > 0, DevProjCopy[0], DevProjCopy[1], c33, c43);
	const std::string key = std::string(buf) + before + "|" + after;
	if (key == lastKey && frame - lastLogged < 600) return;
	if (key != lastKey && frame - lastLogged < 15) return;
	lastKey = key;
	lastLogged = frame;
	lines += 3;
	Logger::Log("[TerrainDbg] frame %u firstPerson %d state %d (1 no land drawn, 2 copied, 3 skipped) binds before copy %u, after copy %u, land draws %u (%u after post-copy objects)",
		frame, DevFirstPerson, BlendDepthState, BindsBeforeCopy, DevBindsAfter, DevLandDraws, DevLandDrawsLate);
	Logger::Log("[TerrainDbg]   proj _33/_43 at copy %.6g / %.6g, land constant %.6g / %.6g, at late land draw %.6g / %.6g",
		DevProjCopy[0], DevProjCopy[1], c33, c43, DevProjLate[0], DevProjLate[1]);
	Logger::Log("[TerrainDbg]   before: %s| after: %s", before.c_str(), after.c_str());
}
#endif

void TerrainShaders::PrepareBlending() {
	BlendData.x = 0.0f;
	if (!BlendingSettings.Enabled || !CopySceneDepth()) return;
	BlendData.x = 1.0f;
	if (BlendExtra.w > 0.5f) {	// Smooth: alpha blend the land over the object
		NiDX9RenderState* state = TheRenderManager->renderState;
		if (!state->GetRenderState(D3DRS_ALPHABLENDENABLE)) {
			state->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE, RenderStateArgs);
			state->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA, RenderStateArgs);
			state->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA, RenderStateArgs);
			state->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD, RenderStateArgs);
		}
	}
}


void TerrainShaders::UpdateSettings() {
	usePBR = TheSettingManager->GetSettingF("Shaders.Terrain.Main", "UsePBR");

	Settings.Default.Saturation = TheSettingManager->GetSettingF("Shaders.Terrain.Main", "TerrainSaturation");
	Settings.Default.Metallicness = TheSettingManager->GetSettingF("Shaders.Terrain.Main", "Metallicness");
	Settings.Default.Roughness = TheSettingManager->GetSettingF("Shaders.Terrain.Main", "Roughness");
	Settings.Default.LightScale = TheSettingManager->GetSettingF("Shaders.Terrain.Main", "LightingScale");
	Settings.Default.AmbientScale = TheSettingManager->GetSettingF("Shaders.Terrain.Main", "AmbientScale");

	Settings.Rain.Saturation = TheSettingManager->GetSettingF("Shaders.Terrain.Rain", "TerrainSaturation");
	Settings.Rain.Metallicness = TheSettingManager->GetSettingF("Shaders.Terrain.Rain", "Metallicness");
	Settings.Rain.Roughness = TheSettingManager->GetSettingF("Shaders.Terrain.Rain", "Roughness");
	Settings.Rain.LightScale = TheSettingManager->GetSettingF("Shaders.Terrain.Rain", "LightingScale");
	Settings.Rain.AmbientScale = TheSettingManager->GetSettingF("Shaders.Terrain.Rain", "AmbientScale");

	Settings.Night.Saturation = TheSettingManager->GetSettingF("Shaders.Terrain.Night", "TerrainSaturation");
	Settings.Night.Metallicness = TheSettingManager->GetSettingF("Shaders.Terrain.Night", "Metallicness");
	Settings.Night.Roughness = TheSettingManager->GetSettingF("Shaders.Terrain.Night", "Roughness");
	Settings.Night.LightScale = TheSettingManager->GetSettingF("Shaders.Terrain.Night", "LightingScale");
	Settings.Night.AmbientScale = TheSettingManager->GetSettingF("Shaders.Terrain.Night", "AmbientScale");

	Settings.NightRain.Saturation = TheSettingManager->GetSettingF("Shaders.Terrain.NightRain", "TerrainSaturation");
	Settings.NightRain.Metallicness = TheSettingManager->GetSettingF("Shaders.Terrain.NightRain", "Metallicness");
	Settings.NightRain.Roughness = TheSettingManager->GetSettingF("Shaders.Terrain.NightRain", "Roughness");
	Settings.NightRain.LightScale = TheSettingManager->GetSettingF("Shaders.Terrain.NightRain", "LightingScale");
	Settings.NightRain.AmbientScale = TheSettingManager->GetSettingF("Shaders.Terrain.NightRain", "AmbientScale");

	ParallaxSettings.Enabled = TheSettingManager->GetSettingF("Shaders.Terrain.Parallax", "Enabled");
	ParallaxSettings.HighQuality = TheSettingManager->GetSettingF("Shaders.Terrain.Parallax", "HighQuality");
	ParallaxSettings.Shadows = TheSettingManager->GetSettingF("Shaders.Terrain.Parallax", "Shadows");
	ParallaxSettings.HeightBlend = TheSettingManager->GetSettingF("Shaders.Terrain.Parallax", "HeightBlend");
	ParallaxSettings.MaxDistance = TheSettingManager->GetSettingF("Shaders.Terrain.Parallax", "MaxDistance");
	ParallaxSettings.Height = TheSettingManager->GetSettingF("Shaders.Terrain.Parallax", "Height");
	ParallaxSettings.ShadowsAtNight = TheSettingManager->Original() || TheSettingManager->GetSettingI("Shaders.Terrain.Parallax", "ShadowsAtNight") != 0;
	ParallaxSettings.ShadowsIntensity = TheSettingManager->GetSettingF("Shaders.Terrain.Parallax", "ShadowsIntensity");
	const bool stock = TheSettingManager->Original();	// Compat.OriginalBehaviour: none of our performance ports
	ParallaxSettings.IsoHeightTaps = !stock && TheSettingManager->GetSettingI("Main.Main.Performance", "IsoHeightTaps");
	ParallaxSettings.SkipEmptyLayers = !stock && TheSettingManager->GetSettingI("Main.Main.Performance", "SkipEmptyLayers");
	ParallaxSettings.Lite = !stock && TheSettingManager->GetSettingI("Main.Main.Performance", "ParallaxLite");

	VariationData.x = (std::max)(TheSettingManager->GetSettingF("Shaders.Terrain.Variation", "Scale"), 0.01f);
	VariationData.y = std::clamp(TheSettingManager->GetSettingF("Shaders.Terrain.Variation", "HeightInfluence"), 0.0f, 4.0f);
	VariationData.z = (std::max)(TheSettingManager->GetSettingF("Shaders.Terrain.Variation", "StartDistance"), 0.0f);
	VariationData.w = (std::max)(TheSettingManager->GetSettingF("Shaders.Terrain.Variation", "StartFade"), 1.0f);
	VariationExtra.x = TheSettingManager->GetSettingI("Shaders.Terrain.Variation", "NormalMaps") ? 1.0f : 0.0f;

	BlendingSettings.Enabled = !TheSettingManager->Original() && TheSettingManager->GetSettingI("Shaders.Terrain.Blending", "Enabled") != 0;
	BlendingSettings.BlendDistance = std::clamp(TheSettingManager->GetSettingF("Shaders.Terrain.Blending", "BlendDistance"), 0.5f, 20.0f);
	BlendingSettings.ShadowDrop = std::clamp(TheSettingManager->GetSettingF("Shaders.Terrain.Blending", "ShadowDrop"), 0.0f, 4.0f);
	BlendData.y = 1.0f / BlendingSettings.BlendDistance;
	BlendData.z = std::clamp(TheSettingManager->GetSettingF("Shaders.Terrain.Blending", "MaxDistance"), 256.0f, 16384.0f);
	BlendShape = D3DXVECTOR4(std::clamp(TheSettingManager->GetSettingF("Shaders.Terrain.Blending", "GroundWidth"), 0.0f, 100.0f),
		std::clamp(TheSettingManager->GetSettingF("Shaders.Terrain.Blending", "HeightBlend"), 0.0f, 2.0f),
		std::clamp(TheSettingManager->GetSettingF("Shaders.Terrain.Blending", "SlopeBlend"), 0.0f, 2.0f),
		std::clamp(TheSettingManager->GetSettingF("Shaders.Terrain.Blending", "MinPixels"), 0.0f, 8.0f));
	BlendExtra.w = TheSettingManager->GetSettingI("Shaders.Terrain.Blending", "Smooth") ? 1.0f : 0.0f;

	LODSettings.NoiseScale = TheSettingManager->GetSettingF("Shaders.Terrain.LOD", "LODNoiseScale");
	LODSettings.NoiseTile = TheSettingManager->GetSettingF("Shaders.Terrain.LOD", "LODNoiseTile");
}

void TerrainShaders::UpdateConstants() {
	// get max value between rain animator and puddle animator
	float rainFactor = max(TheShaderManager->Effects.WetWorld->Constants.Data.x, TheShaderManager->Effects.WetWorld->Constants.Data.z);

	if (!TheShaderManager->GameState.isExterior) return;

	if (BlendingSettings.Enabled) {
		BlendExtra.x = 1.0f / (float)TheRenderManager->width;
		BlendExtra.y = 1.0f / (float)TheRenderManager->height;
		TAAEffect* taa = TheShaderManager->Effects.TAA;
		BlendExtra.z = taa && taa->IsJitterActive() ? fmodf(BlendExtra.z + 1.0f, 64.0f) : 0.0f;	// dither pattern moves with TAA
		BlendProj.x = TheRenderManager->projMatrix._33;
		BlendProj.y = TheRenderManager->projMatrix._43;
	}

	Constants.ExtraData.x = usePBR;
	Constants.ExtraData.y = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.Saturation, Settings.Night.Saturation, 0.0),
		TheShaderManager->GetTransitionValue(Settings.Rain.Saturation, Settings.NightRain.Saturation, 0.0), rainFactor);
	Constants.ExtraData.z = LODSettings.NoiseScale;
	Constants.ExtraData.w = LODSettings.NoiseTile;

	if (usePBR) {
		Constants.Data.x = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.Metallicness, Settings.Night.Metallicness, 0.0),
			TheShaderManager->GetTransitionValue(Settings.Rain.Metallicness, Settings.NightRain.Metallicness, 0.0), rainFactor);
		Constants.Data.y = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.Roughness, Settings.Night.Roughness, 0.0),
			TheShaderManager->GetTransitionValue(Settings.Rain.Roughness, Settings.NightRain.Roughness, 0.0), rainFactor);
	}

	Constants.Data.z = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.LightScale, Settings.Night.LightScale, 0.0),
		TheShaderManager->GetTransitionValue(Settings.Rain.LightScale, Settings.NightRain.LightScale, 0.0), rainFactor);
	Constants.Data.w = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.AmbientScale, Settings.Night.AmbientScale, 0.0),
		TheShaderManager->GetTransitionValue(Settings.Rain.AmbientScale, Settings.NightRain.AmbientScale, 0.0), rainFactor);

	ParallaxConstants.Data.x = ParallaxSettings.Enabled;
	ParallaxConstants.Data.y = ParallaxSettings.Shadows && (ParallaxSettings.ShadowsAtNight || TheShaderManager->GameState.dayLight > 0.0f);
	ParallaxConstants.Data.z = ParallaxSettings.HeightBlend;
	ParallaxConstants.Data.w = ParallaxSettings.Lite ? 2.0f : (ParallaxSettings.HighQuality ? 1.0f : 0.0f);	// 0 8 steps, 1 HighQuality, 2 ParallaxLite
	ParallaxIso.x = ParallaxSettings.IsoHeightTaps ? 1.0f : 0.0f;
	ParallaxIso.y = ParallaxSettings.SkipEmptyLayers ? 1.0f : 0.0f;

	ParallaxConstants.ExtraData.x = ParallaxSettings.MaxDistance;
	ParallaxConstants.ExtraData.y = ParallaxSettings.Height;
	ParallaxConstants.ExtraData.z = ParallaxSettings.ShadowsIntensity;
};

