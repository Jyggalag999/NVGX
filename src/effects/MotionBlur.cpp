#include <algorithm>

#include "MotionBlur.h"
#include "../core/GpuProfiler.h"

void MotionBlurEffect::UpdateConstants() {
	ValuesStruct category = Settings.FirstPerson;
	if (!TheCameraManager->IsFirstPerson()) category = Settings.ThirdPerson;

	float AngleZ = D3DXToDegree(Player->rot.z);
	float AngleX = D3DXToDegree(Player->rot.x);
	float fMotionBlurAmtX = Constants.oldAngleZ - AngleZ;
	float fMotionBlurAmtY = Constants.oldAngleX - AngleX;
	float fBlurDistScratchpad = fMotionBlurAmtX + 360.0f;
	float fBlurDistScratchpad2 = (AngleZ - Constants.oldAngleZ + 360.0f) * -1.0f;

	if (abs(fMotionBlurAmtX) > abs(fBlurDistScratchpad))
		fMotionBlurAmtX = fBlurDistScratchpad;
	else if (abs(fMotionBlurAmtX) > abs(fBlurDistScratchpad2))
		fMotionBlurAmtX = fBlurDistScratchpad2;

	const double now = TheFrameRateManager->Time;
	const float angleSq = fMotionBlurAmtX * fMotionBlurAmtX + fMotionBlurAmtY * fMotionBlurAmtY;
	if (lastLegacyUpdate < 0.0 || now - lastLegacyUpdate > 0.2 || now < lastLegacyUpdate || TheShaderManager->GameState.isCellChanged || angleSq > 6400.0f) {
		Constants.oldAmountX = Constants.oldAmountY = 0.0f;
		Constants.oldoldAmountX = Constants.oldoldAmountY = 0.0f;
		fMotionBlurAmtX = fMotionBlurAmtY = 0.0f;
	}
	lastLegacyUpdate = now;
	if (angleSq < category.BlurCutOff) {
		fMotionBlurAmtX = 0.0f;
		fMotionBlurAmtY = 0.0f;
	}

	Constants.Data.x = (Constants.oldoldAmountX + Constants.oldAmountX + fMotionBlurAmtX) / 3.0f;
	Constants.Data.y = (Constants.oldoldAmountY + Constants.oldAmountY + fMotionBlurAmtY) / 3.0f;
	Constants.oldAngleZ = AngleZ;
	Constants.oldAngleX = AngleX;
	Constants.oldoldAmountX = Constants.oldAmountX;
	Constants.oldoldAmountY = Constants.oldAmountY;
	Constants.oldAmountX = fMotionBlurAmtX;
	Constants.oldAmountY = fMotionBlurAmtY;
	Constants.BlurParams.x = category.GaussianWeight;
	Constants.BlurParams.y = category.BlurScale;
	Constants.BlurParams.z = category.BlurOffsetMax;
}

void MotionBlurEffect::UpdateSettings() {
	Settings.FirstPerson.BlurCutOff = TheSettingManager->GetSettingF("Shaders.MotionBlur.FirstPersonView", "BlurCutOff");
	Settings.FirstPerson.GaussianWeight = TheSettingManager->GetSettingF("Shaders.MotionBlur.FirstPersonView", "GaussianWeight");
	Settings.FirstPerson.BlurScale = TheSettingManager->GetSettingF("Shaders.MotionBlur.FirstPersonView", "BlurScale");
	Settings.FirstPerson.BlurOffsetMax = TheSettingManager->GetSettingF("Shaders.MotionBlur.FirstPersonView", "BlurOffsetMax");

	Settings.ThirdPerson.BlurCutOff = TheSettingManager->GetSettingF("Shaders.MotionBlur.ThirdPersonView", "BlurCutOff");
	Settings.ThirdPerson.GaussianWeight = TheSettingManager->GetSettingF("Shaders.MotionBlur.ThirdPersonView", "GaussianWeight");
	Settings.ThirdPerson.BlurScale = TheSettingManager->GetSettingF("Shaders.MotionBlur.ThirdPersonView", "BlurScale");
	Settings.ThirdPerson.BlurOffsetMax = TheSettingManager->GetSettingF("Shaders.MotionBlur.ThirdPersonView", "BlurOffsetMax");

	const char* s = "Shaders.MotionBlur.Main";
	Settings.Mode = TheSettingManager->GetSettingI(s, "Mode");
	Settings.Shutter = std::clamp(TheSettingManager->GetSettingF(s, "Shutter"), 0.0f, 2.0f);
	Settings.CameraMove = std::clamp(TheSettingManager->GetSettingF(s, "CameraMove"), 0.0f, 1.0f);
	Settings.MaxBlurPixels = std::clamp(TheSettingManager->GetSettingI(s, "MaxBlurPixels"), 4, 64);
	Settings.Samples = std::clamp(TheSettingManager->GetSettingI(s, "Samples"), 5, 31);
	Settings.DebugView = TheSettingManager->GetSettingI(s, "DebugView");
}

void MotionBlurEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_MotionBlurParams", &Constants.BlurParams);
	TheShaderManager->RegisterConstant("TESR_MotionBlurData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_MotionBlurVelocity", &Constants.Velocity);
	TheShaderManager->RegisterConstant("TESR_MotionBlurTiles", &Constants.Tiles);
	TheShaderManager->RegisterConstant("TESR_MotionBlurTileCount", &Constants.TileCount);
	TheShaderManager->RegisterConstant("TESR_MotionBlurPrevProjection", &Constants.PrevProjection);
	TheShaderManager->RegisterConstant("TESR_MotionBlurCameraDelta", &Constants.CameraDelta);
	TheShaderManager->RegisterConstant("TESR_MotionBlurPrevViewTransform", (D3DXVECTOR4*)&Constants.PrevViewTransform);
}

bool MotionBlurEffect::UseReconstruction() {
	return Settings.Mode == 1 && !texturesFailed && !TheSettingManager->Original();
}

// The reconstruction keeps its own copy of last frame's camera: TAA's copy already holds the current camera by the time this effect runs.
void MotionBlurEffect::PrepareFrame() {
	moving = false;
	if (!Enabled || Effect == nullptr || !UseReconstruction()) { cameraValid = false; return; }

	LARGE_INTEGER now, frequency;
	QueryPerformanceCounter(&now);
	QueryPerformanceFrequency(&frequency);
	const float seconds = (float)(now.QuadPart - lastFrame.QuadPart) / (float)frequency.QuadPart;
	lastFrame = now;

	const D3DXMATRIX& view = TheRenderManager->viewMatrix;
	const D3DXVECTOR4 position = TheRenderManager->CameraPosition;
	const D3DXVECTOR2 projection(TheRenderManager->projMatrix._11, TheRenderManager->projMatrix._22);
	const D3DXVECTOR4 delta = position - lastPosition;

	// columns 1 and 2 are the camera's up and forward axes
	const D3DXMATRIX& prev = lastView;
	const float upDot = view._12 * prev._12 + view._22 * prev._22 + view._32 * prev._32;
	const float forwardDot = view._13 * prev._13 + view._23 * prev._23 + view._33 * prev._33;
	const float distance = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);

	// No blur across a gap (menu, hitch, effect just turned on) or a camera cut (load, teleport, VATS, scope zoom).
	const bool continuous = cameraValid && seconds > 0.0f && seconds < 0.2f && !TheShaderManager->GameState.isCellChanged &&
		distance < 300.0f && forwardDot > 0.7f && fabsf(projection.x - lastProjection.x) < 0.2f * projection.x;

	if (continuous) {
		Constants.CameraDelta = D3DXVECTOR4(delta.x, delta.y, delta.z, 0.0f);
		// radius = half of the motion the shutter is open for, at a 60 FPS frame so the look holds at any frame rate
		Constants.Velocity.x = 0.5f * Settings.Shutter * std::clamp((1.0f / 60.0f) / seconds, 0.1f, 4.0f);
		Constants.Velocity.y = Settings.CameraMove;
		Constants.Velocity.z = (float)Settings.MaxBlurPixels;
		Constants.Velocity.w = (float)Settings.Samples;
		moving = upDot < 0.9999999f || forwardDot < 0.9999999f || distance * Settings.CameraMove > 0.05f ||
			fabsf(projection.x - lastProjection.x) > 0.0001f;
		if (Settings.DebugView) moving = true;
	}
	Constants.PrevViewTransform = lastView;
	Constants.PrevProjection = D3DXVECTOR4(lastProjection.x, lastProjection.y, 0.0f, 0.0f);
	lastView = view;
	lastProjection = projection;
	lastPosition = position;
	cameraValid = true;
}

const char* MotionBlurEffect::PassProfileName(UINT Pass) {
	static const char* const names[] = { "MotionBlur velocity", "MotionBlur tile x", "MotionBlur tile y", "MotionBlur neighbour", "MotionBlur gather" };
	return UseReconstruction() && Pass < 5 ? names[Pass] : nullptr;
}

void MotionBlurEffect::ReleaseTextures() {
	for (int i = 0; i < BufferCount; i++) {
		if (Surfaces[i]) { Surfaces[i]->Release(); Surfaces[i] = nullptr; }
		if (Textures[i]) { Textures[i]->Release(); Textures[i] = nullptr; }
	}
	tileSize = 0;
}

bool MotionBlurEffect::EnsureTextures(int tile) {
	if (tile == tileSize) return true;
	ReleaseTextures();
	const UINT width = (TheRenderManager->width + 1) / 2;
	const UINT height = (TheRenderManager->height + 1) / 2;
	const UINT tilesX = (width + tile - 1) / tile;
	const UINT tilesY = (height + tile - 1) / tile;
	const UINT sizes[BufferCount][2] = { { width, height }, { tilesX, height }, { tilesX, tilesY }, { tilesX, tilesY } };
	for (int i = 0; i < BufferCount; i++) {
		if (FAILED(TheRenderManager->device->CreateTexture(sizes[i][0], sizes[i][1], 1, D3DUSAGE_RENDERTARGET, D3DFMT_G16R16F, D3DPOOL_DEFAULT, &Textures[i], NULL)) ||
			FAILED(Textures[i]->GetSurfaceLevel(0, &Surfaces[i]))) {
			Logger::Log("[ERROR] Motion blur: could not create its buffers; using the old blur (Mode 0) until restart");
			ReleaseTextures();
			texturesFailed = true;
			return false;
		}
	}
	tileSize = tile;
	Constants.Tiles.x = (float)width;
	Constants.Tiles.y = (float)height;
	Constants.Tiles.z = (float)tile;
	Constants.TileCount = D3DXVECTOR4((float)tilesX, (float)tilesY, 0.0f, 0.0f);
	return true;
}

void MotionBlurEffect::Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) {
	if (!UseReconstruction()) {
		EffectRecord::Render(Device, RenderTarget, RenderedSurface, techniqueIndex, ClearRenderTarget, SourceBuffer);
		return;
	}
	D3DXHANDLE technique = Enabled && Effect && moving ? Effect->GetTechniqueByName("Reconstruct") : NULL;
	// a tile is as wide as the longest blur radius (in half resolution texels)
	if (!technique || !EnsureTextures((Settings.MaxBlurPixels + 1) / 2)) {
		renderTime = 0.0f;
		return;
	}

	auto timer = TimeLogger();
	GpuScope gpuScope(Device, Name);
	Constants.Tiles.w = (float)Settings.DebugView;

	FrameChain& chain = TheShaderManager->Chain;
	const bool chained = chain.Owns(RenderTarget, RenderedSurface);
	Effect->SetTechnique(technique);
	SetCT();
	UINT passes = 0;
	if (SUCCEEDED(BeginEffect(&passes))) {
		for (UINT p = 0; p < passes && p < 5; p++) {
			const bool last = p == 4;
			bool direct = false;
			IDirect3DSurface9* destination;
			// samplers 3-5 are this effect's own buffers; unbind them so none is read while it is the target
			for (DWORD slot = 3; slot <= 5; slot++) Device->SetTexture(slot, nullptr);
			if (!last) destination = Surfaces[p];
			else if (chained) {
				direct = chain.IsDirectFinal(this);
				destination = direct ? chain.FinalSurface() : chain.Output();
			}
			else destination = RenderTarget;
			Device->SetRenderTarget(0, destination);
			GpuScope passScope(Device, PassProfileName(p));
			Effect->BeginPass(p);
			RebindSlotTextures();
			// s3 = velocity, s4 = the previous tile pass, s5 = neighbourhood maximum
			if (p > 0) Device->SetTexture(3, Textures[VelocityBuffer]);
			if (p == 2 || p == 3) Device->SetTexture(4, Textures[p - 1]);
			if (last) Device->SetTexture(5, Textures[NeighbourBuffer]);
			Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			Effect->EndPass();
		}
		EndEffect();
		if (chained) {
			if (chain.IsDirectFinal(this)) chain.CommitFinal();
			else chain.Commit();
		}
		else if (RenderedSurface && RenderedSurface != RenderTarget) Device->StretchRect(RenderTarget, NULL, RenderedSurface, NULL, D3DTEXF_LINEAR);
	}
	for (DWORD slot = 3; slot <= 5; slot++) Device->SetTexture(slot, nullptr);
	Device->SetRenderTarget(0, RenderTarget);

	renderTime = timer.LogTime("EffectRecord::Render MotionBlur");
}

bool MotionBlurEffect::ShouldRender()
{
	if (UseReconstruction()) return moving;
	return Constants.Data.x || Constants.Data.y; 
};