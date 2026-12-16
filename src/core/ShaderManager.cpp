#include "CellProfiler.h"
#ifdef NVR_DEV
#include "Locations/HotReload.h"
#endif
#include "MemoryLog.h"
#include "ShaderCompileQueue.h"
#ifdef NVR_DEV
#include "ShaderCoverage.h"
#endif
#define RESZ_CODE 0x7FA05000
#include "GpuProfiler.h"
#include "PortalLights.h"
#include "SkyColors.h"
#include "StormAudio.h"
#include "WeatherClass.h"

/**
* Initializes the Shader Manager Singleton.
* The Shader Manager creates and holds onto the Effects activated in the Settings Manager, and sets the constants.
*/
void ShaderManager::Initialize() {

	auto timer = TimeLogger();

	Logger::Log("Starting the shaders manager...");
	TheShaderManager = new ShaderManager();
	ShaderCompileQueue::Start();	// game shaders compile on worker threads while the effects below compile here
	TheShaderManager->FrameVertex = NULL;

	TheShaderManager->EffectReloadQueued = false;

	memset(TheShaderManager->WaterVertexShaders, NULL, sizeof(WaterVertexShaders));
	memset(TheShaderManager->WaterPixelShaders, NULL, sizeof(WaterPixelShaders));

	TheShaderManager->CreateFrameVertex(TheRenderManager->width, TheRenderManager->height, &TheShaderManager->FrameVertex);

	TheShaderManager->PreviousCell = nullptr;
	TheShaderManager->IsMenuSwitch = false;

	// Make sure the shader/effect cache directories exist.
	std::error_code ec;

	std::filesystem::create_directories("data/Shaders/NewVegasReloaded/Shaders/Cache/Bink", ec);
	if (ec) {
		Logger::Log("Failed to create shader cache directory: %s", ec.message());
	}
	std::filesystem::create_directories("data/Shaders/NewVegasReloaded/Shaders/Cache/Shadows", ec);
	if (ec) {
		Logger::Log("Failed to create shader cache directory: %s", ec.message());
	}
	std::filesystem::create_directories("data/Shaders/NewVegasReloaded/Effects/Cache", ec);
	if (ec) {
		Logger::Log("Failed to create effect cache directory: %s", ec.message());
	}

	// initializing the list of effect names
	TheShaderManager->RegisterEffect<AvgLumaEffect>(&TheShaderManager->Effects.AvgLuma);
	TheShaderManager->RegisterEffect<AmbientOcclusionEffect>(&TheShaderManager->Effects.AmbientOcclusion);
	TheShaderManager->RegisterEffect<AmbientLightEffect>(&TheShaderManager->Effects.AmbientLight);
	TheShaderManager->RegisterEffect<SkyViewEffect>(&TheShaderManager->Effects.SkyView);
	TheShaderManager->RegisterEffect<VolumetricLightEffect>(&TheShaderManager->Effects.VolumetricLight);
	TheShaderManager->RegisterEffect<SandstormEffect>(&TheShaderManager->Effects.Sandstorm);
	TheShaderManager->RegisterEffect<LightningEffect>(&TheShaderManager->Effects.Lightning);
	TheShaderManager->RegisterEffect<BloodLensEffect>(&TheShaderManager->Effects.BloodLens);
	TheShaderManager->RegisterEffect<BloodStainsEffect>(&TheShaderManager->Effects.BloodStains);
	TheShaderManager->RegisterEffect<BloomEffect>(&TheShaderManager->Effects.Bloom);
	TheShaderManager->RegisterEffect<BloomLegacyEffect>(&TheShaderManager->Effects.BloomLegacy);
	TheShaderManager->RegisterEffect<ColoringEffect>(&TheShaderManager->Effects.Coloring);
	TheShaderManager->RegisterEffect<CinemaEffect>(&TheShaderManager->Effects.Cinema);
	TheShaderManager->RegisterEffect<CombineDepthEffect>(&TheShaderManager->Effects.CombineDepth);
	TheShaderManager->RegisterEffect<DepthOfFieldEffect>(&TheShaderManager->Effects.DepthOfField);
	TheShaderManager->RegisterEffect<DebugEffect>(&TheShaderManager->Effects.Debug);
	TheShaderManager->RegisterEffect<ExposureEffect>(&TheShaderManager->Effects.Exposure);
	TheShaderManager->RegisterEffect<FlashlightEffect>(&TheShaderManager->Effects.Flashlight);
	TheShaderManager->RegisterEffect<GodRaysEffect>(&TheShaderManager->Effects.GodRays);
	TheShaderManager->RegisterEffect<ImageAdjustEffect>(&TheShaderManager->Effects.ImageAdjust);
	TheShaderManager->RegisterEffect<LensEffect>(&TheShaderManager->Effects.Lens);
	TheShaderManager->RegisterEffect<LowHFEffect>(&TheShaderManager->Effects.LowHF);
	TheShaderManager->RegisterEffect<LutEffect>(&TheShaderManager->Effects.Lut);
	TheShaderManager->RegisterEffect<VolumetricCloudsEffect>(&TheShaderManager->Effects.VolumetricClouds);
	TheShaderManager->RegisterEffect<HorizonCloudsEffect>(&TheShaderManager->Effects.HorizonClouds);
	TheShaderManager->RegisterEffect<MotionBlurEffect>(&TheShaderManager->Effects.MotionBlur);
	TheShaderManager->RegisterEffect<NormalsEffect>(&TheShaderManager->Effects.Normals);
	TheShaderManager->RegisterEffect<RainEffect>(&TheShaderManager->Effects.Rain);
	TheShaderManager->RegisterEffect<SharpeningEffect>(&TheShaderManager->Effects.Sharpening);
	TheShaderManager->RegisterEffect<HeatHazeEffect>(&TheShaderManager->Effects.HeatHaze);
	TheShaderManager->RegisterEffect<TAAEffect>(&TheShaderManager->Effects.TAA);
	TheShaderManager->RegisterEffect<SkyDitherEffect>(&TheShaderManager->Effects.SkyDither);
	TheShaderManager->RegisterEffect<AuroraEffect>(&TheShaderManager->Effects.Aurora);	// before FantasySky: it makes the shared noise
	TheShaderManager->RegisterEffect<FantasySkyEffect>(&TheShaderManager->Effects.FantasySky);
	TheShaderManager->RegisterEffect<SunGlareEffect>(&TheShaderManager->Effects.SunGlare);
	TheShaderManager->RegisterEffect<MeshBlendEffect>(&TheShaderManager->Effects.MeshBlend);
	TheShaderManager->RegisterEffect<ShadowsExteriorEffect>(&TheShaderManager->Effects.ShadowsExteriors);
	TheShaderManager->RegisterEffect<ShadowsInteriorsEffect>(&TheShaderManager->Effects.ShadowsInteriors);
	TheShaderManager->RegisterEffect<PointShadowsEffect>(&TheShaderManager->Effects.PointShadows);
	TheShaderManager->RegisterEffect<PointShadows2Effect>(&TheShaderManager->Effects.PointShadows2);
	TheShaderManager->RegisterEffect<SunShadowsEffect>(&TheShaderManager->Effects.SunShadows);
	TheShaderManager->RegisterEffect<ScopeShadowsEffect>(&TheShaderManager->Effects.ScopeShadows);
	TheShaderManager->RegisterEffect<SpecularEffect>(&TheShaderManager->Effects.Specular);
	TheShaderManager->RegisterEffect<SnowEffect>(&TheShaderManager->Effects.Snow);
	TheShaderManager->RegisterEffect<SnowAccumulationEffect>(&TheShaderManager->Effects.SnowAccumulation);
	TheShaderManager->RegisterEffect<MaterialFootprintsEffect>(&TheShaderManager->Effects.MaterialFootprints);
	TheShaderManager->RegisterEffect<UnderwaterEffect>(&TheShaderManager->Effects.Underwater);
	TheShaderManager->RegisterEffect<VolumetricFogEffect>(&TheShaderManager->Effects.VolumetricFog);
	TheShaderManager->RegisterEffect<WaterLensEffect>(&TheShaderManager->Effects.WaterLens);
	TheShaderManager->RegisterEffect<SnowLensEffect>(&TheShaderManager->Effects.SnowLens);
	TheShaderManager->RegisterEffect<WetWorldEffect>(&TheShaderManager->Effects.WetWorld);
	TheShaderManager->RegisterEffect<SMAAEffect>(&TheShaderManager->Effects.SMAA);

	TheShaderManager->RegisterShaderCollection<TonemappingShaders>(&TheShaderManager->Shaders.Tonemapping);
	TheShaderManager->RegisterShaderCollection<POMShaders>(&TheShaderManager->Shaders.POM);
	TheShaderManager->RegisterShaderCollection<PBRShaders>(&TheShaderManager->Shaders.PBR);
	TheShaderManager->RegisterShaderCollection<WaterShaders>(&TheShaderManager->Shaders.Water);
	TheShaderManager->RegisterShaderCollection<SkyShaders>(&TheShaderManager->Shaders.Sky);
	TheShaderManager->RegisterShaderCollection<SkinShaders>(&TheShaderManager->Shaders.Skin);
	TheShaderManager->RegisterShaderCollection<GrassShaders>(&TheShaderManager->Shaders.Grass);
	TheShaderManager->RegisterShaderCollection<TerrainShaders>(&TheShaderManager->Shaders.Terrain);
	TheShaderManager->RegisterShaderCollection<HandBloodShaders>(&TheShaderManager->Shaders.HandBlood);
	TheShaderManager->RegisterShaderCollection<ActorWetnessShaders>(&TheShaderManager->Shaders.ActorWetness);
	TheShaderManager->RegisterShaderCollection<GrassLightingShaders>(&TheShaderManager->Shaders.GrassLighting);
	
	//setup map of constant names
	TheShaderManager->RegisterConstant("TESR_WorldTransform", (D3DXVECTOR4*)&TheRenderManager->worldMatrix);
	TheShaderManager->RegisterConstant("TESR_ViewTransform", (D3DXVECTOR4*)&TheRenderManager->viewMatrix);
	TheShaderManager->RegisterConstant("TESR_InvViewTransform", (D3DXVECTOR4*)&TheRenderManager->InvViewMatrix);
	TheShaderManager->RegisterConstant("TESR_ProjectionTransform", (D3DXVECTOR4*)&TheRenderManager->projMatrix);
	TheShaderManager->RegisterConstant("TESR_InvProjectionTransform",  (D3DXVECTOR4*)&TheRenderManager->InvProjMatrix);
	TheShaderManager->RegisterConstant("TESR_WorldViewProjectionTransform",  (D3DXVECTOR4*)&TheRenderManager->WorldViewProjMatrix);
	TheShaderManager->RegisterConstant("TESR_InvViewProjectionTransform", (D3DXVECTOR4*)&TheRenderManager->InvViewProjMatrix);
	TheShaderManager->RegisterConstant("TESR_ViewProjectionTransform", (D3DXVECTOR4*)&TheRenderManager->ViewProjMatrix);
	TheShaderManager->RegisterConstant("TESR_OcclusionWorldViewProjTransform", (D3DXVECTOR4*)&TheShaderManager->ShaderConst.OcclusionMap.OcclusionWorldViewProj);
	TheShaderManager->RegisterConstant("TESR_LightPosition", (D3DXVECTOR4*) &TheShaderManager->LightPosition);
	TheShaderManager->RegisterConstant("TESR_LightColor", (D3DXVECTOR4*) &TheShaderManager->LightColor);
	TheShaderManager->RegisterConstant("TESR_SpotLightPosition", (D3DXVECTOR4*) &TheShaderManager->SpotLightPosition);
	TheShaderManager->RegisterConstant("TESR_SpotLightColor", (D3DXVECTOR4*) &TheShaderManager->SpotLightColor);
	TheShaderManager->RegisterConstant("TESR_SpotLightDirection", (D3DXVECTOR4*) &TheShaderManager->SpotLightDirection);
	TheShaderManager->RegisterConstant("TESR_SpotLightToWorldTransform", (D3DXVECTOR4*) &TheShaderManager->SpotLightWorldToLightMatrix[0]);
	TheShaderManager->RegisterConstant("TESR_ViewSpaceLightDir", &TheShaderManager->ShaderConst.ViewSpaceLightDir);
	TheShaderManager->RegisterConstant("TESR_ScreenSpaceLightDir", &TheShaderManager->ShaderConst.ScreenSpaceLightDir);
	TheShaderManager->RegisterConstant("TESR_ReciprocalResolution", &TheShaderManager->ShaderConst.ReciprocalResolution);
	TheShaderManager->RegisterConstant("TESR_CameraForward", &TheRenderManager->CameraForward);
	TheShaderManager->RegisterConstant("TESR_DepthConstants", &TheRenderManager->DepthConstants);
	TheShaderManager->RegisterConstant("TESR_CameraData", &TheRenderManager->CameraData);
	TheShaderManager->RegisterConstant("TESR_CameraPosition", &TheRenderManager->CameraPosition);
	TheShaderManager->RegisterConstant("TESR_SunDirection", &TheShaderManager->ShaderConst.SunDir);
	TheShaderManager->RegisterConstant("TESR_SunPosition", &TheShaderManager->ShaderConst.SunPosition);
	TheShaderManager->RegisterConstant("TESR_SunTiming", &TheShaderManager->ShaderConst.SunTiming);
	TheShaderManager->RegisterConstant("TESR_SunAmount", &TheShaderManager->ShaderConst.SunAmount);
	TheShaderManager->RegisterConstant("TESR_GameTime", &TheShaderManager->ShaderConst.GameTime);
	TheShaderManager->RegisterConstant("TESR_FogData", &TheShaderManager->ShaderConst.fogData);
	TheShaderManager->RegisterConstant("TESR_FogDistance", &TheShaderManager->ShaderConst.fogDistance);
	TheShaderManager->RegisterConstant("TESR_FogColor", &TheShaderManager->ShaderConst.fogColor);
	TheShaderManager->RegisterConstant("TESR_SunColor", &TheShaderManager->ShaderConst.sunColor);
	TheShaderManager->RegisterConstant("TESR_SunDiskColor", &TheShaderManager->ShaderConst.sunDiskColor);
	TheShaderManager->RegisterConstant("TESR_SunAmbient", &TheShaderManager->ShaderConst.sunAmbient);
	TheShaderManager->RegisterConstant("TESR_SkyColor", &TheShaderManager->ShaderConst.skyColor);
	TheShaderManager->RegisterConstant("TESR_SkyLowColor", &TheShaderManager->ShaderConst.skyLowColor);
	TheShaderManager->RegisterConstant("TESR_HorizonColor", &TheShaderManager->ShaderConst.horizonColor);

	TheShaderManager->InitializeConstants();

	timer.LogTime("ShaderManager::Initialize");
}

void ShaderManager::CreateFrameVertex(UInt32 Width, UInt32 Height, IDirect3DVertexBuffer9** FrameVertex) {
	
	void* VertexData = NULL;
	float OffsetX = (1.0f / (float)Width) * 0.5f;
	float OffsetY = (1.0f / (float)Height) * 0.5f;
	
	FrameVS FrameVertices[] = {
		{ -1.0f,  1.0f, 1.0f, 0.0f + OffsetX, 0.0f + OffsetY },
		{ -1.0f, -1.0f, 1.0f, 0.0f + OffsetX, 1.0f + OffsetY },
		{  1.0f,  1.0f, 1.0f, 1.0f + OffsetX, 0.0f + OffsetY },
		{  1.0f, -1.0f, 1.0f, 1.0f + OffsetX, 1.0f + OffsetY }
	};
	TheRenderManager->device->CreateVertexBuffer(4 * sizeof(FrameVS), D3DUSAGE_WRITEONLY, FrameFVF, D3DPOOL_DEFAULT, FrameVertex, NULL);
	(*FrameVertex)->Lock(0, 0, &VertexData, NULL);
	memcpy(VertexData, FrameVertices, sizeof(FrameVertices));
	(*FrameVertex)->Unlock();

}


/*
* Initializes and register an effect and its constants
*/
template <typename T> void ShaderManager::RegisterEffect(T** Pointer)
{
	T* effect = new T();
	*Pointer = effect;

	EffectsNames[effect->Name] = (EffectRecord**)Pointer;
	effect->UpdateSettings();
	effect->RegisterConstants();
	effect->RegisterTextures();
	effect->LoadEffect();
}


template <typename T> void ShaderManager::RegisterShaderCollection(T** Pointer)
{
	T* collection = new T();
	*Pointer = collection;
	
	ShaderNames[collection->Name] = (ShaderCollection**)Pointer;
	collection->RegisterConstants();
}


void ShaderManager::RegisterConstant(const char* Name, D3DXVECTOR4* FloatValue)
{
	ConstantsTable[Name] = FloatValue;
}


// Adapted from Vegas Shaders (core/ShaderManager.cpp). For the length of an extra camera's scene the memory the TESR_
// camera constants point at holds that camera's values; the picture's size is the reciprocal resolution (the sky rebuilds
// its view direction from the pixel). Sun shadow maps are not moved: NVGX's object shaders read none. The caller forces the
// next shader bind to upload again after each call (Render.cpp), since constants only reach a shader when its handle changes.
namespace {
	struct ExtraCameraSave {
		bool						active = false;
		RenderManager::CameraState	camera;
		D3DXVECTOR4					reciprocal, viewLight, screenLight;
	};
	ExtraCameraSave ExtraSave;
}

bool ShaderManager::BeginExtraCamera(NiCamera* camera, UINT width, UINT height) {
	ExtraCameraSave& s = ExtraSave;
	if (s.active || !camera || !width || !height) return false;
	TheRenderManager->SaveCameraState(&s.camera);
	if (!TheRenderManager->SetupExtraCamera(camera)) return false;	// (it changed nothing)
	s.active = true;

	s.reciprocal = ShaderConst.ReciprocalResolution;
	s.viewLight = ShaderConst.ViewSpaceLightDir;
	s.screenLight = ShaderConst.ScreenSpaceLightDir;
	// x, y: one pixel of the picture in uv; z: its aspect ratio; w: kept (the field of view CameraManager puts there)
	ShaderConst.ReciprocalResolution = D3DXVECTOR4(1.0f / (float)width, 1.0f / (float)height, (float)width / (float)height, s.reciprocal.w);
	D3DXVec4Transform(&ShaderConst.ScreenSpaceLightDir, &ShaderConst.SunDir, &TheRenderManager->ViewProjMatrix);
	D3DXVec4Normalize(&ShaderConst.ScreenSpaceLightDir, &ShaderConst.ScreenSpaceLightDir);
	D3DXVec4Transform(&ShaderConst.ViewSpaceLightDir, &ShaderConst.SunDir, &TheRenderManager->ViewMatrix);
	D3DXVec4Normalize(&ShaderConst.ViewSpaceLightDir, &ShaderConst.ViewSpaceLightDir);
	return true;
}

void ShaderManager::EndExtraCamera() {
	ExtraCameraSave& s = ExtraSave;
	if (!s.active) return;
	s.active = false;
	TheRenderManager->RestoreCameraState(&s.camera);
	ShaderConst.ReciprocalResolution = s.reciprocal;
	ShaderConst.ViewSpaceLightDir = s.viewLight;
	ShaderConst.ScreenSpaceLightDir = s.screenLight;
}

void ShaderManager::InitializeConstants() {

	ShaderConst.pWeather = NULL;

	ShaderConst.ReciprocalResolution.x = 1.0f / (float)TheRenderManager->width;
	ShaderConst.ReciprocalResolution.y = 1.0f / (float)TheRenderManager->height;
	ShaderConst.ReciprocalResolution.z = (float)TheRenderManager->width / (float)TheRenderManager->height;
	ShaderConst.ReciprocalResolution.w = 0.0f; // Reserved to store the FoV
}


/*
Updates the values of the constants that can be accessed from shader code, with values representing the state of the game's elements.
*/
void ShaderManager::UpdateConstants() {

	CellProfiler::Update(); // before anything else, so a location change is seen on its first frame
#ifdef NVR_DEV
	HotReload::Update(); // dev build: preset INIs / toml edited outside the game are read again
#endif
	MemoryLog::Update();
	if (TheLocationManager) TheLocationManager->Update(); // may change settings and weather values, before the flush below
	TheSettingManager->FlushPendingReload(); // apply settings changed by scripts/Locations since the last frame, before anything reads them

	if (Effects.Rain) Effects.Rain->UpdateMistLight(TheSettingManager->SettingsMain.Main.RenderEffects);
	if (!TheSettingManager->SettingsMain.Main.RenderEffects) return; // Main toggle

	auto timer = TimeLogger();

	bool IsThirdPersonView = !TheCameraManager->IsFirstPerson();
	Sky* WorldSky = Tes->sky;
	NiNode* SunRoot = WorldSky->sun->RootNode;
	TESClimate* currentClimate = WorldSky->firstClimate;
	TESWeather* currentWeather = WorldSky->firstWeather;
	TESWeather* previousWeather = WorldSky->secondWeather;
	TESObjectCELL* currentCell = Player->parentCell;
	TESWorldSpace* currentWorldSpace = Player->GetWorldSpace();
	TESRegion* currentRegion = Player->GetRegion();
	float weatherPercent = WorldSky->weatherPercent;
	float lastGameTime = ShaderConst.GameTime.y;
	const char* sectionName = NULL;
	avglumaRequired = false; // toggle for rendering AvgLuma
	orthoRequired = false; // toggle for rendering Ortho map

	if (Effects.Debug->Enabled) avglumaRequired = true;

	// context variables
	GameState.PipBoyIsOn = InterfaceManager->IsPipBoyOpen();
	GameState.VATSIsOn = InterfaceManager->IsActive(Menu::kMenuType_VATS);

	const bool bHasRTM = TheGameMenuManager->IsLiveMenu != nullptr;
	bool bComputersMenu = InterfaceManager->IsActive(Menu::kMenuType_Computers) && (bHasRTM ? (TheGameMenuManager->IsLiveMenu(Menu::kMenuType_Computers, false, false) == GameMenuManager::MENU_PAUSED) : true);
	if (!bComputersMenu)
		bComputersMenu = InterfaceManager->IsActive(Menu::kMenuType_Hacking) && (bHasRTM ? (TheGameMenuManager->IsLiveMenu(Menu::kMenuType_Hacking, false, false) == GameMenuManager::MENU_PAUSED) : true);
	bool bLockpickMenu = LockPickMenu::GetSingleton() && (bHasRTM ? (TheGameMenuManager->IsLiveMenu(Menu::kMenuType_LockPick, false, false) == GameMenuManager::MENU_PAUSED) : true);

	GameState.OverlayIsOn = bComputersMenu || bLockpickMenu ||
		InterfaceManager->IsActive(Menu::kMenuType_Surgery) ||
		InterfaceManager->IsActive(Menu::kMenuType_SlotMachine) ||
		InterfaceManager->IsActive(Menu::kMenuType_Blackjack) ||
		InterfaceManager->IsActive(Menu::kMenuType_Roulette) ||
		InterfaceManager->IsActive(Menu::kMenuType_Caravan);
	GameState.isDialog = InterfaceManager->IsActive(Menu::MenuType::kMenuType_Dialog);
	GameState.isPersuasion = InterfaceManager->IsActive(Menu::MenuType::kMenuType_Persuasion);
	
	if (!currentCell) return; // if no cell is present, we skip update to avoid trying to access values that don't exist
	
	GameState.isExterior = !currentCell->IsInterior();// || Player->parentCell->flags0 & TESObjectCELL::kFlags0_BehaveLikeExterior; // < use exterior flag, broken for now
	GameState.isCellChanged = currentCell != PreviousCell;
	PreviousCell = currentCell;
	if (GameState.isCellChanged) TheSettingManager->SettingsChanged = true; // force update constants during cell transition

	GameState.isUnderwater = Tes->sky->GetIsUnderWater();
	// snow detection (WeatherClass, on by default): a snow precipitation model counts as snow and wins over the Rainy type; off or
	// Compat.OriginalBehaviour: the stock rule (type only)
	GameState.isRainy = WeatherClass::IsRainyType(currentWeather);
#ifdef NVR_DEV
	if (TheSettingManager->GetSettingI("Main.Develop.Main", "ForceRainy") != 0) GameState.isRainy = true; // dev build: rain effects without a rainy weather
#endif
	GameState.isSnow = WeatherClass::IsSnow(currentWeather);
#ifdef NVR_DEV
	if (TheSettingManager->GetSettingI("Main.Develop.Main", "ForceSnowy") != 0) { GameState.isSnow = true; GameState.isRainy = false; } // dev build: snow effects without a snow weather
#endif
	{
		// why, once per weather change (or a detection switch)
		static TESWeather* loggedWeather = nullptr;
		static int loggedRule = -1;
		const int rule = WeatherClass::DetectionOn() ? 1 : 0;
		if (currentWeather && (currentWeather != loggedWeather || rule != loggedRule)) {
			loggedWeather = currentWeather;
			loggedRule = rule;
			char model[260];
			WeatherClass::PrecipitationModel(currentWeather, model, sizeof(model));
			const char* name = currentWeather->GetEditorName();
			Logger::Log("Weather: %08X '%s' type %d: %s (%s; snow detection %s, precipitation model '%s')", currentWeather->refID, name ? name : "",
				(int)currentWeather->GetWeatherType(), GameState.isSnow ? "snow" : (GameState.isRainy ? "rainy" : "no snow or rain"),
				(GameState.isSnow && !WeatherClass::IsSnow(currentWeather)) ? "dev ForceSnowy" : WeatherClass::SnowReasonName(rule ? WeatherClass::SnowReason(currentWeather) : (GameState.isSnow ? 1 : 0)), rule ? "on" : "off (type only)", model);
		}
	}

	TimeGlobals* GameTimeGlobals = TimeGlobals::Get();
	float GameHour = fmod(GameTimeGlobals->GameHour->data, 24); // make sure the hours values are less than 24

	float SunriseStart = WorldSky->GetSunriseBegin();
	float SunriseEnd = WorldSky->GetSunriseEnd();
	float SunsetStart = WorldSky->GetSunsetBegin();
	float SunsetEnd = WorldSky->GetSunsetEnd();

	// calculating sun amount for shaders (currently not used by any shaders)
	float sunRise = step(SunriseStart, SunriseEnd, GameHour); // 0 at night to 1 after sunrise
	float sunSet = step(SunsetEnd, SunsetStart, GameHour);  // 1 before sunset to 0 at night
	GameState.isDayTime = sunRise * sunSet;

	ShaderConst.SunTiming.x = WorldSky->GetSunriseColorBegin();
	ShaderConst.SunTiming.y = SunriseEnd;
	ShaderConst.SunTiming.z = SunsetStart;
	ShaderConst.SunTiming.w = WorldSky->GetSunsetColorEnd();

	// fake sunset time tracking with more time given before sunrise/sunset
	float sunRiseLight = step(SunriseStart - 1.0f, SunriseEnd - 1.0f, GameHour); // 0 at night to 1 after sunrise
	float sunSetLight = step(SunsetEnd + 1.0f, SunsetStart + 1.0f, GameHour);  // 1 before sunset to 0 at night
	float newDayLight = sunRiseLight * sunSetLight;
	GameState.transitionCurve = smoothStep(0.0f, 1.0f, newDayLight); // a curve for day/night transitions that occurs mostly during second half of sunset

	GameState.isDayTimeChanged = (newDayLight != GameState.dayLight);  // allow effects to fire settings update during sunset/sunrise transitions
	GameState.dayLight = newDayLight;

	ShaderConst.GameTime.x = TimeGlobals::GetGameTime(); //time in milliseconds
	ShaderConst.GameTime.y = GameHour; //time in hours
	ShaderConst.GameTime.z = (float)TheFrameRateManager->Time;
	ShaderConst.GameTime.w = TheFrameRateManager->ElapsedTime; // frameTime in seconds

	ShaderConst.SunPosition = SunRoot->m_localTransform.pos.toD3DXVEC4();
	ShaderConst.SunPosition.w = 0.0f;
	D3DXVec4Normalize(&ShaderConst.SunPosition, &ShaderConst.SunPosition);
	ShaderConst.SunPosition.w = 1.0f;

	ShaderConst.SunDir = Tes->directionalLight->direction.toD3DXVEC4() * -1.0f;
	ShaderConst.SunDir.w = 0.0f;
	D3DXVec4Normalize(&ShaderConst.SunDir, &ShaderConst.SunDir);
	ShaderConst.SunDir.w = 1.0f;

	// during the day, track the sun mesh position instead of the lighting direction in exteriors
	if (GameState.isExterior && GameState.dayLight > 0.5)
		ShaderConst.SunDir = ShaderConst.SunPosition;
	else
		ShaderConst.SunPosition.z = -ShaderConst.SunPosition.z;


	// expose the light vector in view space for screen space lighting
	D3DXVec4Transform(&ShaderConst.ScreenSpaceLightDir, &ShaderConst.SunDir, &TheRenderManager->ViewProjMatrix);
	D3DXVec4Normalize(&ShaderConst.ScreenSpaceLightDir, &ShaderConst.ScreenSpaceLightDir);

	D3DXVec4Transform(&ShaderConst.ViewSpaceLightDir, &ShaderConst.SunDir, &TheRenderManager->ViewMatrix);
	D3DXVec4Normalize(&ShaderConst.ViewSpaceLightDir, &ShaderConst.ViewSpaceLightDir);

	ShaderConst.sunGlare = currentWeather ? (currentWeather->GetSunGlare() / 255.0f) : 0.5f;

	ShaderConst.SunAmount.y = GameState.isDayTime; // accurate 0 - 1 value based on weather transition times
	GameState.isDayTime = smoothStep(0, 1, GameState.dayLight); // smooth daytime progression -- more accurate to light changes
	ShaderConst.SunAmount.x = GameState.isDayTime;

	ShaderConst.sunColor.x = WorldSky->sunDirectional.r;
	ShaderConst.sunColor.y = WorldSky->sunDirectional.g;
	ShaderConst.sunColor.z = WorldSky->sunDirectional.b;
	ShaderConst.sunColor.w = ShaderConst.sunGlare;

	if (Shaders.Sky->useSunDiskColor) {
		// experimental color used for more sky tinting capabilities
		ShaderConst.sunDiskColor.x = WorldSky->SunColor.r;
		ShaderConst.sunDiskColor.y = WorldSky->SunColor.g;
		ShaderConst.sunDiskColor.z = WorldSky->SunColor.b;
		ShaderConst.sunDiskColor.w = 1.0;
	}
	else {
		ShaderConst.sunDiskColor = ShaderConst.sunColor; // override with the color of the lighting
	}

	// the weather-coloured sun disk always takes the weather's own Sun Color (the toggle is Constants.SunDiskTint.w)
	Shaders.Sky->Constants.SunDiskTint.x = WorldSky->SunColor.r;
	Shaders.Sky->Constants.SunDiskTint.y = WorldSky->SunColor.g;
	Shaders.Sky->Constants.SunDiskTint.z = WorldSky->SunColor.b;
	if (Shaders.Sky->sunDiskForce) {	// SunDiskForce: this colour in place of the weather's, for the disk only
		Shaders.Sky->Constants.SunDiskTint.x = Shaders.Sky->sunDiskForceColor.x;
		Shaders.Sky->Constants.SunDiskTint.y = Shaders.Sky->sunDiskForceColor.y;
		Shaders.Sky->Constants.SunDiskTint.z = Shaders.Sky->sunDiskForceColor.z;
	}

	ShaderConst.windSpeed = WorldSky->windSpeed;

	ShaderConst.fogColor.x = WorldSky->fogColor.r;
	ShaderConst.fogColor.y = WorldSky->fogColor.g;
	ShaderConst.fogColor.z = WorldSky->fogColor.b;
	ShaderConst.fogColor.w = 1.0f;

	ShaderConst.horizonColor.x = WorldSky->Horizon.r;
	ShaderConst.horizonColor.y = WorldSky->Horizon.g;
	ShaderConst.horizonColor.z = WorldSky->Horizon.b;
	ShaderConst.horizonColor.w = 1.0f;

	ShaderConst.sunAmbient.x = WorldSky->sunAmbient.r;
	ShaderConst.sunAmbient.y = WorldSky->sunAmbient.g;
	ShaderConst.sunAmbient.z = WorldSky->sunAmbient.b;
	ShaderConst.sunAmbient.w = 1.0f;

	ShaderConst.skyLowColor.x = WorldSky->SkyLower.r;
	ShaderConst.skyLowColor.y = WorldSky->SkyLower.g;
	ShaderConst.skyLowColor.z = WorldSky->SkyLower.b;
	ShaderConst.skyLowColor.w = 1.0f;

	ShaderConst.skyColor.x = WorldSky->skyUpper.r;
	ShaderConst.skyColor.y = WorldSky->skyUpper.g;
	ShaderConst.skyColor.z = WorldSky->skyUpper.b;
	ShaderConst.skyColor.w = 1.0f;

	// replicate vanilla behavior of enforcing max fog distance in interiors
	ShaderConst.fogData.y = WorldSky->fogFarPlane;
	if (!GameState.isExterior && (WorldSky->fogFarPlane < 0 || WorldSky->fogFarPlane > 163840)) {
		ShaderConst.fogData.y = 163840;
	}

	// for near plane, ensure that far > near
	ShaderConst.fogData.x = WorldSky->fogNearPlane;
	if (WorldSky->fogNearPlane < 0 || ShaderConst.fogData.y < WorldSky->fogNearPlane)
		ShaderConst.fogData.x = ShaderConst.fogData.y * 0.17;

	ShaderConst.fogData.z = ShaderConst.sunGlare;
	ShaderConst.fogData.w = WorldSky->fogPower;

	ShaderConst.fogDistance.x = ShaderConst.fogData.x;
	ShaderConst.fogDistance.y = ShaderConst.fogData.y;
	ShaderConst.fogDistance.z = 1.0f;
	ShaderConst.fogDistance.w = ShaderConst.sunGlare;

	timer.LogTime("ShaderManager::UpdateConstants for generic constants");

	if (TheSettingManager->SettingsChanged) {
		auto settingsTimer = TimeLogger();
		TheGameMenuManager->UpdateSettings();

		// update settings
		for (const auto [Name, effect] : EffectsNames) {
			(*effect)->UpdateSettings();
		}
		for (const auto [Name, shader] : ShaderNames) {
			(*shader)->UpdateSettings();
		}

		// sky settings are used in several shaders whether the shader is active or not
		ShaderConst.SunAmount.w = TheSettingManager->GetSettingF("Shaders.Sky.Main", "GlareStrength");
		SkyColors::UpdateSettings();	// preset-owned sky colours (applied in Sky::UpdateColors, next frame)
		StormAudio::UpdateSettings();
		timer.LogTime("ShaderManager::UpdateSettings for shaders & effects");
		const float updateMs = settingsTimer.LogTime("ShaderManager::UpdateSettings pass");	// Locations blend cost log
		TheSettingManager->UpdateCount++;
		TheSettingManager->UpdateMsTotal += updateMs;
		if (updateMs > TheSettingManager->UpdateMsMax) TheSettingManager->UpdateMsMax = updateMs;
	}

	Shaders.Water->UpdatePlanes();	// snow and puddles read them, with or without the water shaders

	// update Constants
	for (const auto [Name, shader] : ShaderNames) {
		if ((*shader)->Enabled) (*shader)->UpdateConstants();
	}
	timer.LogTime("ShaderManager::UpdateConstants for shaders");

	// Surface wetness and lighting use the rain fade even when drop rendering is disabled.
	if (Effects.Rain->Enabled || Effects.WetWorld->Enabled || Effects.Specular->Enabled || Effects.VolumetricLight->Enabled) {
		Effects.Rain->UpdateWeatherState();
		if (Effects.Rain->Enabled && Effects.Rain->Effect && Effects.Rain->ShouldRender())
			orthoRequired = true;
	}

	for (const auto [Name, effect] : EffectsNames) {
		if ((*effect)->Enabled) {
			(*effect)->UpdateConstants();
			(*effect)->constantUpdateTime = timer.LogTime((*effect)->Name);
		}
		else {
			(*effect)->constantUpdateTime = 0;
		}
	}

	// HorizonClouds in charge: VolumetricClouds draws nothing and the game's cloud layers hide for it (CloudCommon.h)
	CloudCommon::HorizonActive = Effects.HorizonClouds->Enabled && Effects.HorizonClouds->Effect;

	// Underwater effect uses constants from the water shader
	if (Effects.Underwater->Enabled && !Shaders.Water->Enabled) Shaders.Water->UpdateConstants();
	if (!Effects.ShadowsExteriors->Enabled && Effects.ShadowsInteriors->Enabled) Effects.ShadowsExteriors->UpdateConstants(); // Interior and exterior shadows share settings

	StormAudio::Update();	// after the effects: it reads the sandstorm's strength and gusts

	TheSettingManager->SettingsChanged = false;
	timer.LogTime("ShaderManager::UpdateConstants");
}


float ShaderManager::GetTransitionValue(float Day, float Night, float Interior) {
	if (GameState.isExterior) {
		return std::lerp(Night, Day, GameState.transitionCurve);
	}
	else {
		return Interior;
	}
}


ShaderCollection* ShaderManager::GetShaderCollection(const char* Name) {
	return MatchShaderCollection(Shaders, Name);
}

// The rule that picks a game shader's collection, on any set of collections (CompileSplash runs it on its own
// temporary set while effects load, before the real ones exist).
ShaderCollection* ShaderManager::MatchShaderCollection(const ShadersStruct& s, const char* Name) {

	if (!memcmp(Name, "WATER", 5)) return s.Water;
	if (!memcmp(Name, "GRASS", 5)) {	// grass lighting: pixel shaders only, and only when it was on at load
		if (s.GrassLighting && s.GrassLighting->Enabled && s.GrassLighting->GetTemplate(Name).Name != NULL) return s.GrassLighting;
		return s.Grass;
	}
	if (!memcmp(Name, "ISHDR", 5) || !memcmp(Name, "HDR", 3)) return s.Tonemapping; // tonemapping shaders have different names between New vegas and Oblivion
	if (!memcmp(Name, "PAR", 3)) return s.POM;
	// skin: replaced only when it was on at load (off loads no replacement; turning it on needs a restart)
	if (!memcmp(Name, "SKIN", 4)) return s.Skin && s.Skin->Enabled ? s.Skin : NULL;
	if (!memcmp(Name, "SKY", 3)) return s.Sky;
	if (strstr(BloodShaders, Name)) return s.Blood;

	if (s.PBR && s.PBR->GetTemplate(Name).Name != NULL) return s.PBR;	// null before the collections are registered
	if (s.Terrain && s.Terrain->GetTemplate(Name).Name != NULL) return s.Terrain;

	return NULL;
}

/*
* Reload all effects.
*/
void ShaderManager::ReloadEffects() {
	for (const auto [Name, effect] : EffectsNames) {
		(*effect)->DisposeEffect();
		(*effect)->LoadEffect();
	}
}

/*
* Load generic Vertex Shaders as well as the ones for interiors and exteriors if the exist. 
* Returns false if generic one isn't found (as other ones are optional)
*/
bool ShaderManager::LoadShader(NiD3DVertexShader* Shader) {
	
	NiD3DVertexShaderEx* VertexShader = (NiD3DVertexShaderEx*)Shader;
	ShaderCollection* Collection = GetShaderCollection(VertexShader->Name);

	if (!Collection) {
		VertexShader->ShaderProg[ShaderRecordType::Default] = NULL;
		VertexShader->ShaderProg[ShaderRecordType::Exterior] = NULL;
		VertexShader->ShaderProg[ShaderRecordType::Interior] = NULL;
		VertexShader->Enabled = false;
#ifdef NVR_DEV
		ShaderCov::Created(VertexShader, VertexShader->Name, true, nullptr, false, nullptr, false, false, false);
#endif
		return false;
	}
	
	bool enabled = Collection->Enabled;

	ShaderTemplate Template = Collection->GetTemplate(VertexShader->Name);

	// Load generic, interior and exterior shaders
	VertexShader->ShaderProg[ShaderRecordType::Default]  = (ShaderRecordVertex*)ShaderRecord::LoadShader(VertexShader->Name, NULL, Template);
	VertexShader->ShaderProg[ShaderRecordType::Exterior] = (ShaderRecordVertex*)ShaderRecord::LoadShader(VertexShader->Name, "Exteriors\\", Template);
	VertexShader->ShaderProg[ShaderRecordType::Interior] = (ShaderRecordVertex*)ShaderRecord::LoadShader(VertexShader->Name, "Interiors\\", Template);
	VertexShader->Enabled = enabled;
#ifdef NVR_DEV
	ShaderCov::Created(VertexShader, VertexShader->Name, true, Collection->Name, enabled, Template.Name,
		VertexShader->ShaderProg[ShaderRecordType::Default] != nullptr, VertexShader->ShaderProg[ShaderRecordType::Exterior] != nullptr, VertexShader->ShaderProg[ShaderRecordType::Interior] != nullptr);
#endif

	if (VertexShader->ShaderProg[ShaderRecordType::Default] != nullptr || VertexShader->ShaderProg[ShaderRecordType::Exterior] != nullptr || VertexShader->ShaderProg[ShaderRecordType::Interior] != nullptr) {
		Collection->VertexShaderList.push_back(VertexShader);
		Logger::Log("Loaded %s Vertex Shader %s", Collection->Name, VertexShader->Name);
	}

	return enabled;
}


/*
* Load generic Pixel Shaders as well as the ones for interiors and exteriors if the exist. 
* Returns false if generic one isn't found (as other ones are optional)
*/
bool ShaderManager::LoadShader(NiD3DPixelShader* Shader) {

	NiD3DPixelShaderEx* PixelShader = (NiD3DPixelShaderEx*)Shader;
	ShaderCollection* Collection = GetShaderCollection(PixelShader->Name);

	if (!Collection) {
		PixelShader->ShaderProg[ShaderRecordType::Default] = NULL;
		PixelShader->ShaderProg[ShaderRecordType::Exterior] = NULL;
		PixelShader->ShaderProg[ShaderRecordType::Interior] = NULL;
		PixelShader->Enabled = false;
#ifdef NVR_DEV
		ShaderCov::Created(PixelShader, PixelShader->Name, false, nullptr, false, nullptr, false, false, false);
#endif
		return false;
	}

	bool enabled = Collection->Enabled;

	ShaderTemplate Template = Collection->GetTemplate(PixelShader->Name);

	PixelShader->ShaderProg[ShaderRecordType::Default]  = (ShaderRecordPixel*)ShaderRecord::LoadShader(PixelShader->Name, NULL, Template);
	PixelShader->ShaderProg[ShaderRecordType::Exterior] = (ShaderRecordPixel*)ShaderRecord::LoadShader(PixelShader->Name, "Exteriors\\", Template);
	PixelShader->ShaderProg[ShaderRecordType::Interior] = (ShaderRecordPixel*)ShaderRecord::LoadShader(PixelShader->Name, "Interiors\\", Template);
	PixelShader->Enabled = enabled;
#ifdef NVR_DEV
	ShaderCov::Created(PixelShader, PixelShader->Name, false, Collection->Name, enabled, Template.Name,
		PixelShader->ShaderProg[ShaderRecordType::Default] != nullptr, PixelShader->ShaderProg[ShaderRecordType::Exterior] != nullptr, PixelShader->ShaderProg[ShaderRecordType::Interior] != nullptr);
#endif

	if (PixelShader->ShaderProg[ShaderRecordType::Default] != nullptr || PixelShader->ShaderProg[ShaderRecordType::Exterior] != nullptr || PixelShader->ShaderProg[ShaderRecordType::Interior] != nullptr) {
		Collection->PixelShaderList.push_back(PixelShader);
		Logger::Log("Loaded %s Pixel Shader %s", Collection->Name, PixelShader->Name);
	}

	return enabled;
}


void ShaderManager::GetNearbyLights(ShadowSceneLight* ShadowLightsList[], NiPointLight* LightsList[], NiSpotLight* SpotLightList[]) {
	D3DXVECTOR4 PlayerPosition = Player->pos.toD3DXVEC4();
	//Logger::Log(" ==== Getting lights ====");
	auto timer = TimeLogger();

	// create a map of all nearby valid lights and sort them per distance to player
	// key = tier (PortalLights, 0 when off) in the high bits, distance * 10000 below
	std::map<long long, ShadowSceneLight*> SceneLights;
	NiTList<ShadowSceneLight>::Entry* Entry = SceneNode->lights.start;

	ShadowsExteriorEffect::InteriorsStruct* Settings = &Effects.ShadowsExteriors->Settings.Interiors;
	ShadowsExteriorEffect::ShadowStruct* ShadowsConstants = &Effects.ShadowsExteriors->Constants;

	// Interiors with a room/portal graph: rank lights by what the camera can see first (PortalLights.h), live setting
	const bool UsePortals = !GameState.isExterior && TheSettingManager->SettingsMain.Main.PortalLightPriority &&
		PortalLights::BeginFrame(SceneNode, Player->parentCell, Player->parentCell ? Player->parentCell->GetEditorName() : nullptr, TheRenderManager->CameraPosition);
	const bool CullUnshadowed = UsePortals && TheSettingManager->SettingsMain.Main.PortalCullUnshadowed;

	// Creating list of lights in order of distance to the player
	while (Entry) {
		NiPointLight* Light = Entry->data->sourceLight;
		D3DXVECTOR4 LightPosition = Light->m_worldTransform.pos.toD3DXVEC4();

		bool lightCulled = Light->m_flags & NiAVObject::NiFlags::APP_CULLED;
		bool lightOn = (Light->Diff.r + Light->Diff.g + Light->Diff.b) * Light->Dimmer > 5.0 / 255.0; // Check for low values in case of human error
		if (lightCulled || !lightOn) {
			Entry = Entry->next;
			continue;
		}

		D3DXVECTOR4 LightVector = LightPosition - PlayerPosition;
		D3DXVec4Normalize(&LightVector, &LightVector);
		bool inFront = D3DXVec4Dot(&LightVector, &TheRenderManager->CameraForward) > 0;
		float Distance = Light->GetDistance(&Player->pos);
		float radius = Light->Spec.r * Settings->LightRadiusMult;

		// select lights that will be tracked by removing culled lights and lights behind the player further away than their radius
		// TODO: handle using frustum check
		float drawDistance = 8000;//TheShaderManager->GameState.isExterior ? TheSettingManager->SettingsShadows.Exteriors.ShadowMapRadius[TheShadowManager->ShadowMapTypeEnum::MapLod] : TheSettingManager->SettingsShadows.Interiors.DrawDistance;
		if ((inFront || Distance < radius) && (Distance + radius) < drawDistance) {
			int Tier = 0;
			if (UsePortals) Tier = PortalLights::TierOf(Entry->data, LightPosition.x, LightPosition.y, LightPosition.z, radius);
			if (!(Tier == 2 && CullUnshadowed))
				SceneLights[((long long)Tier << 32) | (UInt32)(int)(Distance * 10000)] = Entry->data; // multiplying distance (used as key) before conversion to avoid overwriting in case of similar values
		}

		Entry = Entry->next;
	}

	// save only the n first lights (based on #define TrackedLightsMax)
	memset(&TheShaderManager->LightPosition, 0, TrackedLightsMax * sizeof(D3DXVECTOR4)); // clear previous lights from array
	//memset(&ShadowsConstants->ShadowLightPosition, 0, ShadowCubeMapsMax * sizeof(D3DXVECTOR4)); // clear previous lights from array
	memset(&TheShaderManager->LightColor, 0, (TrackedLightsMax + ShadowCubeMapsMax) * sizeof(D3DXVECTOR4)); // clear previous lights from array

	// get the data for all tracked lights
	int ShadowIndex = 0;
	int LightIndex = 0;
	TheShadowManager->PointLightsNum = 0;

#if defined(OBLIVION)
	bool TorchOnBeltEnabled = TheSettingManager->SettingsMain.EquipmentMode.Enabled && TheSettingManager->SettingsMain.EquipmentMode.TorchKey != 255;
#endif

	D3DXVECTOR4 Empty = D3DXVECTOR4(0, 0, 0, 0);

	// TEMP : get data for spotlights. Right now, is done manually since spotlights aren't implemented in the engine
	TheShaderManager->Effects.Flashlight->UpdateConstants();
	if (TheShaderManager->Effects.Flashlight->Enabled && TheShaderManager->Effects.Flashlight->spotLightActive) {
		SpotLightList[0] = TheShaderManager->Effects.Flashlight->SpotLight;
	}
	else {
		SpotLightList[0] = nullptr;
	}

	//Setting constants
	if (SpotLightList[0] != nullptr) {
		TheShaderManager->SpotLightPosition[0] = SpotLightList[0]->m_worldTransform.pos.toD3DXVEC4();
		TheShaderManager->SpotLightPosition[0].w = SpotLightList[0]->Spec.r; // radius
		TheShaderManager->SpotLightDirection[0] = D3DXVECTOR4(
			SpotLightList[0]->m_worldTransform.rot.data[0][0],
			SpotLightList[0]->m_worldTransform.rot.data[1][0], 
			SpotLightList[0]->m_worldTransform.rot.data[2][0], 
			SpotLightList[0]->OuterSpotAngle); // outside angle of the light cone
		TheShaderManager->SpotLightColor[0] = D3DXVECTOR4(SpotLightList[0]->Diff.r, SpotLightList[0]->Diff.g, SpotLightList[0]->Diff.b, SpotLightList[0]->Dimmer);
	}
	else {
		TheShaderManager->SpotLightPosition[0] = Empty;
		TheShaderManager->SpotLightDirection[0] = Empty;
		TheShaderManager->SpotLightColor[0] = Empty;
	}

	std::map<long long, ShadowSceneLight*>::iterator v = SceneLights.begin();
	for (int i = 0; i < TrackedLightsMax + ShadowCubeMapsMax; i++) {
		// set null values if we reached the end of lights in the scene and current index is lower than max amount
		if (v == SceneLights.end()) {
			if (ShadowIndex < ShadowCubeMapsMax) {
				//Logger::Log("clearing shadow casting light at index %i", ShadowIndex);
				ShadowLightsList[ShadowIndex] = NULL;
				ShadowsConstants->ShadowLightPosition[ShadowIndex] = Empty;
				LightColor[ShadowIndex] = Empty;
				ShadowIndex++;
			}
			if (LightIndex < TrackedLightsMax) {
				//Logger::Log("clearing light at index %i", LightIndex);
				LightsList[LightIndex] = NULL;
				LightPosition[LightIndex] = Empty;
				LightColor[ShadowCubeMapsMax + LightIndex] = Empty;
				LightIndex++;
			}

			continue;
		}

		NiPointLight* Light = v->second->sourceLight;
		if (!Light) {
			v++;
			continue;
		}

		if (Light->EffectType == NiDynamicEffect::EffectTypes::POINT_LIGHT) {
			// determin if light is a shadow caster
			//bool CastShadow = Settings->UseCastShadowFlag ? Light->CastShadows : true; // Flag is broken by JIP
			bool CastShadow = true;

#if defined(OBLIVION)
			// Oblivion exception for carried torch lights 
			if (TorchOnBeltEnabled && Light->CanCarry == 2) {
				HighProcessEx* Process = (HighProcessEx*)Player->process;
				if (Process->OnBeltState == HighProcessEx::State::In) CastShadow = false;
		}
#endif
			float radius = Light->Spec.r * Settings->LightRadiusMult;
			D3DXVECTOR4 LightPos = Light->m_worldTransform.pos.toD3DXVEC4();
			LightPos.w = radius;

			if (v->first >> 32 == 2) CastShadow = false;	// PortalLights tier 2 (behind walls): no shadow slot
			if (CastShadow && ShadowIndex < ShadowCubeMapsMax && radius > 10) {
				// add found light to list of lights that cast shadows
				ShadowLightsList[ShadowIndex] = v->second;
				ShadowsConstants->ShadowLightPosition[ShadowIndex] = LightPos;
				LightColor[ShadowIndex] = D3DXVECTOR4(Light->Diff.r, Light->Diff.g, Light->Diff.b, Light->Dimmer);

				ShadowIndex++;
				TheShadowManager->PointLightsNum++; // Constant to track number of shadow casting lights are present
			}
			else if (LightIndex < TrackedLightsMax) {
				LightsList[LightIndex] = Light;
				LightPosition[LightIndex] = LightPos;
				LightColor[ShadowCubeMapsMax + LightIndex] = D3DXVECTOR4(Light->Diff.r, Light->Diff.g, Light->Diff.b, Light->Dimmer);
				LightIndex++;
			};
		}
		else if (Light->EffectType == NiDynamicEffect::EffectTypes::SPOT_LIGHT) {
			// Here will go the collecting of the spotlights and setting of constants
		}
		v++;
	}

	// valid light counts for WetWorld's light loop (lights are packed from index 0; the tails are zeroed)
	{
		int shadowCount = 0, plainCount = 0;
		for (int n = 0; n < ShadowCubeMapsMax; n++) if (ShadowsConstants->ShadowLightPosition[n].w > 0.0f) shadowCount = n + 1;
		for (int n = 0; n < TrackedLightsMax; n++) if (LightPosition[n].w > 0.0f) plainCount = n + 1;
		Effects.WetWorld->Constants.Lights = D3DXVECTOR4((float)shadowCount, (float)plainCount, 0.0f, 0.0f);
	}

	if (UsePortals) PortalLights::EndFrame(TheShadowManager->PointLightsNum);
	timer.LogTime("ShaderManager::GetNearbyLights");
}


bool ShaderManager::ShouldRenderShadowMaps() {
	if (Effects.Flashlight->WantsProjectedShadow()) return true;
	if (GameState.isExterior)
		return orthoRequired || (
			Effects.ShadowsExteriors->Settings.Exteriors.Enabled &&
			Effects.ShadowsExteriors->Enabled);
	else
		return Effects.ShadowsInteriors->Enabled;
}

/*
* Renders a given effect to an arbitrary render target
*/
void ShaderManager::RenderEffectToRT(IDirect3DSurface9* RenderTarget, EffectRecord* Effect, bool clearRenderTarget, UINT techniqueIndex) {
	IDirect3DDevice9* Device = TheRenderManager->device;
	Device->SetRenderTarget(0, RenderTarget);
	Effect->Render(Device, RenderTarget, RenderTarget, techniqueIndex, clearRenderTarget, RenderTarget);
};


// PBR debug views 1-4 (roughness, F0, metallic, normal) are material values, not light: the screen passes that shade or
// relight the frame (point/sun shadows, AO, ambient light, fog, exposure, grading) made them change with the camera.
static bool PBRMaterialDebugView() {
	PBRShaders* pbr = TheShaderManager->Shaders.PBR;
	return pbr && pbr->Enabled && pbr->Settings.DebugView >= 1 && pbr->Settings.DebugView <= 4;
}

void ShaderManager::RenderEffectsPreTonemapping(IDirect3DSurface9* RenderTarget) {
	if (!TheSettingManager->SettingsMain.Main.RenderEffects) return; // Main toggle
	if (!Player->parentCell) return;
	if (GameState.OverlayIsOn && TESMain::IsMenuBackgroundReady()) return; // disable all effects during terminal/lockpicking sequences

	auto timer = TimeLogger();

	IDirect3DDevice9* Device = TheRenderManager->device;
	IDirect3DSurface9* SourceSurface = TheTextureManager->SourceSurface;
	IDirect3DSurface9* RenderedSurface = TheTextureManager->RenderedSurface;

	// prepare device for effects
	Device->SetStreamSource(0, FrameVertex, 0, sizeof(FrameVS));
	Device->SetFVF(FrameFVF);

	// render post process normals for use by shaders
	RenderEffectToRT(Effects.CombineDepth->Textures.CombinedDepthSurface, Effects.CombineDepth, false);
	Effects.Normals->RenderNormals(Device, RenderTarget);

	if (PBRMaterialDebugView()) {
		Device->SetRenderTarget(0, RenderTarget);
		return;
	}

	// render a shadow pass for point lights
	if ((GameState.isExterior && Effects.ShadowsExteriors->Enabled) || (!GameState.isExterior && Effects.ShadowsInteriors->Enabled)) {
		TheShadowManager->CheckCubeFaceVisibilityCamera();
		IDirect3DSurface9* pointShadowSurface = Effects.ShadowsExteriors->Textures.ShadowPassSurface;
		const bool morePointLights = Effects.ShadowsExteriors->Settings.Interiors.LightPoints > 6;
		D3DXHANDLE mergedTechnique = morePointLights && TheSettingManager->SettingsMain.Main.MergedPointShadows && Effects.PointShadows->Effect ?
			Effects.PointShadows->Effect->GetTechniqueByName("MergedPointShadows") : NULL;
		const bool mergedPointShadows = mergedTechnique && mergedTechnique == Effects.PointShadows->Effect->GetTechnique(1);
		RenderEffectToRT(pointShadowSurface, Effects.PointShadows, true, mergedPointShadows ? 1 : 0);
		if (morePointLights && !mergedPointShadows) RenderEffectToRT(pointShadowSurface, Effects.PointShadows2, false);
		if (GameState.isExterior) {
			Effects.VolumetricClouds->RenderShadowMap(Device);	// the clouds' shadow, read by SunShadows
			Effects.HorizonClouds->RenderShadowMap(Device);	// the same map from HorizonClouds' clouds, when it is the renderer
			// contact shadows under TAA need no blur. It also smooths the point light term (g), so keep it while lamps cast shadows.
			Effects.SunShadows->NoBlur = Effects.ShadowsExteriors->ContactTemporal && !Effects.ShadowsExteriors->Constants.ShadowFade.z;
			const int compute = Effects.SunShadows->DispatchContact(Device) ? 2 : 0;	// techniques 2/3 read the compute mask
			const bool blur = !Effects.SunShadows->NoBlur && Effects.SunShadows->PrepareBlur();	// techniques 4/5 blur in compute
			if (!blur) Effects.SunShadows->ComputeBlur = false;
			RenderEffectToRT(Effects.ShadowsExteriors->Textures.ShadowPassSurface, Effects.SunShadows, false,
				blur ? 4 + compute / 2 : compute + (Effects.SunShadows->NoBlur ? 1 : 0));
#ifdef NVR_DEV
			Effects.ShadowsExteriors->ForwardReadback(Device);	// forward sun shadows: mark vs depth (log every 300 frames)
#endif
		}
	}

	Device->SetRenderTarget(0, RenderTarget);

	struct ChainGuard { ~ChainGuard() { TheShaderManager->Chain.End(); } } chainGuard;
	if (!Chain.Begin(RenderTarget))
		Device->StretchRect(RenderTarget, NULL, RenderedSurface, NULL, D3DTEXF_NONE);

	// physical sky table (read by SKY.pso in the next scene render)
	if (Effects.SkyView && Effects.SkyView->ShouldRender()) Effects.SkyView->RenderTable(Device, RenderTarget);

	// the night skies go in under the clouds: their composite covers them
	Effects.FantasySky->RenderSky(Device, RenderTarget, TheTextureManager->RenderedSurface, SourceSurface);
	Effects.Aurora->RenderSky(Device, RenderTarget, TheTextureManager->RenderedSurface, SourceSurface);
	Effects.Aurora->RenderDome(Device, RenderTarget);	// both, for the water's reflection

	// volumetric clouds first, so shadows, AO and fog apply on top (march and temporal into their own targets, then the composite)
	Effects.VolumetricClouds->RenderClouds(Device, RenderTarget, TheTextureManager->RenderedSurface, SourceSurface);
	Effects.HorizonClouds->RenderClouds(Device, RenderTarget, TheTextureManager->RenderedSurface, SourceSurface);

	auto wouldRender = [](EffectRecord* effect) { return effect && effect->Enabled && effect->Effect && effect->ShouldRender(); };
	AmbientOcclusionEffect* AO = Effects.AmbientOcclusion;
	VolumetricFogEffect* Fog = Effects.VolumetricFog;
	const bool shadowApplies = GameState.isExterior && wouldRender(Effects.ShadowsExteriors);
	const bool aoApplies = wouldRender(AO);
	const bool otherBetween = wouldRender(Effects.SnowAccumulation) || wouldRender(Effects.MaterialFootprints) ||
		wouldRender(Effects.Flashlight) || wouldRender(Effects.Specular) || wouldRender(Effects.Underwater);
	const bool wetBetween = wouldRender(Effects.WetWorld);
	// WetWorld only darkens (a multiply) and adds specular already masked by its own shadow term, so it can run before the fused
	// shadow/AO/fog composite (KeepComposite, default on). Off = old path: WetWorld forces the separate shadow/AO passes.
	const bool effectsBetween = otherBetween || (wetBetween && !Effects.WetWorld->keepComposite);
	bool composite = (shadowApplies || aoApplies) && !effectsBetween && Fog->CanComposite() && (!aoApplies || AO->CanDedicate());
	if (wetBetween && !Effects.WetWorld->keepComposite && !otherBetween && (shadowApplies || aoApplies) && Fog->CanComposite() && (!aoApplies || AO->CanDedicate())) {
		// Phase 0 measurement: frames where only WetWorld stopped the fused shadow/AO/fog composite
		GpuProfiler::AddCount("WetWorld broke composite", 1);
	}
	AO->deferredReady = false;

	if (GameState.isExterior) {
		if (!(composite && shadowApplies))
			Effects.ShadowsExteriors->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	}
	else
		Effects.ShadowsInteriors->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, true, SourceSurface);

	Effects.BloodStains->UpdateMap(Device, RenderTarget);	// the snow overlay and WetWorld read it
	Effects.MaterialFootprints->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	Effects.SnowAccumulation->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	AO->deferCombine = composite && aoApplies;
	AO->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	AO->deferCombine = false;
	if (composite && aoApplies && !AO->deferredReady) {
		composite = false;
		if (shadowApplies)
			Effects.ShadowsExteriors->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
		AO->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	}

	// ambient light replaces the ambient occlusion while it is on (AmbientOcclusionEffect::ShouldRender checks it)
	Effects.AmbientLight->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	Effects.WetWorld->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	Effects.Flashlight->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, Effects.Flashlight->CurrentTechnique(), true, SourceSurface);
	Effects.Specular->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, Effects.Specular->PrepareBlur() ? 1 : 0, false, SourceSurface);	// technique 1 blurs in compute
	Effects.Underwater->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	// mesh seams, on the lit picture and before the fog and anti-aliasing
	Effects.MeshBlend->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	Fog->compositeShadow = composite && shadowApplies;
	Fog->compositeAO = composite && AO->deferredReady;
	Fog->compositeAOTexture = AO->ResultTexture();
	Fog->compositeApplied = false;
	Fog->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	const bool compositeApplied = Fog->compositeApplied;
	Fog->compositeShadow = Fog->compositeAO = Fog->compositeApplied = false;
	if (composite && !compositeApplied) {
		if (shadowApplies)
			Effects.ShadowsExteriors->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
		if (AO->deferredReady) {
			AO->combineOnly = true;
			AO->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
			AO->combineOnly = false;
		}
		Fog->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	}
	AO->deferredReady = false;

	// volumetric light (sun shafts shaded by the sun shadow maps), after the fog so the shafts sit in it
	if (wouldRender(Effects.VolumetricLight)) {
		Effects.VolumetricLight->RenderBuffers(Device);
		Device->SetRenderTarget(0, RenderTarget);
		Effects.VolumetricLight->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	}

	// keep this lit picture (shadows, occlusion, fog, light shafts) for next frame's wet reflections and bounced light
	const bool wetHistory = wouldRender(Effects.WetWorld) && Effects.WetWorld->LitReflections();
	if (wetHistory || (wouldRender(Effects.AmbientLight) && Effects.AmbientLight->giStrength > 0.0f && Effects.AmbientLight->Constants.Data2.w < 0.5f))
		History.Capture(Device, TheTextureManager->RenderedSurface, wetHistory ? Effects.CombineDepth->Textures.CombinedDepthSurface : nullptr);

	// sandstorm (weather-driven dust), before the god rays
	if (wouldRender(Effects.Sandstorm))
		Effects.Sandstorm->RenderStorm(Device, RenderTarget, SourceSurface);

	// lightning (our own strikes: the bolt and the light it throws), over the finished scene, before the glow effects and the exposure
	Effects.Lightning->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	Effects.GodRays->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, true, SourceSurface);

	// calculate average luma for use by shaders (held while a lightning flash is bright: the eye does not adapt to a tenth of a second)
	if (avglumaRequired && !Effects.Lightning->FreezesExposure()) {
		Effects.AvgLuma->RenderMeter(Device, RenderTarget);
	}

	Effects.Exposure->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	Effects.Bloom->RenderBloomBuffer(RenderTarget);

	Effects.Lens->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	Effects.SunGlare->RenderGlare(Device, RenderTarget, TheTextureManager->RenderedSurface, SourceSurface);

	timer.LogTime("ShaderManager::RenderEffectsPreTonemapping");
}


/*
* Renders the effect that have been set to enabled.
*/
void ShaderManager::RenderEffects(IDirect3DSurface9* RenderTarget) {
	if (!TheSettingManager->SettingsMain.Main.RenderEffects) return; // Main toggle
	if (!Player->parentCell) return;
	if (GameState.OverlayIsOn) return; // disable all effects during terminal/lockpicking sequences because they bleed through the overlay

	auto timer = TimeLogger();

	TheRenderManager->UpdateSceneCameraData();
	TheRenderManager->SetupSceneCamera();

	if (PBRMaterialDebugView()) {
		GpuProfiler::EndFrame(TheRenderManager->device);
		return;
	}

	IDirect3DDevice9* Device = TheRenderManager->device;
	NiDX9RenderState* RenderState = TheRenderManager->renderState;
	IDirect3DSurface9* SourceSurface = TheTextureManager->SourceSurface;
	IDirect3DSurface9* RenderedSurface = TheTextureManager->RenderedSurface;

	Device->SetStreamSource(0, FrameVertex, 0, sizeof(FrameVS));
	Device->SetFVF(FrameFVF);

	// prepare device for effects
	Device->SetRenderTarget(0, RenderTarget);

	struct ChainGuard { ~ChainGuard() { TheShaderManager->Chain.End(); } } chainGuard;

	Effects.MotionBlur->PrepareFrame();

	// P1: the last post effect that will draw this frame; with none, the frame copy and the chain's copy-in are skipped (nothing reads them)
	EffectRecord* last = nullptr;
	{
		EffectRecord* const order[] = {
			Effects.TAA, Effects.Rain, Effects.Snow, Effects.BloomLegacy, Effects.HeatHaze, Effects.Coloring, Effects.Lut, Effects.DepthOfField,
			Effects.MotionBlur, Effects.BloodLens, Effects.WaterLens, Effects.SnowLens, Effects.LowHF,
			Effects.SMAA, Effects.Sharpening, Effects.Cinema, Effects.ImageAdjust, Effects.SkyDither, Effects.Debug };
		for (EffectRecord* effect : order)
			if (effect && effect->Enabled && effect->Effect && effect->ShouldRender()) last = effect;
	}
	if (last) {
		if (!Chain.Begin(RenderTarget))
			Device->StretchRect(RenderTarget, NULL, RenderedSurface, NULL, D3DTEXF_NONE);
		Chain.SetFinalEffect(last);
	}

	// temporal anti-aliasing (p84 port, off by default): first, on the raw scene, before any colour effect
	Effects.TAA->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	Effects.Rain->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	Effects.Snow->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	//Effects.Linearization->Render(Device, RenderTarget, RenderedSurface, 0, false, SourceSurface);
	Effects.BloomLegacy->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	// heat haze (p84 port, off by default): ripples the distant ground before the colour effects
	Effects.HeatHaze->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	// screenspace coloring/blurring effects get rendered last
	Effects.Coloring->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	Effects.Lut->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);	// LUT grading right after Coloring
	Effects.DepthOfField->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	Effects.MotionBlur->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	// lens effects
	Effects.BloodLens->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	Effects.WaterLens->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
	// snow on the lens (flakes, drops, frost): its cell and frost updates into its own targets, then the composite
	Effects.SnowLens->RenderLens(Device, RenderTarget, TheTextureManager->RenderedSurface, SourceSurface);
	Effects.LowHF->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	Effects.SMAA->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	Effects.Sharpening->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	// cinema effect gets rendered very last because of vignetting/letterboxing
	Effects.Cinema->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	// final adjustments
	Effects.ImageAdjust->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	// sky dither (p84 port, off by default): last, so nothing re-quantises the noise
	Effects.SkyDither->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	// debug shader allows to display some of the buffers
	Effects.Debug->Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);

	timer.LogTime("ShaderManager::RenderEffects");
	GpuProfiler::EndFrame(Device);
}

EffectRecord* ShaderManager::GetEffectByName(const char* Name) {
	// effects
	EffectsList::iterator t = EffectsNames.find(Name);
	if (t == EffectsNames.end()) return nullptr;
	return *(t->second);
}


ShaderCollection* ShaderManager::GetShaderCollectionByName(const char* Name) {
	// shaders
	ShaderList::iterator t = ShaderNames.find(Name);
	if (t == ShaderNames.end()) return nullptr;
	return *(t->second);
}

/*
* Writes the settings corresponding to the shader/effect name, to switch it between enabled/disabled.*
* Also creates or deletes the corresponding Effect Record.
*/
void ShaderManager::SwitchShaderStatus(const char* Name) {
	CellProfiler::Scope profileSwitch(CellProfiler::Scope::Switch);
	IsMenuSwitch = true;

	// effects
	EffectRecord* effect = GetEffectByName(Name);
	if (effect) {
		bool setting = effect->SwitchEffect();
		TheSettingManager->SetMenuShaderEnabled(Name, setting);

		IsMenuSwitch = false;
		return;
	}

	// shaders
	ShaderCollection* shader = GetShaderCollectionByName(Name);
	if (shader) {
		bool setting = shader->SwitchShader();
		TheSettingManager->SetMenuShaderEnabled(Name, setting);

		IsMenuSwitch = false;
		return;
	}

	// a section with no effect or shader behind it in New Vegas (e.g. Oblivion's Blood): flip the setting so the switch still moves
	TheSettingManager->SetMenuShaderEnabled(Name, !TheSettingManager->GetMenuShaderEnabled(Name));
	IsMenuSwitch = false;
}

void ShaderManager::SetCustomConstant(const char* Name, D3DXVECTOR4 Value) {
	CustomConstants::iterator v = CustomConst.find(std::string(Name));
	if (v != CustomConst.end()) v->second = Value;
}


bool FrameChain::Owns(IDirect3DSurface9* renderTarget, IDirect3DSurface9* renderedSurface) {
	const bool owns = Active && renderTarget == GameTarget && renderedSurface == TheTextureManager->RenderedSurface;
	if (owns) ReclaimFinal();
	return owns;
}

void FrameChain::ReclaimFinal() {
	if (!FinalWritten) return;
	TheRenderManager->device->StretchRect(GameTarget, NULL, Surf[Current], NULL, D3DTEXF_NONE);
	FinalWritten = false;
	FinalEffect = nullptr;
}

void FrameChain::Publish() {
	TheTextureManager->RenderedTexture = Tex[Current];
	TheTextureManager->RenderedSurface = Surf[Current];
}

bool FrameChain::EnsureTexture(Pair& pair, int slot) {
	if (pair.Texture[slot]) return true;
	if (FAILED(TheRenderManager->device->CreateTexture(pair.Width, pair.Height, 1, D3DUSAGE_RENDERTARGET, pair.Format,
		D3DPOOL_DEFAULT, &pair.Texture[slot], NULL)) || FAILED(pair.Texture[slot]->GetSurfaceLevel(0, &pair.Surface[slot]))) {
		if (pair.Surface[slot]) { pair.Surface[slot]->Release(); pair.Surface[slot] = nullptr; }
		if (pair.Texture[slot]) { pair.Texture[slot]->Release(); pair.Texture[slot] = nullptr; }
		Logger::Log("[ERROR] Frame chain: could not create a %ux%u target (format %u); using copies.", pair.Width, pair.Height, pair.Format);
		return false;
	}
	return true;
}

bool FrameChain::Begin(IDirect3DSurface9* gameTarget) {
	if (Active) End();
	FinalEffect = nullptr;
	FinalWritten = false;
	if (!gameTarget || !TheSettingManager->SettingsMain.Main.FrameChain) return false;
	IDirect3DDevice9* Device = TheRenderManager->device;
	D3DSURFACE_DESC desc = {};
	if (FAILED(gameTarget->GetDesc(&desc)) || desc.MultiSampleType != D3DMULTISAMPLE_NONE) return false;

	int index = -1;
	for (int i = 0; i < 2 && index < 0; i++) {
		const Pair& pair = Pairs[i];
		if (pair.Format == desc.Format && pair.Width == desc.Width && pair.Height == desc.Height) index = i;
	}
	for (int i = 0; i < 2 && index < 0; i++) {
		if (Pairs[i].Format == D3DFMT_UNKNOWN) {
			Pairs[i].Format = desc.Format;
			Pairs[i].Width = desc.Width;
			Pairs[i].Height = desc.Height;
			index = i;
		}
	}
	if (index < 0) return false;
	Pair& pair = Pairs[index];

	IDirect3DTexture9* gameTexture = nullptr;
	const bool useGameTexture = TheSettingManager->SettingsMain.Main.ChainUsesGameTexture &&
		SUCCEEDED(gameTarget->GetContainer(IID_IDirect3DTexture9, (void**)&gameTexture)) && gameTexture &&
		gameTexture->GetLevelCount() == 1;
	if (useGameTexture) {
		if (!EnsureTexture(pair, 0)) { gameTexture->Release(); return false; }
		Tex[0] = gameTexture;	Surf[0] = gameTarget;
		Tex[1] = pair.Texture[0]; Surf[1] = pair.Surface[0];
		GameTexture = gameTexture;
	}
	else {
		if (gameTexture) { gameTexture->Release(); gameTexture = nullptr; }
		if (!EnsureTexture(pair, 0) || !EnsureTexture(pair, 1)) return false;
		if (FAILED(Device->StretchRect(gameTarget, NULL, pair.Surface[0], NULL, D3DTEXF_NONE))) return false;
		Tex[0] = pair.Texture[0]; Surf[0] = pair.Surface[0];
		Tex[1] = pair.Texture[1]; Surf[1] = pair.Surface[1];
	}

	static bool reported[2][2] = {};
	if (!reported[index][useGameTexture]) {
		Logger::Log("Frame chain: %ux%u format %u, %s.", desc.Width, desc.Height, desc.Format,
			useGameTexture ? "game target used as a chain buffer (no seed copy)" : "two NVR buffers (seed copy)");
		reported[index][useGameTexture] = true;
	}

	Current = 0;
	SavedTexture = TheTextureManager->RenderedTexture;
	SavedSurface = TheTextureManager->RenderedSurface;
	GameTarget = gameTarget;
	Active = true;
	Publish();
	return true;
}

void FrameChain::Commit() {
	if (!Active) return;
	Current ^= 1;
	Publish();
}

void FrameChain::Sync() {
	if (!Active) return;
	ReclaimFinal();
	IDirect3DDevice9* Device = TheRenderManager->device;
	if (Surf[Current] == GameTarget) {
		Device->StretchRect(GameTarget, NULL, Surf[Current ^ 1], NULL, D3DTEXF_NONE);
		Current ^= 1;
		Publish();
	}
	else
		Device->StretchRect(Surf[Current], NULL, GameTarget, NULL, D3DTEXF_NONE);
}

void FrameChain::End() {
	if (!Active) return;
	IDirect3DDevice9* Device = TheRenderManager->device;
	if (Surf[Current] != GameTarget && !FinalWritten)
		Device->StretchRect(Surf[Current], NULL, GameTarget, NULL, D3DTEXF_NONE);
	FinalEffect = nullptr;
	FinalWritten = false;
	Device->SetRenderTarget(0, GameTarget);
	TheTextureManager->RenderedTexture = SavedTexture;
	TheTextureManager->RenderedSurface = SavedSurface;
	if (GameTexture) { GameTexture->Release(); GameTexture = nullptr; }
	Tex[0] = Tex[1] = nullptr;
	Surf[0] = Surf[1] = nullptr;
	Active = false;
	GameTarget = nullptr;
}
