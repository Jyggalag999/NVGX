#include <algorithm>

#include "Bloom.h"
#include "../core/GpuProfiler.h"
#include "../core/DxvkExt.h"
#include "../core/Compute/Bloom.spv.h"

void BloomEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_BloomData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_BloomExtraData", &Constants.ExtraData);
	TheShaderManager->RegisterConstant("TESR_BloomResolution", &Constants.Resolution);
	TheShaderManager->RegisterConstant("TESR_BloomGlow", &Constants.Glow);
	TheShaderManager->RegisterConstant("TESR_BloomGlowExtra", &Constants.GlowExtra);
};

void BloomEffect::RegisterTextures() {
	std::string bufferName = "TESR_BloomBuffer";
	int width = TheRenderManager->width;
	int height = TheRenderManager->height;
	int multiple = 1;
	storageTextures = DxvkExt::HasSampler();	// whatever BloomCompute says now, so it can be switched in game
	for (int i = 0; i < MaxPasses; i++) {
		std::string name = (i>0?bufferName + std::to_string(multiple):bufferName);
		multiple *= 2;

		width /= 2;
		height /= 2;

		//Logger::Log("creating %s multiple %i %i:%i", name, multiple, TheRenderManager->width / multiple, TheRenderManager->height / multiple);
		Settings.Resolution[i] = D3DXVECTOR4(
			width, 
			height, 
			1.0f / (float)(width), 
			1.0f / (float)(height)
		);

		if (storageTextures && SUCCEEDED(DxvkExt::Get()->CreateStorageTexture(width, height, 1, D3DFMT_A16B16G16R16F, &Textures.BloomTexture[i]))) {
			Textures.BloomTexture[i]->GetSurfaceLevel(0, &Textures.BloomSurface[i]);
			TheTextureManager->RegisterTexture(name.c_str(), (IDirect3DBaseTexture9**)&Textures.BloomTexture[i]);
		}
		else {
			storageTextures = false;
			TheTextureManager->InitTexture(name.c_str(), &Textures.BloomTexture[i], &Textures.BloomSurface[i], Settings.Resolution[i].x, Settings.Resolution[i].y, D3DFMT_A16B16G16R16F);
		}
		TheShaderManager->CreateFrameVertex(width, height, &Textures.BloomVertexBuffer[i]);
	}
};

void BloomEffect::UpdateSettings() {
	Settings.Main.Passes = TheSettingManager->GetSettingF("Shaders.Bloom.Main", "Passes");
	Settings.Main.PassBlending = TheSettingManager->GetSettingF("Shaders.Bloom.Main", "PassBlending");

	Settings.Night.Passes = TheSettingManager->GetSettingF("Shaders.Bloom.Night", "Passes");
	Settings.Night.PassBlending = TheSettingManager->GetSettingF("Shaders.Bloom.Night", "PassBlending");

	Settings.Interiors.Passes = TheSettingManager->GetSettingF("Shaders.Bloom.Interiors", "Passes");
	Settings.Interiors.PassBlending = TheSettingManager->GetSettingF("Shaders.Bloom.Interiors", "PassBlending");

	// p84 bloom look (UNOFFICIAL, all 0/false = as before)
	const char* sections[3] = { "Shaders.Bloom.Main", "Shaders.Bloom.Night", "Shaders.Bloom.Interiors" };
	BloomSettings* periods[3] = { &Settings.Main, &Settings.Night, &Settings.Interiors };
	for (int i = 0; i < 3; i++) {
		periods[i]->Spread = std::clamp(TheSettingManager->GetSettingF(sections[i], "Spread"), -0.75f, 2.0f);
		periods[i]->GlowBoost = std::clamp(TheSettingManager->GetSettingF(sections[i], "GlowBoost"), 0.0f, 20.0f);
	}
	Settings.GlowLightLevel = TheSettingManager->GetSettingF("Shaders.Bloom.Main", "GlowLightLevel");
	Settings.GlowLightLevel = Settings.GlowLightLevel > 0.0f ? std::clamp(Settings.GlowLightLevel, 0.25f, 50.0f) : 1.5f;
	Settings.Compute = TheSettingManager->GetSettingI("Shaders.Bloom.Main", "BloomCompute") != 0;
	Settings.LinearLight = TheSettingManager->GetSettingI("Shaders.Bloom.Main", "LinearLight") != 0;
	Settings.AntiFlicker = TheSettingManager->GetSettingI("Shaders.Bloom.Main", "AntiFlicker") != 0;
	if (!OurFeatures::Active(OurFeatures::BloomLook)) {	// stock NVR or the BloomLook switch: stock bloom
		for (BloomSettings* p : periods) { p->Spread = 0.0f; p->GlowBoost = 0.0f; }
		Settings.LinearLight = Settings.AntiFlicker = false;
	}
};


static float BloomSceneLight() {
	D3DXVECTOR4 ambient = TheShaderManager->ShaderConst.sunAmbient, direct = TheShaderManager->ShaderConst.sunColor;
	if (!TheShaderManager->GameState.isExterior && Player && Player->parentCell && Player->parentCell->IsInterior() &&
		Player->parentCell->lighting) {
		ambient = Player->parentCell->lighting->ambient.toD3DXVECTOR4();
		direct = Player->parentCell->lighting->directional.toD3DXVECTOR4();
	}
	auto linear = [](float c) { c = (std::max)(c, 0.0f); return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); };
	return 0.2126f * linear(ambient.x + direct.x) + 0.7152f * linear(ambient.y + direct.y) + 0.0722f * linear(ambient.z + direct.z);
}

void BloomEffect::UpdateConstants() {
	// .x and .y updated dynamically to reflect filterRadius.
	Constants.Data.x = 0.005f;
	Constants.Data.y = 0.005f * ((float)TheRenderManager->width / TheRenderManager->height);  // Scaled for non-square resolutions.
	Constants.Data.z = std::clamp(TheShaderManager->GetTransitionValue(Settings.Main.PassBlending, Settings.Night.PassBlending, Settings.Interiors.PassBlending), 0.0f, 1.0f);
	Constants.Data.w = 1.0f / std::clamp(TheShaderManager->GetTransitionValue(Settings.Main.Passes, Settings.Night.Passes, Settings.Interiors.Passes), 2.0f, 8.0f);

	// p84 bloom look
	const float spread = 1.0f + std::clamp(TheShaderManager->GetTransitionValue(Settings.Main.Spread, Settings.Night.Spread, Settings.Interiors.Spread), -0.75f, 2.0f);
	Constants.Glow.x = spread;
	Constants.Glow.y = Constants.Data.w;
	if (spread != 1.0f) {
		const int passes = std::clamp((int)TheShaderManager->GetTransitionValue(Settings.Main.Passes, Settings.Night.Passes, Settings.Interiors.Passes), 2, 8);
		float total = 0.0f, weight = 1.0f;
		for (int i = 0; i < passes; i++) { total += weight; weight *= spread; }
		Constants.Glow.y = 1.0f / total;
	}
	Constants.Glow.z = (std::max)(0.0f, TheShaderManager->GetTransitionValue(Settings.Main.GlowBoost, Settings.Night.GlowBoost, Settings.Interiors.GlowBoost));
	Constants.Glow.w = Settings.GlowLightLevel * BloomSceneLight();
	Constants.GlowExtra.x = Settings.AntiFlicker ? 1.0f : 0.0f;
	Constants.GlowExtra.y = Settings.LinearLight ? 1.0f : 0.0f;

	// Flag for tonemapping.
	Constants.ExtraData.x = Enabled && (!TheShaderManager->GameState.OverlayIsOn);
};


bool BloomEffect::SwitchEffect() {
	EffectRecord::SwitchEffect();

	if (!Enabled) {
		// Clear the bloom buffer.
		IDirect3DDevice9* Device = TheRenderManager->device;
		Device->ColorFill(Textures.BloomSurface[0], NULL, D3DCOLOR_ARGB(255, 0, 0, 0));
	}

	Constants.ExtraData.x = Enabled;

	return Enabled;
}

/*
* Renders a single bloom pass to current render target, using the passed in technique. Clears target if specified.
*/
void BloomEffect::RenderPass(IDirect3DDevice9* Device, UINT techniqueIndex, bool ClearRenderTarget) {
	try {
		D3DXHANDLE technique = Effect->GetTechnique(techniqueIndex);
		Effect->SetTechnique(technique);
		SetCT(); // update the constant table
		UINT Passes;
		BeginEffect(&Passes);
		for (UINT p = 0; p < Passes; p++) {
			if (ClearRenderTarget) Device->Clear(0L, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.0f, 0L);
			Effect->BeginPass(p);
			Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			Effect->EndPass();
		}
		EndEffect();
	}
	catch (const std::exception& e) {
		Logger::Log("Error during rendering of effect %s: %s", Name, e.what());
	}
}

/*
* Renders the final bloom buffer by iteratively downsampling and upsampling with intermediary blur.
*/
void BloomEffect::RenderBloomBuffer(IDirect3DSurface9* RenderTarget) {
	if (!Enabled) {
		renderTime = 0.0f;
		return; // skip rendering if the effect is disabled
	}

	auto timer = TimeLogger();
	GpuScope gpuScope(TheRenderManager->device, Name);

	IDirect3DDevice9* Device = TheRenderManager->device;
	NiDX9RenderState* RenderState = TheRenderManager->renderState;

	const int passes = std::clamp((int) TheShaderManager->GetTransitionValue(Settings.Main.Passes, Settings.Night.Passes, Settings.Interiors.Passes), 2, 8);

	const bool bloomComputed = Settings.Compute && DispatchBloom(passes);
	if (Settings.Compute && DxvkExt::Get())
		DxvkExt::ReportPath("BloomCompute", "Bloom", bloomComputed ? DxvkExt::Path::Compute : DxvkExt::Path::Pixel, bloomComputed ? nullptr : "the compute chain did not run this frame");
	if (bloomComputed) {
		renderTime = timer.LogTime("EffectRecord::Render Bloom");
		return;
	}

	int passNumber = 0;

	//progressively blur & downsample
	for (int i = 0; i < passes; i++) {
		Device->SetStreamSource(0, Textures.BloomVertexBuffer[i], 0, sizeof(FrameVS)); // Set correct vertex buffer for given resolution.
		Device->SetRenderTarget(0, Textures.BloomSurface[i]);  // Render to correct bloom buffer.

		Constants.Resolution = Settings.Resolution[i];
		RenderPass(Device, passNumber, true);
		passNumber++;
	}

	passNumber += 2 * (MaxPasses - passes);

	//progressively blur & upsample and combine
	for (int i = passes - 2; i >= 0; i--) {
		Device->SetStreamSource(0, Textures.BloomVertexBuffer[i], 0, sizeof(FrameVS)); // Set correct vertex buffer for given resolution.
		Device->SetRenderTarget(0, Textures.BloomSurface[i]);  // Render to correct bloom buffer.

		if (Constants.Data.z > 0.0f) {
			Constants.Data.x = Settings.Resolution[i+1].z; // Pixel size x axis of the upsampled texture.
			Constants.Data.y = Settings.Resolution[i+1].w; // Pixel size y axis of the upsampled texture.
		}
		Constants.Resolution = Settings.Resolution[i];
		RenderPass(Device, passNumber, false);
		passNumber++;
	}

	Device->SetStreamSource(0, TheShaderManager->FrameVertex, 0, sizeof(FrameVS)); // Reset vertex buffer for other effects.
	Device->SetRenderTarget(0, RenderTarget);  // Reset render target for other effects.

	renderTime = timer.LogTime("EffectRecord::Render Bloom");
}

/*
* The same chain as RenderBloomBuffer, one compute dispatch per level (Compute/Bloom.comp). False: draw it instead.
*/
bool BloomEffect::DispatchBloom(int passes) {
	if (!storageTextures || computeFailed) return false;
	INvgxDxvkExt* ext = DxvkExt::Get();
	if (!ComputeShader) {
		const NvgxBindingType bindings[] = { NVGX_BIND_CONSTANTS, NVGX_BIND_SAMPLED, NVGX_BIND_STORAGE, NVGX_BIND_SAMPLER_LINEAR };
		if (FAILED(ext->CreateComputeShader(SpvBloom, sizeof(SpvBloom), bindings, 4, 48, &ComputeShader))) {
			Logger::Log("[ERROR] : Bloom could not create its compute shader, drawing the passes");
			computeFailed = true;
			return false;
		}
		Logger::Log("Bloom: chain built in compute, %i levels", passes);
	}

	float radius[2] = { Constants.Data.x, Constants.Data.y };
	auto level = [&](int mode, IDirect3DTexture9* source, int dest) {
		const struct { D3DXVECTOR4 glow, glowExtra; float radius[2], blend; int mode; } constants =
			{ Constants.Glow, Constants.GlowExtra, { radius[0], radius[1] }, Constants.Data.z, mode };
		static_assert(sizeof(constants) == 48, "Bloom.comp constants");
		const NvgxResource resources[] = { {}, { source, NULL, NVGX_ALL_MIPS }, { Textures.BloomTexture[dest], NULL, 0 }, {} };
		return SUCCEEDED(ext->Dispatch(ComputeShader, resources, 4, &constants, sizeof(constants),
			((UINT)Settings.Resolution[dest].x + 7) / 8, ((UINT)Settings.Resolution[dest].y + 7) / 8, 1));
	};

	bool done = true;
	for (int i = 0; done && i < passes; i++)
		done = level(i ? 1 : 0, i ? Textures.BloomTexture[i - 1] : TheTextureManager->RenderedTexture, i);
	for (int i = passes - 2; done && i >= 0; i--) {
		if (Constants.Data.z > 0.0f) {
			radius[0] = Settings.Resolution[i + 1].z;
			radius[1] = Settings.Resolution[i + 1].w;
		}
		done = level(i ? 2 : 3, Textures.BloomTexture[i + 1], i);
	}
	if (!done) {
		Logger::Log("[ERROR] : Bloom dispatch failed, drawing the passes");
		computeFailed = true;
	}
	return done;
}
