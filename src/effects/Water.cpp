#include <algorithm>
#include <cmath>
#include <vector>

#include "Water.h"
#include "../core/DxvkExt.h"
#include "../core/GpuProfiler.h"
#include "../core/Compute/OceanSpectrum.h"
#include "../core/Compute/OceanRows.spv.h"
#include "../core/Compute/OceanColumns.spv.h"
#include "../core/Compute/OceanMips.spv.h"

void WaterShaders::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_WaterDeepColor", &Constants.deepColor);
	TheShaderManager->RegisterConstant("TESR_WaterShallowColor", &Constants.shallowColor);
	TheShaderManager->RegisterConstant("TESR_WaterLODColor", &Constants.LODColor);
	TheShaderManager->RegisterConstant("TESR_WaterIce", &Constants.Ice);
	TheShaderManager->RegisterConstant("TESR_WaterFlow", &Constants.Flow);
	TheShaderManager->RegisterConstant("TESR_WaterSwell", &Constants.Swell);
	TheShaderManager->RegisterConstant("TESR_WaterOcean", &Constants.Ocean);
	TheShaderManager->RegisterConstant("TESR_WaterSSPR", &Constants.Sspr);
	TheShaderManager->RegisterConstant("TESR_WaterSSPR2", &Constants.Sspr2);
	TheShaderManager->RegisterConstant("TESR_WaterShadowSink", &Constants.ShadowSink);
	// the map: written by compute with our DXVK build, else a 1x1 stand-in no shader reads (the strength stays 0)
	if (!OceanMap) {
		INvgxDxvkExt* ext = DxvkExt::Get();
		oceanComputed = ext && SUCCEEDED(ext->CreateStorageTexture(OceanSize, OceanSize, 9, D3DFMT_A16B16G16R16F, &OceanMap));
		if (!oceanComputed) TheRenderManager->device->CreateTexture(1, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &OceanMap, NULL);
	}
	TheTextureManager->RegisterTexture("TESR_OceanMap", (IDirect3DBaseTexture9**)&OceanMap);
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
	// More planes than slots (a river next to a lake): the farther ones used to be dropped, and whether their water counted then
	// hung on which water the camera faced. Planes at one height become one disc around both, the pair that grows least first.
	// The test is "at this height and inside", so a disc reaching over dry land only matters to ground at exactly that height.
	// Only worked out again when the planes change (a cell was loaded or dropped).
	const int found = (int)planes.size();
	std::vector<D3DXVECTOR4> seen;
	for (const auto& plane : planes) seen.push_back(plane.second);
	const bool known = seen.size() == PlanesSeen.size() && (seen.empty() || !memcmp(seen.data(), PlanesSeen.data(), seen.size() * sizeof(D3DXVECTOR4)));
	const auto distance = [](const D3DXVECTOR4& plane) {
		const float dx = plane.x - Player->pos.x, dy = plane.y - Player->pos.y;
		return (std::max)(0.0f, sqrtf(dx * dx + dy * dy) - plane.w);
	};
	if (known && found > PlaneSlots) {
		planes.clear();
		for (const D3DXVECTOR4& plane : PlanesMerged) planes.push_back({ distance(plane), plane });
	}
	while (!known && (int)planes.size() > PlaneSlots) {
		size_t first = 0, second = 0;
		float least = FLT_MAX;
		D3DXVECTOR4 merged;
		for (size_t i = 0; i < planes.size(); i++) for (size_t j = i + 1; j < planes.size(); j++) {
			const D3DXVECTOR4& a = planes[i].second;
			const D3DXVECTOR4& b = planes[j].second;
			if (fabsf(a.z - b.z) > 1.0f) continue;
			const float dx = b.x - a.x, dy = b.y - a.y, apart = sqrtf(dx * dx + dy * dy);
			D3DXVECTOR4 both = a.w >= apart + b.w ? a : b;
			if (a.w < apart + b.w && b.w < apart + a.w) {
				const float radius = (apart + a.w + b.w) * 0.5f, along = (radius - a.w) / apart;
				both = D3DXVECTOR4(a.x + dx * along, a.y + dy * along, a.z, radius);
			}
			const float growth = both.w - (std::max)(a.w, b.w);
			if (growth < least) { least = growth; first = i; second = j; merged = both; }
		}
		if (least == FLT_MAX) break;	// more heights than slots: the nearest ones win, as before
		planes[first] = { distance(merged), merged };
		planes.erase(planes.begin() + second);
	}
	if (!known) {
		PlanesSeen = seen;
		PlanesMerged.clear();
		for (const auto& plane : planes) PlanesMerged.push_back(plane.second);
		if (found > PlaneSlots) Logger::Log("Water: %d water planes loaded, merged to %d", found, (int)planes.size());
	}
	std::sort(planes.begin(), planes.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
	for (int i = 0; i < PlaneSlots; i++) Planes[i] = i < (int)planes.size() ? planes[i].second : D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
	// The list only knows the loaded cells: water further out is the engine's separate distant water. (It used to say "complete"
	// to any distance, so distant lakes were not water and snow lay on them.)
	const GridCellArray* cells = Tes ? Tes->gridCellArray : nullptr;
	const float loaded = cells ? (float)(cells->size / 2) * 4096.0f : 0.0f;
	Planes[PlaneSlots] = D3DXVECTOR4((int)planes.size() > PlaneSlots ? (std::min)(planes[PlaneSlots].first, loaded) : loaded, 0.0f, 0.0f, 0.0f);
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

// The FFT ocean for this frame: two compute dispatches and the mips. False: no ocean (the water keeps its own waves).
bool WaterShaders::UpdateOcean() {
	INvgxDxvkExt* ext = DxvkExt::Get();
	if (!ext || !oceanComputed || oceanFailed || !Enabled) return false;
	const float time = TheShaderManager->ShaderConst.GameTime.z;
	if (time == oceanTime) return true;	// second call in a frame, or paused
	GpuScope oceanScope(TheRenderManager->device, "Water.OceanFFT");	// the compute dispatches below, so DXVK numbers count them

	if (!OceanShaders[0]) {
		const NvgxBindingType rows[] = { NVGX_BIND_CONSTANTS, NVGX_BIND_SAMPLED, NVGX_BIND_BUFFER };
		const NvgxBindingType columns[] = { NVGX_BIND_CONSTANTS, NVGX_BIND_BUFFER, NVGX_BIND_BUFFER, NVGX_BIND_STORAGE };
		const NvgxBindingType mips[] = { NVGX_BIND_STORAGE, NVGX_BIND_STORAGE };
		if (FAILED(ext->CreateComputeShader(SpvOceanRows, sizeof(SpvOceanRows), rows, 3, 16, &OceanShaders[0])) ||
			FAILED(ext->CreateComputeShader(SpvOceanColumns, sizeof(SpvOceanColumns), columns, 4, 16, &OceanShaders[1])) ||
			FAILED(ext->CreateComputeShader(SpvOceanMips, sizeof(SpvOceanMips), mips, 2, 0, &OceanShaders[2])) ||
			FAILED(ext->CreateBuffer(OceanSize * OceanSize * 16, &OceanRowsBuffer)) ||
			FAILED(ext->CreateBuffer(OceanSize * OceanSize * 4, &OceanFoamBuffer)) ||
			FAILED(TheRenderManager->device->CreateTexture(OceanSize, OceanSize, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_MANAGED, &OceanStart, NULL))) {
			Logger::Log("[ERROR] : Water could not set up the FFT ocean");
			oceanFailed = true;
			return false;
		}
		Logger::Log("Water: FFT ocean in compute, %i x %i", OceanSize, OceanSize);
	}

	// the wind only changes at a loading screen (UpdateFlow), so the sea is rebuilt there
	if (oceanWind[0] != Constants.Flow.z || oceanWind[1] != Constants.Flow.w) {
		D3DLOCKED_RECT lock;
		if (FAILED(OceanStart->LockRect(0, &lock, NULL, 0))) return false;
		std::vector<float> spectrum(OceanSize * OceanSize * 4);
		OceanSpectrum(spectrum.data(), Constants.Flow.z, Constants.Flow.w);
		for (int y = 0; y < OceanSize; y++)
			memcpy((BYTE*)lock.pBits + y * lock.Pitch, &spectrum[y * OceanSize * 4], OceanSize * 16);
		OceanStart->UnlockRect(0);
		oceanWind[0] = Constants.Flow.z;
		oceanWind[1] = Constants.Flow.w;
	}

	const float elapsed = (oceanTime >= 0.0f && time > oceanTime) ? (std::min)(time - oceanTime, 0.25f) : 0.0f;
	oceanTime = time;
	// the river current carries the sea along; the shader's second tap repeats every 4 patches
	oceanDrift.x = fmodf(oceanDrift.x + Constants.Flow.x * elapsed / OceanPatch, 4.0f);
	oceanDrift.y = fmodf(oceanDrift.y + Constants.Flow.y * elapsed / OceanPatch, 4.0f);

	const D3DXVECTOR4 rowData(fmodf(time, OceanPeriod), 6.2831853f / OceanPatch, OceanGravity, 6.2831853f / OceanPeriod);
	const D3DXVECTOR4 columnData(expf(-elapsed / 1.0f), 1.5f, 0.55f, 4.0f);	// foam on about one twentieth of the sea, gone in about 1 s
	const NvgxResource rows[] = { {}, { OceanStart, NULL, NVGX_ALL_MIPS }, { NULL, OceanRowsBuffer, 0 } };
	const NvgxResource columns[] = { {}, { NULL, OceanRowsBuffer, 0 }, { NULL, OceanFoamBuffer, 0 }, { OceanMap, NULL, 0 } };
	bool done = SUCCEEDED(ext->Dispatch(OceanShaders[0], rows, 3, &rowData, sizeof(rowData), 1, OceanSize, 1)) &&
		SUCCEEDED(ext->Dispatch(OceanShaders[1], columns, 4, &columnData, sizeof(columnData), OceanSize, 1, 1));
	for (UINT level = 1; done && level < 9; level++) {
		const NvgxResource mips[] = { { OceanMap, NULL, level - 1 }, { OceanMap, NULL, level } };
		const UINT groups = ((OceanSize >> level) + 7) / 8;
		done = SUCCEEDED(ext->Dispatch(OceanShaders[2], mips, 2, NULL, 0, groups, groups, 1));
	}
	if (!done) {
		Logger::Log("[ERROR] : Water FFT ocean dispatch failed");
		oceanFailed = true;
	}
	return done;
}

// River current, swells and caustics from above: large outdoor water only, never blood or lava. The swell direction is
// taken from the wind at a loading screen (worldspace change, wait, travel) and then held: turning the waves in view
// would make them crawl all over the lake.
void WaterShaders::UpdateFlow(TESWaterForm* currentWater, TESWorldSpace* worldSpace) {
	const bool jumped = SwellTimeJump.Check(1.0f);
	if (jumped || worldSpace != SwellWorldSpace) {
		SwellWorldSpace = worldSpace;
		const Sky* sky = Tes->sky;
		float direction = sky ? sky->windDirection : 0.0f;
		if (direction > 6.3f) direction *= 0.0174532925f;
		// (sin, cos) of Sky::windDirection is where the wind blows to, as the snow and sandstorm effects read it
		Constants.Flow.z = sinf(direction);
		Constants.Flow.w = cosf(direction);
	}

	bool draw = TheShaderManager->GameState.isExterior && !TheSettingManager->Original();
	if (currentWater) {
		const UInt32 type = currentWater->GetWaterType();
		if (type == TESWaterForm::WaterType::kWaterType_Blood || type == TESWaterForm::WaterType::kWaterType_Lava) draw = false;
	}

	const float length = sqrtf(Flow.DirX * Flow.DirX + Flow.DirY * Flow.DirY);
	const float speed = (draw && length > 0.001f) ? Flow.Speed / length : 0.0f;
	Constants.Flow.x = Flow.DirX * speed;
	Constants.Flow.y = Flow.DirY * speed;
	Constants.Swell = D3DXVECTOR4(draw ? Flow.SwellStrength : 0.0f, Flow.SwellScale, draw ? Flow.CausticsAbove : 0.0f, 0.0f);

	// computed only with a water plane loaded
	const bool ocean = draw && Ocean.Enabled && Ocean.Strength > 0.0f && Planes[0].w > 0.0f && UpdateOcean();
	if (draw && Ocean.Enabled && DxvkExt::Get())
		DxvkExt::ReportPath("OceanFFT", "Water", ocean ? DxvkExt::Path::Compute : oceanFailed ? DxvkExt::Path::Failed : DxvkExt::Path::Pixel,
			ocean || oceanFailed ? nullptr : "normal-map waves (no large water in view, or strength 0)");
	Constants.Ocean = D3DXVECTOR4(ocean ? Ocean.Strength : 0.0f, Ocean.Foam, oceanDrift.x, oceanDrift.y);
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
	UpdateFlow(currentWater, worldSpace);
	{	// screen-space reflections: x is set by the reflection hook (it knows whether the world render is skipped this frame)
		VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
		Constants.Sspr = D3DXVECTOR4(SsprActive ? 1.0f : 0.0f, (float)Sspr.Steps, Sspr.Thickness, Sspr.MaxDistance);
		Constants.Sspr2 = D3DXVECTOR4(Sspr.EdgeFade, clouds ? std::clamp(clouds->Settings.WaterReflections, 0.0f, 1.0f) : 0.0f, 0.0f, 0.0f);
	}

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

	const char* ssprSection = "Shaders.Water.ScreenReflections";
	Sspr.Mode = TheSettingManager->GetSettingI(ssprSection, "Mode");
	Sspr.Steps = std::clamp(TheSettingManager->GetSettingI(ssprSection, "Steps"), 4, 32);
	Sspr.Thickness = std::clamp(TheSettingManager->GetSettingF(ssprSection, "Thickness"), 1.0f, 500.0f);
	Sspr.EdgeFade = std::clamp(TheSettingManager->GetSettingF(ssprSection, "EdgeFade"), 0.005f, 0.5f);
	Sspr.MaxDistance = std::clamp(TheSettingManager->GetSettingF(ssprSection, "MaxDistance"), 500.0f, 100000.0f);

	// shadows on water: off the surface, into the water (SunShadows.fx.hlsl WaterShadow). Set here, not in UpdateConstants:
	// the shadow pass reads it with or without the water shaders.
	const char* shadowSection = "Shaders.Water.Shadows";
	Constants.ShadowSink = D3DXVECTOR4(TheSettingManager->GetSettingI(shadowSection, "Sink") != 0 && !TheSettingManager->Original() ? 1.0f : 0.0f,
		std::clamp(TheSettingManager->GetSettingF(shadowSection, "Strength"), 0.0f, 1.0f),
		std::clamp(TheSettingManager->GetSettingF(shadowSection, "Depth"), 5.0f, 500.0f), 0.0f);

	const char* flowSection = "Shaders.Water.Default";
	Flow.DirX = TheSettingManager->GetSettingF(flowSection, "FlowDirX");
	Flow.DirY = TheSettingManager->GetSettingF(flowSection, "FlowDirY");
	Flow.Speed = std::clamp(TheSettingManager->GetSettingF(flowSection, "FlowSpeed"), 0.0f, 500.0f);
	Flow.SwellStrength = std::clamp(TheSettingManager->GetSettingF(flowSection, "SwellStrength"), 0.0f, 2.0f);
	Flow.SwellScale = std::clamp(TheSettingManager->GetSettingF(flowSection, "SwellScale"), 0.25f, 4.0f);
	Flow.CausticsAbove = std::clamp(TheSettingManager->GetSettingF(flowSection, "causticsAbove"), 0.0f, 3.0f);

	Ocean.Enabled = TheSettingManager->GetSettingI(flowSection, "OceanFFT") != 0;
	Ocean.Strength = std::clamp(TheSettingManager->GetSettingF(flowSection, "OceanStrength"), 0.0f, 2.0f);
	Ocean.Foam = std::clamp(TheSettingManager->GetSettingF(flowSection, "OceanFoam"), 0.0f, 1.0f);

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