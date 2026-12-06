#include <algorithm>
#include <cmath>
#include <vector>

#include "Water.h"

void WaterShaders::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_WaterDeepColor", &Constants.deepColor);
	TheShaderManager->RegisterConstant("TESR_WaterShallowColor", &Constants.shallowColor);
	TheShaderManager->RegisterConstant("TESR_WaterLODColor", &Constants.LODColor);
	TheShaderManager->RegisterConstant("TESR_WaterIce", &Constants.Ice);
	TheShaderManager->RegisterConstant("TESR_WaterFog", &Constants.Fog);
	TheShaderManager->RegisterConstant("TESR_WaterCoefficients", &Constants.Default.waterCoefficients);
	TheShaderManager->RegisterConstant("TESR_WaveParams", &Constants.Default.waveParams);
	TheShaderManager->RegisterConstant("TESR_WaterVolume", &Constants.Default.waterVolume);
	TheShaderManager->RegisterConstant("TESR_WaterSettings", &Constants.Default.waterSettings);
	TheShaderManager->RegisterConstant("TESR_WaterPlanes", &Planes[0]);
	// managed pool: survives a device reset
	if (!PlaneMap && FAILED(TheRenderManager->device->CreateTexture(PlaneMapWidth, 1, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_MANAGED, &PlaneMap, NULL)))
		Logger::Log("[ERROR] : Failed to init texture TESR_WaterPlaneMap");
	TheTextureManager->RegisterTexture("TESR_WaterPlaneMap", (IDirect3DBaseTexture9**)&PlaneMap);
	TheShaderManager->RegisterConstant("TESR_WaterShorelineParams", &Constants.Default.shorelineParams);
	TheShaderManager->RegisterConstant("TESR_PlacedWaterCoefficients", &Constants.Placed.waterCoefficients);
	TheShaderManager->RegisterConstant("TESR_PlacedWaveParams", &Constants.Placed.waveParams);
	TheShaderManager->RegisterConstant("TESR_PlacedWaterVolume", &Constants.Placed.waterVolume);
	TheShaderManager->RegisterConstant("TESR_PlacedWaterSettings", &Constants.Placed.waterSettings);
	TheShaderManager->RegisterConstant("TESR_PlacedWaterShorelineParams", &Constants.Placed.shorelineParams);
}


// The water planes in the loaded cells, nearest first. The water height above is that of whichever water the camera faces,
// so testing it alone took roads at the height of some pool elsewhere for water. Runs whether the water shaders are on or not.
void WaterShaders::UpdatePlanes() {
	std::vector<std::pair<float, D3DXVECTOR4>> planes;
	if (Player && Tes && Tes->waterManager && TheShaderManager->GameState.isExterior) {
		DNode<WaterGroup>* group = Tes->waterManager->waterGroups.first;
		for (UInt32 i = 0; group && i < Tes->waterManager->waterGroups.count; i++, group = group->next) {
			if (!group->data) continue;
			DNode<TESObjectREFR>* plane = group->data->waterPlanes.first;
			for (UInt32 j = 0; plane && j < group->data->waterPlanes.count; j++, plane = plane->next) {
				NiNode* node = plane->data ? plane->data->GetNode() : nullptr;
				NiBound* bound = node ? node->GetWorldBound() : nullptr;
				if (!bound || bound->Radius <= 0.0f) continue;
				const float dx = bound->Center.x - Player->pos.x, dy = bound->Center.y - Player->pos.y;
				planes.push_back({ (std::max)(0.0f, sqrtf(dx * dx + dy * dy) - bound->Radius),
					D3DXVECTOR4(bound->Center.x, bound->Center.y, bound->Center.z, bound->Radius) });
			}
		}
	}
	std::sort(planes.begin(), planes.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
	for (int i = 0; i < PlaneSlots; i++) Planes[i] = i < (int)planes.size() ? planes[i].second : D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
	Planes[PlaneSlots] = D3DXVECTOR4((int)planes.size() > PlaneSlots ? planes[PlaneSlots].first : 1.0e9f, 0.0f, 0.0f, 0.0f);
	D3DLOCKED_RECT lock;
	if (PlaneMap && (!planeMapWritten || memcmp(PlanesInMap, Planes, sizeof(Planes))) && SUCCEEDED(PlaneMap->LockRect(0, &lock, NULL, 0))) {
		memset(lock.pBits, 0, PlaneMapWidth * sizeof(D3DXVECTOR4));
		memcpy(lock.pBits, Planes, sizeof(Planes));
		PlaneMap->UnlockRect(0);
		memcpy(PlanesInMap, Planes, sizeof(Planes));
		planeMapWritten = true;
	}
#ifdef NVR_DEV
	static int logged = -1;
	if ((int)planes.size() != logged) {
		logged = (int)planes.size();
		Logger::Log("Water: %d water planes; nearest at %.0f, height %.0f, radius %.0f", logged,
			logged ? planes[0].first : 0.0f, logged ? planes[0].second.z : 0.0f, logged ? planes[0].second.w : 0.0f);
	}
#endif
}

// Icy water. The level is summed from the game hours between calls, so the second call in a frame (UpdateConstants runs
// twice) adds nothing and takes nothing away. A game time jump (a wait, fast travel, a load) is handled like the snow
// cover's: forwards, the skipped hours count at the current weather; backwards or the first frame, full ice if it snows.
void WaterShaders::UpdateIce(TESWaterForm* currentWater) {
	const bool snow = TheShaderManager->GameState.isSnow;
	const float hours = TimeGlobals::Get()->GameDaysPassed->data * 24.0f;
	const float before = IceTimeJump.last;
	float elapsed = 0.0f;

	const bool jumped = IceTimeJump.Check(1.0f);
	if (jumped) {
		if (IceTimeJump.forward > 0.0f) elapsed = IceTimeJump.forward;
		else iceLevel = snow ? 1.0f : 0.0f;
	}
	else if (before >= 0.0f) elapsed = (std::max)(hours - before, 0.0f);

	iceLevel += snow ? elapsed / Ice.FreezeHours : -elapsed / Ice.ThawHours;
	iceLevel = std::clamp(iceLevel, 0.0f, 1.0f);
	if (jumped && Ice.Enabled)
		Logger::Log("Icy water: game time jump (%s %.2f h), freeze set to %.2f (%s)", elapsed > 0.0f ? "forwards" : "backwards or first frame", elapsed, iceLevel, snow ? "snowing" : "not snowing");
#ifdef NVR_DEV
	static int lastTenth = -1;	// test help: a line at every tenth of the way
	const int tenth = (int)(iceLevel * 10.0f);
	if (Ice.Enabled && tenth != lastTenth) {
		lastTenth = tenth;
		Logger::Log("Icy water: freeze %.2f (%s)", iceLevel, snow ? "snowing" : "not snowing");
	}
#endif

	// only drawn outdoors, and never on blood or lava
	bool draw = Ice.Enabled && TheShaderManager->GameState.isExterior && !TheSettingManager->Original();
	if (currentWater) {
		const UInt32 type = currentWater->GetWaterType();
		if (type == TESWaterForm::WaterType::kWaterType_Blood || type == TESWaterForm::WaterType::kWaterType_Lava) draw = false;
	}
	Constants.Ice = D3DXVECTOR4(draw ? iceLevel : 0.0f, Ice.Strength, Ice.Dusting, 0.0f);
}

void WaterShaders::UpdateConstants() {

	TESWaterForm* currentWater = NULL;
	float height = Tes->GetWaterHeight(Player, WorldSceneGraph, &currentWater);

	// get water height based on player position
	Constants.Default.waterSettings.x = height;
	Constants.Default.waterSettings.z = TheShaderManager->GameState.isUnderwater;
	Constants.Placed.waterSettings.x = Constants.Default.waterSettings.x;
	Constants.Placed.waterSettings.z = Constants.Default.waterSettings.z;

	TESWorldSpace* worldSpace = Player->GetWorldSpace();
	if (worldSpace) {
		TESWaterForm* LODWater = worldSpace->waterFormLast;
		if (LODWater)
			Constants.LODColor = LODWater->GetShallowColor()->toD3DXVECTOR4();
	}

	if (currentWater) {
		Constants.deepColor = currentWater->GetDeepColor()->toD3DXVECTOR4();
		Constants.shallowColor = currentWater->GetShallowColor()->toD3DXVECTOR4();
		Constants.Fog.x = currentWater->properties.fogNearUW;
		Constants.Fog.y = currentWater->properties.fogFarUW;
		Constants.Fog.z = currentWater->properties.fogAmountUW;
		Constants.Fog.z = 1;
	}

	UpdateIce(currentWater);

	// caustics strength
	Constants.Default.waterVolume.x = Constants.Placed.waterVolume.x = causticsStrength * TheShaderManager->ShaderConst.sunGlare;
}

void WaterShaders::UpdateSettings() {
	//SettingsWaterStruct* sws = NULL;

	Ice.Enabled = TheSettingManager->GetSettingI("Shaders.Water.Ice", "Enabled") != 0;
	Ice.FreezeHours = std::clamp(TheSettingManager->GetSettingF("Shaders.Water.Ice", "FreezeHours"), 0.05f, 240.0f);
	Ice.ThawHours = std::clamp(TheSettingManager->GetSettingF("Shaders.Water.Ice", "ThawHours"), 0.05f, 240.0f);
	Ice.Strength = std::clamp(TheSettingManager->GetSettingF("Shaders.Water.Ice", "Strength"), 0.0f, 1.0f);
	Ice.Dusting = std::clamp(TheSettingManager->GetSettingF("Shaders.Water.Ice", "Dusting"), 0.0f, 1.0f);

	TESWaterForm* currentWater = Player->parentCell->GetWaterForm();
	const char* sectionName = "Shaders.Water.Default";
	if (!TheShaderManager->GameState.isExterior) sectionName = "Shaders.Water.Interiors";
	
	if (currentWater) {
		UInt32 WaterType = currentWater->GetWaterType();
		if (WaterType == TESWaterForm::WaterType::kWaterType_Blood)
			sectionName = "Shaders.Water.Blood";
		else if (WaterType == TESWaterForm::WaterType::kWaterType_Lava)
			sectionName = "Shaders.Water.Lava";

		// world space specific settings. TODO Reimplement with Toml
		//else if (!(sws = TheSettingManager->GetSettingsWater(currentCell->GetEditorName())) && currentWorldSpace)
		//	sws = TheSettingManager->GetSettingsWater(currentWorldSpace->GetEditorName());
	}

	Constants.Default.waterCoefficients.x = TheSettingManager->GetSettingF(sectionName, "inExtCoeff_R");
	Constants.Default.waterCoefficients.y = TheSettingManager->GetSettingF(sectionName, "inExtCoeff_G");
	Constants.Default.waterCoefficients.z = TheSettingManager->GetSettingF(sectionName, "inExtCoeff_B");
	Constants.Default.waterCoefficients.w = TheSettingManager->GetSettingF(sectionName, "inScattCoeff");
	causticsStrength = TheSettingManager->GetSettingF(sectionName, "causticsStrength"); // later modified by current sunglare
	Constants.Default.waveParams.x = TheSettingManager->GetSettingF(sectionName, "choppiness");
	Constants.Default.waveParams.y = TheSettingManager->GetSettingF(sectionName, "waveWidth");
	Constants.Default.waveParams.z = TheSettingManager->GetSettingF(sectionName, "waveSpeed");
	Constants.Default.waveParams.w = TheSettingManager->GetSettingF(sectionName, "reflectivity");
	Constants.Default.waterSettings.y = TheSettingManager->GetSettingF(sectionName, "depthDarkness");
	Constants.Default.waterVolume.y = TheSettingManager->GetSettingF(sectionName, "shoreFactor");
	Constants.Default.waterVolume.z = TheSettingManager->GetSettingF(sectionName, "turbidity");
	Constants.Default.waterVolume.w = TheSettingManager->GetSettingF(sectionName, "causticsStrengthS");
	Constants.Default.shorelineParams.x = TheSettingManager->GetSettingF(sectionName, "shoreMovement");
	Constants.Default.waterSettings.w = TheSettingManager->GetSettingF(sectionName, "refractionPower");


	Constants.Placed.waveParams.x = TheSettingManager->GetSettingF("Shaders.Water.Placed", "choppiness");
	Constants.Placed.waveParams.y = TheSettingManager->GetSettingF("Shaders.Water.Placed", "waveWidth");
	Constants.Placed.waveParams.z = TheSettingManager->GetSettingF("Shaders.Water.Placed", "waveSpeed");
	Constants.Placed.waveParams.w = TheSettingManager->GetSettingF("Shaders.Water.Placed", "reflectivity");
	Constants.Placed.waterSettings.y = TheSettingManager->GetSettingF("Shaders.Water.Placed", "depthDarkness");
	Constants.Placed.waterVolume.y = TheSettingManager->GetSettingF("Shaders.Water.Placed", "shoreFactor");
	Constants.Placed.waterVolume.z = TheSettingManager->GetSettingF("Shaders.Water.Placed", "turbidity");
	Constants.Placed.waterVolume.w = TheSettingManager->GetSettingF("Shaders.Water.Placed", "causticsStrengthS");
	Constants.Placed.shorelineParams.x = TheSettingManager->GetSettingF("Shaders.Water.Placed", "shoreMovement");
	Constants.Placed.waterSettings.w = TheSettingManager->GetSettingF("Shaders.Water.Placed", "refractionPower");
}