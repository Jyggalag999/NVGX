#include "ShadowsExterior.h"
#include <unordered_set>
#ifdef NVR_DEV
#include "../core/TestRunner.h"
// test command "fwdexclude <prefix> ...": no forward mark for pixel/vertex shaders whose name starts with a prefix
// (finds the shader family behind a wrong forward share); no prefix clears it. "lookup"/"mark" as the first word is kept
// for old test scripts: both now only drop the mark.
static std::vector<std::string> gFwdExclude;
static float gFwdView = 0.0f;	// test command "fwdview 1": the forward shaders show their sun share (red) and distance bands (green); 2: raw clip position
static bool FwdExcluded(const char* a, const char* b) {
	for (const std::string& p : gFwdExclude)
		if ((a && !strncmp(a, p.c_str(), p.size())) || (b && !strncmp(b, p.c_str(), p.size()))) return true;
	return false;
}
static struct FwdExcludeRegister { FwdExcludeRegister() {
	TestRunner::Register("fwdview", [](const std::vector<std::string>& a, std::string& m) { gFwdView = a.empty() ? 0.0f : (float)atof(a[0].c_str()); m = std::to_string(gFwdView); return true; });
	TestRunner::Register("fwdexclude", [](const std::vector<std::string>& a, std::string& m) { gFwdExclude = a; if (!a.empty() && (a[0] == "lookup" || a[0] == "mark")) gFwdExclude.erase(gFwdExclude.begin()); m = std::to_string(gFwdExclude.size()) + " prefix(es)"; return true; });
} } gFwdExcludeRegister;
#endif

void ShadowsExteriorEffect::UpdateConstants() {

	// Contact shadows under TAA: the noise moves every frame and TAA averages it, so the blur can be half as wide.
	TAAEffect* taa = TheShaderManager->Effects.TAA;
	const bool temporal = Constants.ContactData.x > 0.0f && taa && taa->Enabled && taa->Settings.Jitter && taa->ShouldRender();
	Constants.ContactData2.z = temporal ? (float)(taa->FrameIndex() % 8) : 0.0f;
	ContactTemporal = temporal;
	Constants.ScreenSpaceData.y = Settings.ScreenSpace.BlurRadius * (temporal ? 0.5f : 1.0f);

	Constants.ShadowFade.x = 0; // Fade 1.0 == no shadows
	ForwardEnabled = false;
	Constants.ForwardMark.x = 1.0f;
	if (TheShaderManager->GameState.isExterior) {
		Constants.ShadowFade.x = smoothStep(0.5f, 0.1f, abs(TheShaderManager->GameState.dayLight - 0.5f)); // fade shadows to 0 at sunrise/sunset.  

		TimeGlobals* GameTimeGlobals = TimeGlobals::Get();
		float DaysPassed = GameTimeGlobals->GameDaysPassed ? GameTimeGlobals->GameDaysPassed->data : 1.0f;

		if(TheShaderManager->GameState.isDayTime < 0.5f) {
			// at night time, fade based on moonphase
			// moonphase goes from 0 to 8
			float MoonPhase = (fmod(DaysPassed, 8 * Tes->sky->firstClimate->phaseLength & 0x3F)) / (Tes->sky->firstClimate->phaseLength & 0x3F);

			float PI = 3.1416f; // use cos curve to fade moon light shadows strength
			MoonPhase = std::lerp(-PI, PI, MoonPhase / 8) - PI / 4; // map moonphase to 1/2PI/2PI + 1/2

			// map MoonVisibility to MinNightDarkness/1 range
			float nightMinDarkness = 1 - Settings.Exteriors.NightMinDarkness;
			float MoonVisibility = std::lerp((float)0.0, nightMinDarkness, (float)(cos(MoonPhase) * 0.5 + 0.5));
			Constants.ShadowFade.x = std::lerp(MoonVisibility, (float)1.0, Constants.ShadowFade.x);
		}

		if (TheShaderManager->GameState.isDayTimeChanged) {
			// pass the enabled/disabled property of the pointlight shadows to the shadowfade constant
			bool usePointLights = (TheShaderManager->GameState.isDayTime > 0.5) ? Settings.Exteriors.UsePointShadowsDay: Settings.Exteriors.UsePointShadowsNight;
			Constants.ShadowFade.z = usePointLights;
		}
		Constants.ShadowFade.y = Settings.Exteriors.Enabled && Enabled;
		ForwardEnabled = Constants.ShadowFade.y && TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.Main", "ForwardShadows");
		Constants.ShadowFade.w = Constants.ShadowMapRadius.w; //furthest distance for point lights shadows

		// Update constants used by shadow shaders: x=quality, y=darkness
		Constants.Data.x = Settings.Exteriors.Quality;
		//if (Enabled) Constants.ShadowData->x = -1; // Disable the forward shadowing
		Constants.Data.y = Settings.Exteriors.Darkness;

		// Mode and format data. x=mode, y=bits per pixel
		Constants.FormatData.x = Settings.ShadowMaps.Mode;
		Constants.FormatData.y = Settings.ShadowMaps.FormatBits;
	}
	else {
		// pass the enabled/disabled property of the shadow maps to the shadowfade constant
		Constants.ShadowFade.y = TheShaderManager->Effects.ShadowsInteriors->Enabled;
		Constants.ShadowFade.z = 1; // z enables point lights
		Constants.ShadowFade.w = Settings.Interiors.DrawDistance; //furthest distance for point lights shadows

		// Update constants used by shadow shaders: x=quality, y=darkness
		Constants.Data.x = Settings.Interiors.Quality;
		//if (TheShaderManager->Effects.ShadowsInteriors->Enabled) Constants.Data.x = -1; // Disable the forward shadowing
		Constants.Data.y = Settings.Interiors.Darkness;
		Constants.Data.z = 1.0f / (float)Settings.Interiors.ShadowCubeMapSize;
	}
}

bool ShadowsExteriorEffect::UpdateSettingsFromQuality(int quality) {
	bool cascadeSettingsChanged = false;
	
	D3DFORMAT oldFormat = Settings.ShadowMaps.Format;
	int oldCascadeResolution = Settings.ShadowMaps.CascadeResolution;
	bool oldMSAA = Settings.ShadowMaps.MSAA;
	
	// Custom settings.
	if (quality < 0 || quality > 3) {
		Settings.ShadowMaps.Mode = std::clamp(TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "Mode"), 0, Modes-1);
		Settings.ShadowMaps.FormatBits = std::clamp(TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "Format"), 0, FormatBits-1);

		Settings.ShadowMaps.Distance = max(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ShadowMaps", "Distance"), 100.0f);
		Settings.ShadowMaps.CascadeLambda = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ShadowMaps", "CascadeLambda"), 0.0f, 1.0f);
		Settings.ShadowMaps.LimitFrequency = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "LimitFrequency");
		Settings.ShadowMaps.SpreadLod = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "SpreadLod");
		Settings.ShadowMaps.LodOnDemand = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "LodOnDemand");
		Settings.ShadowMaps.LodRedrawMove = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ShadowMaps", "LodRedrawMove"), 0.01f, 0.5f);
		Settings.ShadowMaps.LodRedrawSeconds = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ShadowMaps", "LodRedrawSeconds"), 1.0f, 120.0f);
		Settings.ShadowMaps.LodMovingSeconds = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ShadowMaps", "LodMovingSeconds"), 0.1f, 10.0f);

		Settings.ShadowMaps.CascadeResolution = (std::clamp(TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "CascadeResolution"), 0, 2) + 2) * 512;

		Settings.ShadowMaps.MSAA = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "MSAA");

		// Mipmaps and anisotropy are disabled due to deferred shadows - derivatives are messed up and causing artifacts.
		// https://aras-p.info/blog/2010/01/07/screenspace-vs-mip-mapping/
		/*bool oldMips = Settings.ShadowMaps.Mipmaps;
		Settings.ShadowMaps.Mipmaps = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "Mipmaps");

		if (oldMips != Settings.ShadowMaps.Mipmaps)
			cascadeSettingsChanged = true;

		Settings.ShadowMaps.Anisotropy = (std::clamp(TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "Anisotropy"), 0, 2)) * 8;*/

		Settings.ShadowMaps.Prefilter = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "Prefilter");

		for (int shadowType = 0; shadowType <= MapLod; shadowType++) {
			char sectionName[256] = "Shaders.ShadowsExteriors.Forms";
			switch (shadowType) {
			case MapNear:
				strcat(sectionName, "Near");
				break;
			case MapMiddle:
				strcat(sectionName, "Middle");
				break;
			case MapFar:
				strcat(sectionName, "Far");
				break;
			case MapLod:
				strcat(sectionName, "Lod");
				break;
			case MapOrtho:
				strcat(sectionName, "Ortho");
				break;
			}
			ShadowMapSettings* ShadowMap = &ShadowMaps[shadowType];

			ShadowMap->Forms.AlphaEnabled = TheSettingManager->GetSettingI(sectionName, "AlphaEnabled");
			ShadowMap->Forms.Activators = TheSettingManager->GetSettingI(sectionName, "Activators");
			ShadowMap->Forms.Actors = TheSettingManager->GetSettingI(sectionName, "Actors");
			ShadowMap->Forms.Apparatus = TheSettingManager->GetSettingI(sectionName, "Apparatus");
			ShadowMap->Forms.Books = TheSettingManager->GetSettingI(sectionName, "Books");
			ShadowMap->Forms.Containers = TheSettingManager->GetSettingI(sectionName, "Containers");
			ShadowMap->Forms.Doors = TheSettingManager->GetSettingI(sectionName, "Doors");
			ShadowMap->Forms.Furniture = TheSettingManager->GetSettingI(sectionName, "Furniture");
			ShadowMap->Forms.Misc = TheSettingManager->GetSettingI(sectionName, "Misc");
			ShadowMap->Forms.Statics = TheSettingManager->GetSettingI(sectionName, "Statics");
			ShadowMap->Forms.Terrain = TheSettingManager->GetSettingI(sectionName, "Terrain");
			ShadowMap->Forms.Trees = TheSettingManager->GetSettingI(sectionName, "Trees");
			ShadowMap->Forms.Lod = TheSettingManager->GetSettingI(sectionName, "Lod");
			ShadowMap->Forms.MinRadius = TheSettingManager->GetSettingF(sectionName, "MinRadius");
			ShadowMap->Forms.OrigMinRadius = TheSettingManager->GetSettingF(sectionName, "MinRadius");
		};
	}
	else {
		for (int shadowType = 0; shadowType <= MapLod; shadowType++) {
			char sectionName[256] = "Shaders.ShadowsExteriors.Forms";
			switch (shadowType) {
			case MapNear:
				strcat(sectionName, "Near");
				break;
			case MapMiddle:
				strcat(sectionName, "Middle");
				break;
			case MapFar:
				strcat(sectionName, "Far");
				break;
			case MapLod:
				strcat(sectionName, "Lod");
				break;
			case MapOrtho:
				strcat(sectionName, "Ortho");
				break;
			}
			ShadowMapSettings* ShadowMap = &ShadowMaps[shadowType];

			ShadowMap->Forms.AlphaEnabled = (shadowType == MapOrtho) ? 0 : 1;
			ShadowMap->Forms.Activators = (shadowType < MapLod) ? 1 : 0;
			ShadowMap->Forms.Actors = (shadowType < MapLod) ? 1 : 0;
			ShadowMap->Forms.Apparatus = 0;
			ShadowMap->Forms.Books = (shadowType < MapFar) ? 1 : 0;
			ShadowMap->Forms.Containers = (shadowType < MapLod) ? 1 : 0;
			ShadowMap->Forms.Doors = (shadowType == MapOrtho) ? 0 : 1;
			ShadowMap->Forms.Furniture = (shadowType < MapLod) ? 1 : 0;
			ShadowMap->Forms.Misc = 1;
			ShadowMap->Forms.Statics = 1;
			ShadowMap->Forms.Terrain = 1;
			ShadowMap->Forms.Trees = 1;
			ShadowMap->Forms.Lod = quality < 2 ? 0 : 1;
			ShadowMap->Forms.MinRadius = (MapFar <= shadowType && shadowType <= MapLod) ? 10.0f : 1.0f;
			ShadowMap->Forms.OrigMinRadius = (MapFar <= shadowType && shadowType <= MapLod) ? 10.0f : 1.0f;
		};

		Settings.ShadowMaps.CascadeLambda = 0.9f;
		Settings.ShadowMaps.LimitFrequency = 1;
		Settings.ShadowMaps.SpreadLod = 0;
		Settings.ShadowMaps.LodOnDemand = 0;
		Settings.ShadowMaps.LodRedrawMove = 0.05f;
		Settings.ShadowMaps.LodRedrawSeconds = 10.0f;
		Settings.ShadowMaps.LodMovingSeconds = 1.0f;
		Settings.ShadowMaps.MSAA = 1;
		Settings.ShadowMaps.Prefilter = 1;

		switch (quality) {
		case 0:
			Settings.ShadowMaps.Mode = 0;
			Settings.ShadowMaps.FormatBits = 0;
			Settings.ShadowMaps.Distance = 3000.0f;
			Settings.ShadowMaps.CascadeResolution = 1024;
			Settings.ShadowMaps.MSAA = 0;
			break;
		case 1:
			Settings.ShadowMaps.Mode = 0;
			Settings.ShadowMaps.FormatBits = 0;
			Settings.ShadowMaps.Distance = 4000.0f;
			Settings.ShadowMaps.CascadeResolution = 1024;
			break;
		case 2:
			Settings.ShadowMaps.Mode = 1;
			Settings.ShadowMaps.FormatBits = 1;
			Settings.ShadowMaps.Distance = 4500.0f;
			Settings.ShadowMaps.CascadeResolution = 2048;
			break;
		case 3:
			Settings.ShadowMaps.Mode = 2;
			Settings.ShadowMaps.FormatBits = 0;
			Settings.ShadowMaps.Distance = 6000.0f;
			Settings.ShadowMaps.CascadeResolution = 2048;
			break;
		}
	}
	
	Settings.ShadowMaps.Format = Formats[Settings.ShadowMaps.Mode][Settings.ShadowMaps.FormatBits];

	// Set clear color for clearing the cascades.
	float pos = exp(Settings.ShadowMaps.FormatBits ? 40.0f : 5.54f);
	float neg = -exp(-5.0f);

	for (int shadowType = 0; shadowType <= MapLod; shadowType++) {
		ShadowMapSettings* ShadowMap = &ShadowMaps[shadowType];
		ShadowMap->CustomClearRequired = false;

		switch (Settings.ShadowMaps.Mode) {
		case 0:
			ShadowMap->ClearColor = D3DXVECTOR4(1.0f, 1.0f, 0.0f, 1.0f);
			break;
		case 1:
			ShadowMap->ClearColor = D3DXVECTOR4(pos, neg, 0.0f, 1.0f);
			ShadowMap->CustomClearRequired = true;
			break;
		case 2:
			ShadowMap->ClearColor = D3DXVECTOR4(pos, neg, pos * pos, neg * neg);
			ShadowMap->CustomClearRequired = true;
			break;
		default:
			ShadowMap->ClearColor = D3DXVECTOR4(1.0f, 0.0f, 0.0f, 1.0f);
		}
	}
	ShadowMaps[MapOrtho].CustomClearRequired = false;

	if (oldFormat != Settings.ShadowMaps.Format)
		cascadeSettingsChanged = true;

	if (oldCascadeResolution != 0 && oldCascadeResolution != Settings.ShadowMaps.CascadeResolution)
		cascadeSettingsChanged = true;

	if (oldMSAA != Settings.ShadowMaps.MSAA)
		cascadeSettingsChanged = true;

	return cascadeSettingsChanged;
}

void ShadowsExteriorEffect::UpdateSettings() {

	Constants.ScreenSpaceData.x = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ScreenSpace", "Enabled") && Enabled;
	Constants.ScreenSpaceData.y = TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ScreenSpace", "BlurRadius");
	Constants.ScreenSpaceData.z = TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ScreenSpace", "RenderDistance");
	Constants.ScreenSpaceData.w = max(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ScreenSpace", "Intensity"), 0.0f);

	// Contact shadows (Bend Studio's march) in place of the old screen-space march; the old one with OriginalBehaviour.
	const char* sss = "Shaders.ShadowsExteriors.ScreenSpace";
	const bool original = TheSettingManager->Original();
	Settings.ScreenSpace.BlurRadius = Constants.ScreenSpaceData.y;
	Constants.ContactData.x = !original && TheSettingManager->GetSettingI(sss, "ContactMode") != 0 ? 1.0f : 0.0f;
	Constants.ContactData.y = (float)std::clamp(TheSettingManager->GetSettingI(sss, "Samples"), 4, 64);
	Constants.ContactData.z = std::clamp(TheSettingManager->GetSettingF(sss, "RayLength"), 1.0f, 500.0f);
	Constants.ContactData.w = std::clamp(TheSettingManager->GetSettingF(sss, "SurfaceThickness"), 0.001f, 0.1f);
	Constants.ContactData2.x = (float)std::clamp(TheSettingManager->GetSettingI(sss, "HardSamples"), 0, 64);
	Constants.ContactData2.y = (float)std::clamp(TheSettingManager->GetSettingI(sss, "FadeSamples"), 0, 64);
	Constants.ContactData2.w = original ? 0.0f : (float)std::clamp(TheSettingManager->GetSettingI(sss, "DebugView"), 0, 2);

	// Sun smoothing settings.
	Settings.SunSmoothing.SmoothSun = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.SunSmoothing", "SmoothSun");
	Settings.SunSmoothing.QuantizeSun = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.SunSmoothing", "QuantizeSun");
	Settings.SunSmoothing.SmoothingTime = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.SunSmoothing", "SmoothingTime"), 0.0f, 60.0f);
	Settings.SunSmoothing.SmoothingFactor = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.SunSmoothing", "SmoothingFactor"), 0.0f, 1.0f);
	Settings.SunSmoothing.YawStepSize = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.SunSmoothing", "YawStepSize"), 0.0f, 15.0f);
	Settings.SunSmoothing.PitchStepSize = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.SunSmoothing", "PitchStepSize"), 0.0f, 15.0f);
	Settings.SunSmoothing.MaxJumpAngle = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.SunSmoothing", "MaxJumpAngle"), 5.0f, 30.0f);

	// Generic exterior shadows settings
	Settings.Exteriors.Enabled = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.Main", "Enabled");
	// An unknown Quality, or Custom (4) with no custom shadow map values to read, uses preset 3 (Full) instead of broken
	// shadows. A missing setting reads as 0.
	int quality = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.Main", "Quality");
	const bool unknownQuality = quality < 0 || quality > 4;
	const bool noCustom = quality == 4 && TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ShadowMaps", "Distance") <= 0.0f;
	static bool warnedQuality = false;
	if ((unknownQuality || noCustom) && !warnedQuality) {
		warnedQuality = true;
		Logger::Log("[WARNING] Sun shadows: %s (Quality = %i), using preset 3 (Full).", unknownQuality ? "unknown quality preset" : "custom shadow settings not found", quality);
	}
	Settings.Exteriors.Quality = (unknownQuality || noCustom) ? 3 : quality;
	Settings.Exteriors.Darkness = TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.Main", "Darkness");
	Settings.Exteriors.NightMinDarkness = TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.Main", "NightMinDarkness");
	Settings.Exteriors.UsePointShadowsDay = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.Main", "UsePointShadowsDay");
	Settings.Exteriors.UsePointShadowsNight = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.Main", "UsePointShadowsNight");

	// Shadow maps specific configuration.
	bool cascadeSettingsChanged = UpdateSettingsFromQuality(Settings.Exteriors.Quality);

	// Thin casters (wires): read for every quality preset.
	Settings.ShadowMaps.ThinCasterTexels = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ShadowMaps", "ThinCasterTexels"), 0.0f, 8.0f);
	Settings.ShadowMaps.ThinCasterWidth = std::clamp(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.ShadowMaps", "ThinCasterWidth"), 0.0f, 3.0f);
	Settings.ShadowMaps.ThinCasterDebug = std::clamp(TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.ShadowMaps", "ThinCasterDebug"), 0, 3);

	// Ortho map.
	bool orthoSettingsChanged = false;

	int oldOrthoResolution = Settings.OrthoMap.Resolution;

	Settings.OrthoMap.Resolution = 128 * pow(2, (std::clamp(TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.Ortho", "Resolution"), 0, 4)));
	Settings.OrthoMap.Distance = max(TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.Ortho", "Distance"), 100.0f);
	Settings.OrthoMap.LimitFrequency = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.Ortho", "LimitFrequency");

	if (oldOrthoResolution != 0 && oldOrthoResolution != Settings.OrthoMap.Resolution)
		orthoSettingsChanged = true;

	ShadowMaps[MapOrtho].Forms.AlphaEnabled = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "AlphaEnabled");
	ShadowMaps[MapOrtho].Forms.Activators = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Activators");
	ShadowMaps[MapOrtho].Forms.Actors = 0;	// never: a person in the height map is a roof over the ground around them (dry boxes in puddles)
	ShadowMaps[MapOrtho].Forms.Apparatus = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Apparatus");
	ShadowMaps[MapOrtho].Forms.Books = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Books");
	ShadowMaps[MapOrtho].Forms.Containers = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Containers");
	ShadowMaps[MapOrtho].Forms.Doors = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Doors");
	ShadowMaps[MapOrtho].Forms.Furniture = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Furniture");
	ShadowMaps[MapOrtho].Forms.Misc = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Misc");
	ShadowMaps[MapOrtho].Forms.Statics = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Statics");
	ShadowMaps[MapOrtho].Forms.Terrain = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Terrain");
	ShadowMaps[MapOrtho].Forms.Trees = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Trees");
	ShadowMaps[MapOrtho].Forms.Lod = TheSettingManager->GetSettingI("Shaders.ShadowsExteriors.FormsOrtho", "Lod");
	ShadowMaps[MapOrtho].Forms.MinRadius = TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.FormsOrtho", "MinRadius");
	ShadowMaps[MapOrtho].Forms.OrigMinRadius = TheSettingManager->GetSettingF("Shaders.ShadowsExteriors.FormsOrtho", "MinRadius");

	// Interiors.
	Settings.Interiors.Enabled = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Enabled");
	Settings.Interiors.Forms.AlphaEnabled = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "AlphaEnabled");
	Settings.Interiors.Forms.Activators = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Activators");
	Settings.Interiors.Forms.Actors = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Actors");
	Settings.Interiors.Forms.Apparatus = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Apparatus");
	Settings.Interiors.Forms.Books = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Books");
	Settings.Interiors.Forms.Containers = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Containers");
	Settings.Interiors.Forms.Doors = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Doors");
	Settings.Interiors.Forms.Furniture = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Furniture");
	Settings.Interiors.Forms.Misc = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Misc");
	Settings.Interiors.Forms.Statics = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Statics");
	Settings.Interiors.Forms.MinRadius = TheSettingManager->GetSettingF("Shaders.ShadowsInteriors.Main", "MinRadius");
	Settings.Interiors.Quality = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "Quality");
	Settings.Interiors.LightPoints = max(0, min(TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "LightPoints"), ShadowCubeMapsMax));
	Settings.Interiors.TorchesCastShadows = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "TorchesCastShadows");
	Settings.Interiors.ShadowCubeMapSize = TheSettingManager->GetSettingI("Shaders.ShadowsInteriors.Main", "ShadowCubeMapSize");
	Settings.Interiors.Darkness = TheSettingManager->GetSettingF("Shaders.ShadowsInteriors.Main", "Darkness");
	Settings.Interiors.LightRadiusMult = TheSettingManager->GetSettingF("Shaders.ShadowsInteriors.Main", "LightRadiusMult");
	Settings.Interiors.DrawDistance = TheSettingManager->GetSettingF("Shaders.ShadowsInteriors.Main", "DrawDistance");
	Settings.Interiors.UseCastShadowFlag = TheSettingManager->GetSettingF("Shaders.ShadowsInteriors.Main", "UseCastShadowFlag");
	Settings.Interiors.PlayerShadowFirstPerson = TheSettingManager->GetSettingF("Shaders.ShadowsInteriors.Main", "PlayerShadowFirstPerson");
	Settings.Interiors.PlayerShadowThirdPerson = TheSettingManager->GetSettingF("Shaders.ShadowsInteriors.Main", "PlayerShadowThirdPerson");

	bool isExterior = TheShaderManager->GameState.isExterior;

	// if the effect was turned off the buffer must be cleared
	if (!Enabled || (isExterior && !Settings.Exteriors.Enabled) || (!isExterior && !Settings.Interiors.Enabled)) clearShadowsBuffer();

	// If certain shadow map settings were changed, recreate the textures and surfaces.
	if (texturesInitialized)
		RecreateTextures(cascadeSettingsChanged, orthoSettingsChanged, false);
}


void ShadowsExteriorEffect::clearShadowsBuffer() {
	// clear shadows buffer
	IDirect3DSurface9* currentRT;
	TheRenderManager->device->GetRenderTarget(0, &currentRT);
	TheRenderManager->device->SetRenderTarget(0, Textures.ShadowPassSurface);
	TheRenderManager->device->Clear(0L, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 255, 0, 0), 1.0f, 0L);
	TheRenderManager->device->SetRenderTarget(0, currentRT);
	currentRT->Release();
}


void ShadowsExteriorEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SmoothedSunDir", &Constants.SmoothedSunDir);
	TheShaderManager->RegisterConstant("TESR_ShadowData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_ShadowFormatData", &Constants.FormatData);
	TheShaderManager->RegisterConstant("TESR_ShadowBlur", &Constants.ShadowBlur);
	TheShaderManager->RegisterConstant("TESR_ShadowScreenSpaceData", &Constants.ScreenSpaceData);
	TheShaderManager->RegisterConstant("TESR_ContactData", &Constants.ContactData);
	TheShaderManager->RegisterConstant("TESR_ContactData2", &Constants.ContactData2);
	TheShaderManager->RegisterConstant("TESR_OrthoData", &Constants.OrthoData);
	TheShaderManager->RegisterConstant("TESR_ShadowFade", &Constants.ShadowFade);
	TheShaderManager->RegisterConstant("TESR_ShadowForwardData", &Constants.ForwardData);
	TheShaderManager->RegisterConstant("TESR_ForwardShadowMark", &Constants.ForwardMark);
	TheShaderManager->RegisterConstant("TESR_ForwardCamera", &ForwardCamera);
	TheShaderManager->RegisterConstant("TESR_ShadowRadius", &Constants.ShadowMapRadius);
	TheShaderManager->RegisterConstant("TESR_ShadowViewProjTransform", (D3DXVECTOR4*)&Constants.ShadowViewProj);
	TheShaderManager->RegisterConstant("TESR_ShadowNearCenter", &ShadowMaps[MapNear].ShadowMapCascadeCenterRadius);
	TheShaderManager->RegisterConstant("TESR_ShadowCameraToLightTransformNear", (D3DXVECTOR4*)&ShadowMaps[MapNear].ShadowCameraToLight);
	TheShaderManager->RegisterConstant("TESR_ShadowMiddleCenter", &ShadowMaps[MapMiddle].ShadowMapCascadeCenterRadius);
	TheShaderManager->RegisterConstant("TESR_ShadowCameraToLightTransformMiddle", (D3DXVECTOR4*)&ShadowMaps[MapMiddle].ShadowCameraToLight);
	TheShaderManager->RegisterConstant("TESR_ShadowFarCenter", &ShadowMaps[MapFar].ShadowMapCascadeCenterRadius);
	TheShaderManager->RegisterConstant("TESR_ShadowCameraToLightTransformFar", (D3DXVECTOR4*)&ShadowMaps[MapFar].ShadowCameraToLight);
	TheShaderManager->RegisterConstant("TESR_ShadowLodCenter", &ShadowMaps[MapLod].ShadowMapCascadeCenterRadius);
	TheShaderManager->RegisterConstant("TESR_ShadowCameraToLightTransformLod", (D3DXVECTOR4*)&ShadowMaps[MapLod].ShadowCameraToLight);
	TheShaderManager->RegisterConstant("TESR_ShadowCameraToLightTransformOrtho", (D3DXVECTOR4*)&ShadowMaps[MapOrtho].ShadowCameraToLight);
	TheShaderManager->RegisterConstant("TESR_ShadowCubeMapLightPosition", &Constants.ShadowCubeMapLightPosition);
	TheShaderManager->RegisterConstant("TESR_ShadowLightPosition", (D3DXVECTOR4*)&Constants.ShadowLightPosition);
}

void ShadowsExteriorEffect::RegisterTextures() {
	ULONG ShadowMapSize = Settings.ShadowMaps.CascadeResolution;
	ULONG ShadowCubeMapSize = Settings.Interiors.ShadowCubeMapSize;
	ULONG ShadowAtlasSize = ShadowMapSize * 2;

	TheTextureManager->InitTexture("TESR_ShadowAtlas", &ShadowAtlasTexture, &ShadowAtlasSurface, ShadowAtlasSize, ShadowAtlasSize, Settings.ShadowMaps.Format, Settings.ShadowMaps.Mipmaps);

	if (!Settings.ShadowMaps.MSAA)
		TheRenderManager->device->CreateDepthStencilSurface(ShadowAtlasSize, ShadowAtlasSize, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, true, &ShadowAtlasDepthSurface, NULL);
	else {
		TheRenderManager->device->CreateRenderTarget(ShadowAtlasSize, ShadowAtlasSize, Settings.ShadowMaps.Format, D3DMULTISAMPLE_4_SAMPLES, 0, 0, &ShadowAtlasSurfaceMSAA, NULL);
		TheRenderManager->device->CreateDepthStencilSurface(ShadowAtlasSize, ShadowAtlasSize, D3DFMT_D24S8, D3DMULTISAMPLE_4_SAMPLES, 0, true, &ShadowAtlasDepthSurface, NULL);
	}

	for (int i = 0; i <= MapLod; i++) {
		ShadowMaps[i].ShadowMapViewPort = { i % 2 == 0 ? 0 : ShadowMapSize, i < 2 ? 0 : ShadowMapSize, ShadowMapSize, ShadowMapSize, 0.0f, 1.0f };
		ShadowMaps[i].ShadowMapResolution = (float)ShadowMapSize;
		ShadowMaps[i].ShadowMapInverseResolution = 1.0f / (float)ShadowMapSize;
	}

	TheShaderManager->CreateFrameVertex(ShadowAtlasSize, ShadowAtlasSize, &ShadowAtlasVertexBuffer);
	Constants.ShadowBlur.x = 1.0f / (float)ShadowAtlasSize;

	// ortho texture
	ULONG orthoMapRes = Settings.OrthoMap.Resolution;
	TheTextureManager->InitTexture("TESR_OrthoMapBuffer", &ShadowMapOrthoTexture, &ShadowMapOrthoSurface, orthoMapRes, orthoMapRes, D3DFMT_R32F);
	TheRenderManager->device->CreateDepthStencilSurface(orthoMapRes, orthoMapRes, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, true, &ShadowMapOrthoDepthSurface, NULL);
	ShadowMaps[MapOrtho].ShadowMapViewPort = { 0, 0, orthoMapRes, orthoMapRes, 0.0f, 1.0f };
	ShadowMaps[MapOrtho].ShadowMapResolution = (float)orthoMapRes;
	ShadowMaps[MapOrtho].ShadowMapInverseResolution = 1.0f / (float)orthoMapRes;


	// initialize spot lights maps
	for (int i = 0; i < SpotLightsMax; i++) {
		std::string textureName = "TESR_ShadowSpotlightBuffer" + std::to_string(i);
		TheTextureManager->InitTexture(textureName.c_str(), &Textures.ShadowSpotlightTexture[i], &Textures.ShadowSpotlightSurface[i], ShadowCubeMapSize, ShadowCubeMapSize, D3DFMT_R32F);
	}


	// initialize point lights cubemaps
	for (int i = 0; i < ShadowCubeMapsMax; i++) {
		TheRenderManager->device->CreateCubeTexture(ShadowCubeMapSize, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, &Textures.ShadowCubeMapTexture[i], NULL);
		for (int j = 0; j < 6; j++) {
			Textures.ShadowCubeMapTexture[i]->GetCubeMapSurface((D3DCUBEMAP_FACES)j, 0, &Textures.ShadowCubeMapSurface[i][j]);
		}
		std::string textureName = "TESR_ShadowCubeMapBuffer" + std::to_string(i);
		TheTextureManager->RegisterTexture(textureName.c_str(), (IDirect3DBaseTexture9**)&Textures.ShadowCubeMapTexture[i]);
	}
	// Create the stencil surface used for rendering cubemaps
	TheRenderManager->device->CreateDepthStencilSurface(ShadowCubeMapSize, ShadowCubeMapSize, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, true, &Textures.ShadowCubeMapDepthSurface, NULL);

	//TheShadowManager->ShadowCubeMapViewPort = { 0, 0, ShadowCubeMapSize, ShadowCubeMapSize, 0.0f, 1.0f };
	//memset(TheShadowManager->ShadowCubeMapLights, NULL, sizeof(ShadowCubeMapLights));

	// Initialize shadow buffer
	TheTextureManager->InitTexture("TESR_PointShadowBuffer", &Textures.ShadowPassTexture, &Textures.ShadowPassSurface, TheRenderManager->width, TheRenderManager->height, D3DFMT_G16R16);
	// Forward sun shadows: r = camera distance of the pixels the forward shaders drew (0 = none), g = their sun share; read by SunShadows.fx
	Textures.ForwardMarkTexture = nullptr;
	Textures.ForwardMarkSurface = nullptr;
	TheTextureManager->InitTexture("TESR_ForwardMarkBuffer", &Textures.ForwardMarkTexture, &Textures.ForwardMarkSurface, TheRenderManager->width, TheRenderManager->height, D3DFMT_G16R16F);

	texturesInitialized = true;
}


/*
 * Recreate specific shadow maps, to be used after specific settings change.
 */
void ShadowsExteriorEffect::RecreateTextures(bool cascades, bool ortho, bool cubemaps) {
	if (cascades) {
		if (TheShadowManager) { TheShadowManager->SunAtlasWarm = false; TheShadowManager->ReleaseLodTarget(); }
		if (ShadowAtlasSurface) {
			ShadowAtlasSurface->Release();
			ShadowAtlasSurface = nullptr;
		}
		if (ShadowAtlasSurfaceMSAA) {
			ShadowAtlasSurfaceMSAA->Release();
			ShadowAtlasSurfaceMSAA = nullptr;
		}
		if (ShadowAtlasTexture) {
			ShadowAtlasTexture->Release();
			ShadowAtlasTexture = nullptr;
		};
		if (ShadowAtlasDepthSurface) {
			ShadowAtlasDepthSurface->Release();
			ShadowAtlasDepthSurface = nullptr;
		};
		if (ShadowAtlasVertexBuffer) {
			ShadowAtlasVertexBuffer->Release();
			ShadowAtlasVertexBuffer = nullptr;
		}

		ULONG ShadowMapSize = Settings.ShadowMaps.CascadeResolution;
		ULONG ShadowAtlasSize = ShadowMapSize * 2;

		TheTextureManager->InitTexture("TESR_ShadowAtlas", &ShadowAtlasTexture, &ShadowAtlasSurface, ShadowAtlasSize, ShadowAtlasSize, Settings.ShadowMaps.Format, Settings.ShadowMaps.Mipmaps);

		if (!Settings.ShadowMaps.MSAA)
			TheRenderManager->device->CreateDepthStencilSurface(ShadowAtlasSize, ShadowAtlasSize, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, true, &ShadowAtlasDepthSurface, NULL);
		else {
			TheRenderManager->device->CreateRenderTarget(ShadowAtlasSize, ShadowAtlasSize, Settings.ShadowMaps.Format, D3DMULTISAMPLE_4_SAMPLES, 0, 0, &ShadowAtlasSurfaceMSAA, NULL);
			TheRenderManager->device->CreateDepthStencilSurface(ShadowAtlasSize, ShadowAtlasSize, D3DFMT_D24S8, D3DMULTISAMPLE_4_SAMPLES, 0, true, &ShadowAtlasDepthSurface, NULL);
		}

		for (int i = 0; i <= MapLod; i++) {
			ShadowMaps[i].ShadowMapViewPort = { i % 2 == 0 ? 0 : ShadowMapSize, i < 2 ? 0 : ShadowMapSize, ShadowMapSize, ShadowMapSize, 0.0f, 1.0f };
			ShadowMaps[i].ShadowMapResolution = (float)ShadowMapSize;
			ShadowMaps[i].ShadowMapInverseResolution = 1.0f / (float)ShadowMapSize;
		}

		TheShaderManager->CreateFrameVertex(ShadowAtlasSize, ShadowAtlasSize, &ShadowAtlasVertexBuffer);
		Constants.ShadowBlur.x = 1.0f / (float)ShadowAtlasSize;

		TheShaderManager->Effects.SunShadows->ClearSampler("TESR_ShadowAtlas", 16);
	}

	if (ortho) {
		if (ShadowMapOrthoSurface) {
			ShadowMapOrthoSurface->Release();
			ShadowMapOrthoSurface = nullptr;
		}
		if (ShadowMapOrthoTexture) {
			ShadowMapOrthoTexture->Release();
			ShadowMapOrthoTexture = nullptr;
		}

		ULONG orthoMapRes = Settings.OrthoMap.Resolution;
		TheTextureManager->InitTexture("TESR_OrthoMapBuffer", &ShadowMapOrthoTexture, &ShadowMapOrthoSurface, orthoMapRes, orthoMapRes, D3DFMT_R32F);
		TheRenderManager->device->CreateDepthStencilSurface(orthoMapRes, orthoMapRes, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, true, &ShadowMapOrthoDepthSurface, NULL);
		ShadowMaps[MapOrtho].ShadowMapViewPort = { 0, 0, orthoMapRes, orthoMapRes, 0.0f, 1.0f };
		ShadowMaps[MapOrtho].ShadowMapResolution = (float)orthoMapRes;
		ShadowMaps[MapOrtho].ShadowMapInverseResolution = 1.0f / (float)orthoMapRes;

		TheShaderManager->Effects.Rain->ClearSampler("TESR_OrthoMapBuffer", 19);
		TheShaderManager->Effects.VolumetricFog->ClearSampler("TESR_OrthoMapBuffer", 19);
		TheShaderManager->Effects.Snow->ClearSampler("TESR_OrthoMapBuffer", 19);
		TheShaderManager->Effects.SnowAccumulation->ClearSampler("TESR_OrthoMapBuffer", 19);
		TheShaderManager->Effects.WetWorld->ClearSampler("TESR_OrthoMapBuffer", 19);
	}

	// Reset shadow manager frame counter.
	TheShadowManager->FrameCounter = 0;
}


/*
* Produce a smooth sun direction.
*/
D3DXVECTOR3 ShadowsExteriorEffect::CalculateSmoothedSunDir() {
	const float yawStepSize = D3DXToRadian(Settings.SunSmoothing.YawStepSize);		// horizontal rotation
	const float pitchStepSize = D3DXToRadian(Settings.SunSmoothing.PitchStepSize);	// vertical rotation
	const float smoothingFactor = Settings.SunSmoothing.SmoothingFactor;			// smoothing strength (0 = no smoothing, 1 = instant)
	const float maxJumpAngle = D3DXToRadian(Settings.SunSmoothing.MaxJumpAngle);	// if sun moves more than setting, apply instantly

	const bool quantizeSun = Settings.SunSmoothing.QuantizeSun && yawStepSize > 0.0f && pitchStepSize > 0.0f;
	const float smoothingTime = Settings.SunSmoothing.SmoothingTime;				// seconds; > 0 = time-based glide, <= 0 = old per-frame factor
	const bool smoothSun = Settings.SunSmoothing.SmoothSun && (smoothingTime > 0.0f || smoothingFactor > 0.0f);

	// Frame delta from our own timer (the engine MPF is not set every frame). A long frame (hitch, pause) is clamped, not
	// snapped: cell-loading hitches while running used to snap the glide to the stepped sun, and with a low sun even a
	// fraction of a degree moves long shadows a lot (reported as shadows flickering on and off). Time jumps (wait, sleep)
	// still snap through MaxJumpAngle.
	static LARGE_INTEGER lastTick = {};
	static LARGE_INTEGER freq = {};
	static const void* lastPlace = NULL;
	if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
	LARGE_INTEGER nowTick;
	QueryPerformanceCounter(&nowTick);
	float dt = lastTick.QuadPart ? (float)((double)(nowTick.QuadPart - lastTick.QuadPart) / (double)freq.QuadPart) : 0.0f;
	lastTick = nowTick;
	bool resetSmoothing = false;
	dt = std::clamp(dt, 0.0f, 0.25f);
	// Snap only when the place changes (another worldspace, or an interior), not on every exterior cell crossing.
	TESObjectCELL* curCell = (Player && Player->parentCell) ? Player->parentCell : NULL;
	TESWorldSpace* curWorld = curCell ? Player->GetWorldSpace() : NULL;
	const void* curPlace = curWorld ? (const void*)curWorld : (const void*)curCell;
	if (curPlace != lastPlace) { lastPlace = curPlace; resetSmoothing = true; }	// new worldspace/interior/load: don't glide in from a stale angle
	if (Constants.SmoothedSunDir.x == 0.0f && Constants.SmoothedSunDir.y == 0.0f && Constants.SmoothedSunDir.z == 0.0f) resetSmoothing = true;

	D3DXVECTOR3 SunDir(TheShaderManager->ShaderConst.SunDir);

	const bool sunUp = SunDir.z > 0.0f;
	if (quantizeSun) {
		float theta = atan2f(SunDir.y, SunDir.x);   // Yaw
		const float rawPhi = acosf(SunDir.z);		// Pitch

		theta = roundf(theta / yawStepSize) * yawStepSize;
		float phi = roundf(rawPhi / pitchStepSize) * pitchStepSize;
		// 90 deg is a step: a sun just above the horizon must not round onto it (or below), which skips the shadow pass.
		if (sunUp && cosf(phi) < 0.001f) phi = floorf(rawPhi / pitchStepSize) * pitchStepSize;

		SunDir.x = sinf(phi) * cosf(theta);
		SunDir.y = sinf(phi) * sinf(theta);
		SunDir.z = cosf(phi);
		D3DXVec3Normalize(&SunDir, &SunDir);
	}

	// The stepped (quantized, not smoothed) direction: the LOD cascade uses it. That cascade is redrawn only one frame in
	// four (LimitFrequency) with big texels, so following the glide made distant shadow edges step ~15 times a second.
	SteppedSunDir = SunDir;

	D3DXVECTOR3 SmoothedSunDir(Constants.SmoothedSunDir);

	if (smoothSun && !resetSmoothing) {
		// Compute angle difference between smoothed and new direction
		float dotProduct = D3DXVec3Dot(&SunDir, &SmoothedSunDir);
		dotProduct = max(-1.0f, min(1.0f, dotProduct)); // Clamp to avoid NaN
		float angleDifference = acosf(dotProduct); // Angle between old and new direction

		// Apply smoothing only if the change is small
		if (angleDifference < maxJumpAngle) {
			// Time-based: covers the same share of the gap per second at any FPS; overlapping quantize steps blend into steady motion.
			float alpha = smoothingTime > 0.0f ? 1.0f - expf(-dt / smoothingTime) : smoothingFactor;
			D3DXVec3Lerp(&SmoothedSunDir, &SmoothedSunDir, &SunDir, alpha);
			D3DXVec3Normalize(&SmoothedSunDir, &SmoothedSunDir);
		}
		else {
			SmoothedSunDir = SunDir;
		}
	}
	else {
		SmoothedSunDir = SunDir;
	}
	// A trailing glide must not sit at or under the horizon while the sun is up (the shadow pass needs z > 0).
	if (sunUp && SmoothedSunDir.z < 0.001f) SmoothedSunDir = SunDir;

	Constants.SmoothedSunDir = D3DXVECTOR4(SmoothedSunDir, 0.0f);
	return SmoothedSunDir;
}


void ShadowsExteriorEffect::GetCascadeDepths() {
	NiCamera* sceneCamera = WorldSceneGraph->camera;

	float nearClip = sceneCamera->Frustum.Near;
	float farClip = sceneCamera->Frustum.Far;
	float clipRange = farClip - nearClip;

	float minZ = nearClip + 10.0f;
	float maxZ = min(nearClip + Settings.ShadowMaps.Distance, farClip);

	float range = maxZ - minZ;
	float ratio = maxZ / minZ;

	int cascadeCount = 4;

	for (int i = 0; i < cascadeCount; ++i) {
		float p = (i + 1) / static_cast<float>(cascadeCount);
		float log = minZ * std::pow(ratio, p);
		float uniform = minZ + range * p;
		float d = Settings.ShadowMaps.CascadeLambda * (log - uniform) + uniform;
		ShadowMaps[i].ShadowMapRadius = (d - nearClip) / clipRange;
	}

	// Get Near distance for each cascade
	ShadowMaps[MapNear].ShadowMapNear = 10.0f / clipRange;
	ShadowMaps[MapMiddle].ShadowMapNear = ShadowMaps[MapNear].ShadowMapRadius;
	ShadowMaps[MapFar].ShadowMapNear = ShadowMaps[MapMiddle].ShadowMapRadius;
	ShadowMaps[MapLod].ShadowMapNear = ShadowMaps[MapFar].ShadowMapRadius;

	// Ortho.
	ShadowMaps[MapOrtho].ShadowMapNear = 10.0f / clipRange;
	ShadowMaps[MapOrtho].ShadowMapRadius = Settings.OrthoMap.Distance / clipRange;

	// Store absolute Shadow map splits in Constants to pass to the Shaders
	Constants.ShadowMapRadius.x = ShadowMaps[MapNear].ShadowMapRadius * clipRange;
	Constants.ShadowMapRadius.y = ShadowMaps[MapMiddle].ShadowMapRadius * clipRange;
	Constants.ShadowMapRadius.z = ShadowMaps[MapFar].ShadowMapRadius * clipRange;
	Constants.ShadowMapRadius.w = ShadowMaps[MapLod].ShadowMapRadius * clipRange;

	// Reset blur constant for handling limited refresh rate.
	Constants.ShadowBlur.y = 1.0f;
}

// Banker round helper.
float BankerRound(float num) {
	float rounded = round(num);
	if (fabs(rounded - num) == 0.5f) {
		return 2.0 * round(0.5 * num);
	}
	return rounded;
}


// Round a vector using the banker round method.
void Vector3Round(D3DXVECTOR3* out, D3DXVECTOR3* in) {
	out->x = BankerRound(in->x);
	out->y = BankerRound(in->y);
	out->z = BankerRound(in->z);
}

void Vector4Round(D3DXVECTOR4* out, D3DXVECTOR4* in) {
	out->x = BankerRound(in->x);
	out->y = BankerRound(in->y);
	out->z = BankerRound(in->z);
	out->w = BankerRound(in->w);
}


// Generate the ViewProj matrix for a particular shadow cascade.
// Inspired by MJP's https://mynameismjp.wordpress.com/2013/09/10/shadow-maps/ article and code example.
D3DXMATRIX ShadowsExteriorEffect::GetCascadeViewProj(ShadowMapSettings* ShadowMap, D3DXVECTOR3* SunDir) {
	// Get z-range for this cascade.
	NiCamera* sceneCamera = WorldSceneGraph->camera;
	NiPoint3 cameraPosition = sceneCamera->m_worldTransform.pos;
	float zNear = ShadowMap->ShadowMapNear;
	float zFar = ShadowMap->ShadowMapRadius;

	// Calculate the frustum corners in world space (from a unit cube in projective space).
	D3DXMATRIX* invViewProj = &TheRenderManager->InvViewProjMatrix;

	float ndcNear = 1.0f ? TheRenderManager->IsReversedDepth() : 0.0f;
	float ndcFar = 1.0f - ndcNear;
	D3DXVECTOR3 frustumCorners[8] = {
		D3DXVECTOR3(-1.0f,  1.0f, ndcNear), // Near plane.
		D3DXVECTOR3( 1.0f,  1.0f, ndcNear),
		D3DXVECTOR3( 1.0f, -1.0f, ndcNear),
		D3DXVECTOR3(-1.0f, -1.0f, ndcNear),
		D3DXVECTOR3(-1.0f,  1.0f, ndcFar),  // Far plane.
		D3DXVECTOR3( 1.0f,  1.0f, ndcFar),
		D3DXVECTOR3( 1.0f, -1.0f, ndcFar),
		D3DXVECTOR3(-1.0f, -1.0f, ndcFar),
	};
	for (auto i = 0; i < 8; ++i) {
		D3DXVec3TransformCoord(&frustumCorners[i], &frustumCorners[i], invViewProj);
	}

	// Get the corners of the current cascade slice of the view frustum.
	for (auto i = 0; i < 4; ++i)
	{
		D3DXVECTOR3 cornerRay = frustumCorners[i + 4] - frustumCorners[i];
		D3DXVECTOR3 nearCornerRay = cornerRay * zNear;
		D3DXVECTOR3 farCornerRay = cornerRay * zFar;
		frustumCorners[i + 4] = frustumCorners[i] + farCornerRay;
		frustumCorners[i] = frustumCorners[i] + nearCornerRay;
	}

	// Calculate the centroid of the view frustum slice.
	D3DXVECTOR3 frustumCenter(0.0f, 0.0f, 0.0f);
	for (auto i = 0; i < 8; ++i)
		frustumCenter = frustumCenter + frustumCorners[i];
	frustumCenter *= 1.0f / 8.0f;
	
	// Must be kept stable.
	D3DXVECTOR3 upDir(0.0f, 0.0f, 1.0f);

	D3DXVECTOR3 minExtents, maxExtents;

	// Calculate the radius of a bounding sphere surrounding the frustum corners
	float sphereRadius = 0.0f;
	for (auto i = 0; i < 8; ++i)
	{
		D3DXVECTOR3 centerToCorner = frustumCorners[i] - frustumCenter;
		float dist = D3DXVec3Length(&centerToCorner);
		sphereRadius = max(sphereRadius, dist);
	}
	sphereRadius = std::ceil(sphereRadius * 16.0f) / 16.0f;

	// Modify sphere radius to compensate for lower than default FOV (aiming, zooming, ...).
	float defaultWorldFOV = *(float*)(0x120315C + 4);
	float currentWorldFOV = WorldSceneGraph->cameraFOV;
	float radiusFOVCompensation = tan(defaultWorldFOV * 0.5f * (3.1416f / 180.0f)) / tan(currentWorldFOV * 0.5f * (3.1416f / 180.0f));
	sphereRadius *= radiusFOVCompensation;

	maxExtents = D3DXVECTOR3(sphereRadius, sphereRadius, sphereRadius);
	minExtents = -maxExtents;
	
	D3DXVECTOR3 cascadeExtents = maxExtents - minExtents;

	// Create a shadow frustum center by moving the view frustum slice center away from the camera.
	// Should make it so we can more easily use the full resolution, which is mostly wasted due to
	// stabilization.
	D3DXVECTOR3 shadowFrustumCenter = frustumCenter;
	// The ortho map is a top-down height map that snow, sand and puddles test the ground against. Centred ahead of the view it
	// slid as the camera turned or tilted, and the cover vanished and came back with the viewing angle: keep it on the camera.
	if (ShadowMap == &ShadowMaps[MapOrtho]) shadowFrustumCenter = D3DXVECTOR3(0.0f, 0.0f, 0.0f);	// camera relative space
	//D3DXVec3Normalize(&shadowFrustumCenter, &frustumCenter);  // Get the direction from camera to the frustum center.
	//shadowFrustumCenter *= sphereRadius;  // Move the center so that the length is equal to the sphere radius.
	
	ShadowMap->ShadowMapCascadeCenterRadius.x = shadowFrustumCenter.x;
	ShadowMap->ShadowMapCascadeCenterRadius.y = shadowFrustumCenter.y;
	ShadowMap->ShadowMapCascadeCenterRadius.z = shadowFrustumCenter.z;
	ShadowMap->ShadowMapCascadeCenterRadius.w = sphereRadius;

	// Calculate correct bound size limit for current cascade.
	ShadowMap->Forms.MinRadius = ShadowMap->Forms.OrigMinRadius * sphereRadius * ShadowMap->ShadowMapInverseResolution;

	float nearPlane = 0.0f;  // Shadow casters are pancaked to near plane in the vertex shader.
	float farPlane = cascadeExtents.z;
	D3DXVECTOR3 shadowCameraPos = shadowFrustumCenter + D3DXVECTOR3(*SunDir) * -minExtents.z;
	
	D3DXMATRIX shadowView, shadowProj, shadowViewProj;

	D3DXMatrixLookAtRH(&shadowView, &shadowCameraPos, &shadowFrustumCenter, &upDir);
	D3DXMatrixOrthoOffCenterRH(&shadowProj, minExtents.x, maxExtents.x, minExtents.y, maxExtents.y, nearPlane, farPlane);
	shadowViewProj = shadowView * shadowProj;

	// Create the rounding matrix, by projecting a fixed world point and determining
	// the fractional offset in texel space.
	float sMapSize = ShadowMap->ShadowMapResolution;
	// The texel grid is pinned to that point, so a turning sun pivots the grid around it. It must be near the camera: pinned to
	// the world origin (tens of thousands of units away) the gliding sun moved the grid by a large share of a texel every frame
	// and thin shadows flickered. Snapped to a coarse grid so it stays world fixed while walking.
	const float anchorStep = 2048.0f;
	const NiPoint3 anchor(roundf(cameraPosition.x / anchorStep) * anchorStep, roundf(cameraPosition.y / anchorStep) * anchorStep,
		roundf(cameraPosition.z / anchorStep) * anchorStep);
	// We are working in camera relative world space.
	D3DXVECTOR4 shadowOrigin(anchor.x - cameraPosition.x, anchor.y - cameraPosition.y, anchor.z - cameraPosition.z, 1.0f);
	D3DXVec4Transform(&shadowOrigin, &shadowOrigin, &shadowViewProj);
	D3DXVec4Scale(&shadowOrigin, &shadowOrigin, sMapSize / 2.0f);
	D3DXVECTOR4 roundedOrigin, roundOffset;
	Vector4Round(&roundedOrigin, &shadowOrigin);
	D3DXVec4Subtract(&roundOffset, &roundedOrigin, &shadowOrigin);
	D3DXVec4Scale(&roundOffset, &roundOffset, 2.0f / sMapSize);

	shadowProj._41 = shadowProj._41 + roundOffset.x;
	shadowProj._42 = shadowProj._42 + roundOffset.y;

	shadowViewProj = shadowView * shadowProj;

	NiFrustum frustum(minExtents.x, maxExtents.x, maxExtents.y, minExtents.y, nearPlane, farPlane, true);
	TheCameraManager->SetFrustumPlanes(&ShadowMap->ShadowMapFrustumPlanes, &shadowViewProj, shadowCameraPos, frustum);
	ShadowMap->ShadowMapFrustumPlanes.SetActivePlaneState(62);

	// Cache the current camera translation. Used to offset against camera movement when using a cached map.
	ShadowMap->CameraTranslation = D3DXVECTOR3(cameraPosition.x, cameraPosition.y, cameraPosition.z);

	return shadowViewProj;
}


// Forward sun shadows ("sun share"). The lit shaders (Object, Parallax, Terrain*) that start a pixel in the main view write
// its camera distance and the share of its light that is sunlight to RT1 (TESR_ForwardMarkBuffer, G16R16F). RT1 is bound
// only while such a shader is bound, so no other draw writes it. SunShadows.fx does its own map lookup everywhere and,
// where the mark matches the depth buffer, shadows only that share; trees, skin, grass, the first-person weapon and
// anything drawn later in front are shadowed whole as before.
// No hook of its own: called from NVGX's RenderWorldSceneGraph and SetShaders detours. Never touches an RT1 it did not bind.
#ifdef NVR_DEV
static unsigned gFwdDbg[8];	// main begins, in world, first-person begins, mark binds, RT1 set, lookup refused (game VS / other RT), RT0 mismatch, enabled
#define FWD_DBG(i) (gFwdDbg[i]++)
#else
#define FWD_DBG(i) ((void)0)	// a statement, so "if (x) FWD_DBG(n);" isn't an empty if (C4390)
#endif
// NiDX9Renderer reset notification: the MSAA twin is D3DPOOL_DEFAULT, so it goes before the reset (made again on demand).
static bool __cdecl ForwardOnDeviceReset(bool abBeforeReset, void*) {
	if (abBeforeReset && TheShaderManager && TheShaderManager->Effects.ShadowsExteriors) TheShaderManager->Effects.ShadowsExteriors->ForwardReleaseMSAA();
	return true;
}

void ShadowsExteriorEffect::ForwardReleaseMSAA() {
	if (ForwardMarkMSAA) { ForwardMarkMSAA->Release(); ForwardMarkMSAA = nullptr; }
	ForwardMsType = D3DMULTISAMPLE_NONE;
	ForwardMsQuality = 0;
}

bool ShadowsExteriorEffect::ForwardBeginWorld(IDirect3DDevice9* Device, bool FirstPerson) {
	const float before = Constants.ForwardData.x;
#ifdef NVR_DEV
	FWD_DBG(FirstPerson ? 2 : 0); if (ForwardEnabled) FWD_DBG(7);
	if (!FirstPerson && gFwdDbg[0] % 600 == 0) {
		Logger::Log("[ForwardShadows] dbg: main %u inWorld %u otherCamera %u markRecBind %u rt1Set %u noVsOrRt %u rt0Mismatch %u enabled %u y %.0f", gFwdDbg[0], gFwdDbg[1], gFwdDbg[2], gFwdDbg[3], gFwdDbg[4], gFwdDbg[5], gFwdDbg[6], gFwdDbg[7], Constants.ForwardData.y);
		memset(gFwdDbg, 0, sizeof(gFwdDbg));
	}
#endif
	ForwardInWorld = false;
	ForwardWorldTarget = nullptr;
	ForwardMarkTarget = nullptr;
	if (!FirstPerson) Constants.ForwardData.y = 0.0f;	// the main pass decides for this frame
	if (ForwardEnabled && !FirstPerson && Textures.ForwardMarkSurface) {
		IDirect3DSurface9* target = nullptr;
		if (SUCCEEDED(Device->GetRenderTarget(0, &target)) && target) {
			D3DSURFACE_DESC desc, mark;
			bool sized = SUCCEEDED(target->GetDesc(&desc)) && SUCCEEDED(Textures.ForwardMarkSurface->GetDesc(&mark))
				&& desc.Width == mark.Width && desc.Height == mark.Height;
			// MSAA world target: every MRT must share its sample count, so RT1 is a multisampled G16R16F twin
			if (sized && desc.MultiSampleType == D3DMULTISAMPLE_NONE) ForwardMarkTarget = Textures.ForwardMarkSurface;
			else if (sized) {
				if (ForwardMarkMSAA && (ForwardMsType != desc.MultiSampleType || ForwardMsQuality != desc.MultiSampleQuality)) ForwardReleaseMSAA();
				static bool failed = false, hooked = false;
				if (!ForwardMarkMSAA && !failed) {
					IDirect3D9* d3d = nullptr;
					D3DDEVICE_CREATION_PARAMETERS creation = {};
					DWORD levels = 0;
					const bool supported = SUCCEEDED(Device->GetDirect3D(&d3d)) && d3d && SUCCEEDED(Device->GetCreationParameters(&creation))
						&& SUCCEEDED(d3d->CheckDeviceMultiSampleType(creation.AdapterOrdinal, creation.DeviceType, D3DFMT_G16R16F, TRUE, desc.MultiSampleType, &levels))
						&& desc.MultiSampleQuality < levels;
					if (d3d) d3d->Release();
					if (supported && SUCCEEDED(Device->CreateRenderTarget(mark.Width, mark.Height, D3DFMT_G16R16F, desc.MultiSampleType, desc.MultiSampleQuality, FALSE, &ForwardMarkMSAA, NULL))) {
						ForwardMsType = desc.MultiSampleType;
						ForwardMsQuality = desc.MultiSampleQuality;
						if (!hooked) { hooked = true; ThisCall(0x0086BAE0, NiDX9Renderer::GetSingleton(), (void*)ForwardOnDeviceReset, (void*)nullptr); }	// NiDX9Renderer::AddResetNotification
						Logger::Log("[ForwardShadows] MSAA world target (%u samples): mark drawn multisampled and resolved", (unsigned)desc.MultiSampleType);
					}
					else { failed = true; ForwardMarkMSAA = nullptr; Logger::Log("[ForwardShadows] no %u-sample G16R16F render target: forward shadows off", (unsigned)desc.MultiSampleType); }
				}
				ForwardMarkTarget = ForwardMarkMSAA;
			}
			if (ForwardMarkTarget) {
				ForwardWorldTarget = target;
				ForwardInWorld = SUCCEEDED(Device->ColorFill(ForwardMarkTarget, NULL, 0));
				if (ForwardInWorld) {
					Constants.ForwardData.y = 1.0f; FWD_DBG(1);
					// the renderer's camera matrices follow the current camera, and the 1st-person hands are drawn inside this call
					// with their own: only draws with the main camera mark (ForwardOnBind); the pixel shaders turn the clip
					// position into the view distance with its projection scale
					ForwardProj = TheRenderManager->projMatrix;
					ForwardInvView = TheRenderManager->InvViewMatrix;
					ForwardCamera = D3DXVECTOR4(ForwardProj._11, ForwardProj._22, 0.0f, 0.0f);
				}
			}
			else {
				FWD_DBG(6);
				static bool logged = false;
				if (!logged) { logged = true; Logger::Log("[ForwardShadows] world target %ux%u ms %u does not match the mark %ux%u: forward shadows off", desc.Width, desc.Height, (unsigned)desc.MultiSampleType, mark.Width, mark.Height); }
			}
			target->Release();	// the pointer is only compared, never used
		}
	}
	Constants.ForwardData.x = ForwardInWorld ? 1.0f : 0.0f;
	return Constants.ForwardData.x != before;
}

// Some NVGX pixel shaders are paired with a game vertex shader (not every VS of the family is replaced). Their forward
// position input is then garbage, so the mark is allowed only when the bound vertex shader is an NVGX one that writes
// it, and only into the world target. c163 is written on every forward bind in the world pass because the record
// uploads its constants only when the device shader changes.
#ifdef NVR_DEV
// dev probe: what the device holds when the previous forward draw is done (read at the next SetShaders): the bound shaders
// against the NVGX records, and PS c163-c165 against what NVGX set (finds per-draw rewrites by the game or another plugin)
static const int kProbeFirst = 163, kProbeCount = 3;
static struct { bool valid; const char* ps; const char* vs; IDirect3DVertexShader9* vsHandle; IDirect3DPixelShader9* psHandle; float base[kProbeCount][4]; } gProbe;
void ShadowsExteriorEffect::ForwardProbe(IDirect3DDevice9* Device) {
	if (!gProbe.valid) return;
	gProbe.valid = false;
	static int logged = 0, ok = 0, firstOk = 0;
	IDirect3DVertexShader9* vs = nullptr; IDirect3DPixelShader9* ps = nullptr;
	Device->GetVertexShader(&vs); Device->GetPixelShader(&ps);
	float c[kProbeCount][4];
	Device->GetPixelShaderConstantF(kProbeFirst, &c[0][0], kProbeCount);	// everything Includes/ForwardShadow.hlsl reads
	const bool vsOk = vs == gProbe.vsHandle, psOk = ps == gProbe.psHandle;
	char changed[256] = ""; int first = -1;
	for (int r = 0; r < kProbeCount; r++)
		if (memcmp(c[r], gProbe.base[r], sizeof(c[r]))) { if (first < 0) first = r; sprintf_s(changed + strlen(changed), sizeof(changed) - strlen(changed), " c%d", kProbeFirst + r); }
	if (vsOk && psOk && first < 0) {
		ok++;
		if (firstOk++ < 3) Logger::Log("[ForwardShadows] probe ok %s + %s: c163 %g %g %g, c165 camera %g %g",
			gProbe.ps, gProbe.vs, c[0][0], c[0][1], c[0][2], c[2][0], c[2][1]);
	}
	else if (logged < 60) {
		logged++;
		Logger::Log("[ForwardShadows] probe %s + %s (ok so far %d): vs %d ps %d changed:%s | first c%d was %g %g %g %g now %g %g %g %g",
			gProbe.ps, gProbe.vs, ok, vsOk, psOk, changed, first < 0 ? 0 : kProbeFirst + first,
			first < 0 ? 0 : gProbe.base[first][0], first < 0 ? 0 : gProbe.base[first][1], first < 0 ? 0 : gProbe.base[first][2], first < 0 ? 0 : gProbe.base[first][3],
			first < 0 ? 0 : c[first][0], first < 0 ? 0 : c[first][1], first < 0 ? 0 : c[first][2], first < 0 ? 0 : c[first][3]);
	}
	if (vs) vs->Release();
	if (ps) ps->Release();
}
#endif

#ifdef NVR_DEV
// dev readback check: settles whether the forward distance matches the screen pass's depth distance, with no screenshot.
// Every 300 calls it copies the resolved mark and the depth buffer to system memory and compares them on a 16x16 grid
// (same match rule as SunShadows.fx). Sky pixels and unmarked ones count as no match.
void ShadowsExteriorEffect::ForwardReadback(IDirect3DDevice9* Device) {
	static unsigned calls = 0;
	if (Constants.ForwardData.y < 0.5f || calls++ % 300 != 0) return;
	CombineDepthEffect* depthFx = TheShaderManager->Effects.CombineDepth;
	IDirect3DSurface9* depth = depthFx ? depthFx->Textures.CombinedDepthSurface : nullptr;
	IDirect3DSurface9* mark = Textures.ForwardMarkSurface;
	if (!depth || !mark) return;
	D3DSURFACE_DESC markDesc, depthDesc;
	if (FAILED(mark->GetDesc(&markDesc)) || FAILED(depth->GetDesc(&depthDesc)) || markDesc.Width != depthDesc.Width || markDesc.Height != depthDesc.Height) return;
	IDirect3DSurface9* markMem = nullptr; IDirect3DSurface9* depthMem = nullptr;
	if (FAILED(Device->CreateOffscreenPlainSurface(markDesc.Width, markDesc.Height, markDesc.Format, D3DPOOL_SYSTEMMEM, &markMem, NULL)) ||
		FAILED(Device->CreateOffscreenPlainSurface(depthDesc.Width, depthDesc.Height, depthDesc.Format, D3DPOOL_SYSTEMMEM, &depthMem, NULL)) ||
		FAILED(Device->GetRenderTargetData(mark, markMem)) || FAILED(Device->GetRenderTargetData(depth, depthMem))) {
		if (markMem) markMem->Release();
		if (depthMem) depthMem->Release();
		Logger::Log("[ForwardShadows] readback failed");
		return;
	}
	D3DLOCKED_RECT m, d;
	if (SUCCEEDED(markMem->LockRect(&m, NULL, D3DLOCK_READONLY))) {
		if (SUCCEEDED(depthMem->LockRect(&d, NULL, D3DLOCK_READONLY))) {
			const float farZ = TheRenderManager->CameraData.y;
			const UINT depthStride = depthDesc.Format == D3DFMT_G32R32F ? 8 : 4;
			int matched = 0, marked = 0, sky = 0;
			double diff = 0.0, share = 0.0;
			for (int gy = 0; gy < 16; gy++)
				for (int gx = 0; gx < 16; gx++) {
					const UINT x = (UINT)((gx + 0.5f) / 16.0f * markDesc.Width), y = (UINT)((gy + 0.5f) / 16.0f * markDesc.Height);
					float rg[2];
					D3DXFloat16To32Array(rg, (const D3DXFLOAT16*)((const BYTE*)m.pBits + y * m.Pitch + x * 4), 2);
					const float linear01 = *(const float*)((const BYTE*)d.pBits + y * d.Pitch + x * depthStride);
					if (linear01 >= 0.9961f) { sky++; continue; }
					const float viewZ = linear01 * farZ;
					const float u = (x + 0.5f) / markDesc.Width, v = (y + 0.5f) / markDesc.Height;
					const float vx = (u * 2.0f - 1.0f) * viewZ / ForwardCamera.x, vy = (1.0f - v * 2.0f) * viewZ / ForwardCamera.y;
					const float distance = sqrtf(vx * vx + vy * vy + viewZ * viewZ);
					if (rg[0] <= 0.0f) continue;
					marked++;
					diff += fabsf(rg[0] - distance);
					if (fabsf(rg[0] - distance) < distance * 0.002f + 2.0f) { matched++; share += rg[1]; }
				}
			Logger::Log("[ForwardShadows] match %d/256 (marked %d, sky %d), mean |mark - depthDistance| %.2f, mean share on matched %.2f",
				matched, marked, sky, marked ? diff / marked : 0.0, matched ? share / matched : 0.0);
			depthMem->UnlockRect();
		}
		markMem->UnlockRect();
	}
	markMem->Release();
	depthMem->Release();
}
#endif

void ShadowsExteriorEffect::ForwardOnBind(IDirect3DDevice9* Device, NiD3DPixelShader* Pixel, NiD3DVertexShader* Vertex) {
	bool mark = false;
	if (ForwardInWorld && Pixel && Pixel->ShaderHandle) {
		ShaderRecordPixel* pixel = nullptr;
		for (int i = 0; i < 3 && !pixel; i++) {
			ShaderRecordPixel* record = (ShaderRecordPixel*)Pixel->ShaderProg[i];
			if (record && record->ShaderHandle == Pixel->ShaderHandle) pixel = record;
		}
		if (pixel && pixel->ForwardLookup) {
			bool vertexOk = false;
			if (Vertex && Vertex->ShaderHandle)
				for (int i = 0; i < 3 && !vertexOk; i++) {
					ShaderRecordVertex* record = (ShaderRecordVertex*)Vertex->ShaderProg[i];
					vertexOk = record && record->ForwardPosition && record->ShaderHandle == Vertex->ShaderHandle;
				}
			IDirect3DSurface9* target = nullptr;
			const bool world = SUCCEEDED(Device->GetRenderTarget(0, &target)) && target == ForwardWorldTarget;
			if (target) target->Release();
			// another camera inside the world pass (the 1st-person hands): no forward lookup or mark, they get the screen-pass shadow
			const bool mainCamera = !memcmp(&TheRenderManager->projMatrix, &ForwardProj, sizeof(D3DXMATRIX)) && !memcmp(&TheRenderManager->InvViewMatrix, &ForwardInvView, sizeof(D3DXMATRIX));
			if (vertexOk && world && !mainCamera) FWD_DBG(2);
			bool ok = vertexOk && world && mainCamera;
#ifdef NVR_DEV
			const bool noMark = ok && !gFwdExclude.empty() && FwdExcluded(Pixel->Name, Vertex ? Vertex->Name : nullptr);
#else
			const bool noMark = false;
#endif
#ifdef NVR_DEV
			{	// each distinct forward pair once (finds PS/VS pairs whose inputs do not line up)
				static std::unordered_set<UInt64> seen;
				if (seen.insert(((UInt64)(UInt32)Pixel << 32) | (UInt32)Vertex).second)
					Logger::Log("[ForwardShadows] pair %s + %s: vs %d rt %d mark %d", Pixel->Name ? Pixel->Name : "?", (Vertex && Vertex->Name) ? Vertex->Name : "?", vertexOk, world, pixel->ForwardMark);
			}
#endif
			if (!ok) FWD_DBG(5);
			D3DXVECTOR4 data = Constants.ForwardData;
			data.x = ok ? data.x : 0.0f;
#ifdef NVR_DEV
			data.z = gFwdView;
#endif
			Device->SetPixelShaderConstantF(163, (const float*)&data, 1);	// TESR_ShadowForwardData (Includes/ForwardShadow.hlsl)
#ifdef NVR_DEV
			if (ok) {
				gProbe.valid = true; gProbe.ps = Pixel->Name ? Pixel->Name : "?"; gProbe.vs = Vertex->Name ? Vertex->Name : "?";
				gProbe.psHandle = pixel->ShaderHandle; gProbe.vsHandle = nullptr;
				for (int i = 0; i < 3 && !gProbe.vsHandle; i++) {
					ShaderRecordVertex* record = (ShaderRecordVertex*)Vertex->ShaderProg[i];
					if (record && record->ShaderHandle == Vertex->ShaderHandle) gProbe.vsHandle = record->ShaderHandle;
				}
				Device->GetPixelShaderConstantF(kProbeFirst, &gProbe.base[0][0], kProbeCount);	// what the record uploaded plus c163 above
			}
#endif
			mark = ok && pixel->ForwardMark && !noMark;
			if (mark) FWD_DBG(3);
		}
	}
	if (mark == ForwardMarkBound) return;
	IDirect3DSurface9* current = nullptr;
	Device->GetRenderTarget(1, &current);	// fails (no surface) when nothing is bound
	if (mark && current == nullptr) { ForwardMarkBound = SUCCEEDED(Device->SetRenderTarget(1, ForwardMarkTarget)); if (ForwardMarkBound) FWD_DBG(4); }
	else if (!mark && current && current == ForwardMarkTarget) { Device->SetRenderTarget(1, NULL); ForwardMarkBound = false; }
	else if (!mark) ForwardMarkBound = false;	// someone else replaced it: leave theirs alone
	if (current) current->Release();
}

bool ShadowsExteriorEffect::ForwardEndWorld(IDirect3DDevice9* Device) {
	ForwardOnBind(Device, nullptr, nullptr);
	if (ForwardInWorld && ForwardMarkTarget && ForwardMarkTarget == ForwardMarkMSAA)	// resolve for the screen pass
		if (FAILED(Device->StretchRect(ForwardMarkMSAA, NULL, Textures.ForwardMarkSurface, NULL, D3DTEXF_NONE))) Constants.ForwardData.y = 0.0f;
	ForwardMarkTarget = nullptr;
	ForwardInWorld = false;
	ForwardWorldTarget = nullptr;
	const bool changed = Constants.ForwardData.x != 0.0f;
	Constants.ForwardData.x = 0.0f;
	return changed;
}
