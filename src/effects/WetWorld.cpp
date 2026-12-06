#include <algorithm>
#include <cmath>

#include "WetWorld.h"
#include "../core/GpuProfiler.h"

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
	Constants.Data.x = TheShaderManager->Effects.Rain->Constants.RainAnimator.GetValue();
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
}

void WetWorldEffect::ReleaseMask() {
	if (MaskSurface) { MaskSurface->Release(); MaskSurface = nullptr; }
	if (MaskTexture) { MaskTexture->Release(); MaskTexture = nullptr; }
	if (TempSurface) { TempSurface->Release(); TempSurface = nullptr; }
	if (TempTexture) { TempTexture->Release(); TempTexture = nullptr; }
	maskResolution = 0;
	maskValid = false;
}

bool WetWorldEffect::EnsureMask(IDirect3DDevice9* Device, int Resolution) {
	if (MaskTexture && TempTexture && maskResolution == Resolution) return true;
	ReleaseMask();
	if (FAILED(Device->CreateTexture(Resolution, Resolution, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &MaskTexture, NULL)) ||
		FAILED(Device->CreateTexture(Resolution, Resolution, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &TempTexture, NULL))) {
		Logger::Log("[ERROR] : WetWorld could not create the puddle mask targets (%i x %i)", Resolution, Resolution);
		ReleaseMask();
		return false;
	}
	MaskTexture->GetSurfaceLevel(0, &MaskSurface);
	TempTexture->GetSurfaceLevel(0, &TempSurface);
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
	}
	Device->SetRenderTarget(0, RenderTarget);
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
			maskValid = true;
			lastOrthoRedraw = TheShadowManager->OrthoRedrawCount;
			lastPuddleAmount = amount;
		}
	}
	else return; // no mask target: nothing sensible to draw

	EffectRecord::Render(Device, RenderTarget, RenderedSurface, 1, ClearRenderTarget, SourceBuffer); // technique 1: scene shading
}

bool WetWorldEffect::ShouldRender() { 
	return (Constants.Data.x || Constants.Data.z) && TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater;
};