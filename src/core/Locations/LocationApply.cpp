#include "../CellProfiler.h"
#include "LocationApply.h"
#include "IniDocument.h"
#ifdef NVR_DEV
#include "../TestRunner.h"	// dev build only
#endif
#include <cstdarg>
#include <cstdlib>
#include <cmath>
#include <chrono>

using namespace Locations;

LocationManager* TheLocationManager = nullptr;

namespace {

// Engine addresses (checked with _AgentKit; no bytes are patched for any of them, they are only called).
const UInt32 kGetCellImageSpace = 0x00547650;		// TESObjectCELL::GetImageSpace
const UInt32 kSetCellImageSpace = 0x00547750;		// TESObjectCELL::SetImageSpace (null removes the cell's image space)
const UInt32 kSetImageSpaceParameters = 0x00B4F430;	// BSShaderManager::SetImageSpaceParameters(float* traits), cdecl
const UInt32 kGetUsableImageSpace = 0x00547680;	// TESObjectCELL::GetUsableImageSpace (the cell's own, else the default interior image space 0x160)
const UInt32 kImageSpaceMakeDefault = 0x0052B780;	// TESImageSpace::MakeDefault (the game's default trait values), thiscall
const UInt32 kGameSettingCollection = 0x011C8048;	// GameSettingCollection** (singleton)
const UInt32 kGetGameSetting = 0x004F8A90;			// GameSettingCollection::GetSetting(const char* name, Setting** out)
const UInt32 kFormHeapAllocate = 0x00401000;
const UInt8  kFormTypeImageSpace = 0x53;			// FormTypeID values of TESDataHandler::CreateFormFromID
const UInt8  kFormTypeLightingTemplate = 0x65;
const UInt32 kInheritAll = 0x1FF;					// cell inherit flags, bits 0-8: use the lighting template

// TESImageSpace: float fTraitValues[33] right after TESForm (0x18).
inline float* ImageTraits(TESImageSpace* apForm) { return (float*)((UInt8*)apForm + 0x18); }

// BGSLightingTemplate::Data (INTERIOR_DATA) right after TESForm (0x18).
struct LightingData {
	UInt8	Ambient[4];
	UInt8	Directional[4];
	UInt8	Fog[4];
	float	FogNear;
	float	FogFar;
	UInt32	DirectionalXY;
	UInt32	DirectionalZ;
	float	DirectionalFade;
	float	FogClip;
	float	FogPower;
};
inline LightingData* TemplateData(BGSLightingTemplate* apForm) { return (LightingData*)((UInt8*)apForm + 0x18); }

inline UInt8 ToByte(float afValue) { return (UInt8)(afValue < 0.0f ? 0.0f : (afValue > 255.0f ? 255.0f : afValue)); }

// Trait ids are the ones JIP / JohnnyGuitar use (from CRTLightingSwapper's trait map).
float GetTemplateTrait(BGSLightingTemplate* apForm, int aiId) {
	LightingData* d = TemplateData(apForm);
	switch (aiId) {
	case 1: case 2: case 3: return d->Ambient[aiId - 1];
	case 4: case 5: case 6: return d->Directional[aiId - 4];
	case 7: case 8: case 9: return d->Fog[aiId - 7];
	case 10: return d->FogNear;
	case 11: return d->FogFar;
	case 12: return (float)d->DirectionalXY;
	case 13: return (float)d->DirectionalZ;
	case 14: return d->DirectionalFade;
	case 15: return d->FogClip;
	case 16: return d->FogPower;
	}
	return 0.0f;
}

void SetTemplateTrait(BGSLightingTemplate* apForm, int aiId, float afValue) {
	LightingData* d = TemplateData(apForm);
	switch (aiId) {
	case 1: case 2: case 3: d->Ambient[aiId - 1] = ToByte(afValue); break;
	case 4: case 5: case 6: d->Directional[aiId - 4] = ToByte(afValue); break;
	case 7: case 8: case 9: d->Fog[aiId - 7] = ToByte(afValue); break;
	case 10: d->FogNear = afValue; break;
	case 11: d->FogFar = afValue; break;
	case 12: d->DirectionalXY = (UInt32)afValue; break;
	case 13: d->DirectionalZ = (UInt32)afValue; break;
	case 14: d->DirectionalFade = afValue; break;
	case 15: d->FogClip = afValue; break;
	case 16: d->FogPower = afValue; break;
	}
}

enum TraitKind { KindImage, KindTemplate, KindDay, KindSunset, KindNight, KindSunrise, KindEnabled };
struct TraitRef { TraitKind Kind; int Id; };

// "section:key" (lowercase) -> trait. Straight from CRTLightingSwapper's aTraitMap.
const std::unordered_map<std::string, TraitRef>& TraitMap() {
	static std::unordered_map<std::string, TraitRef> map;
	if (!map.empty()) return map;
	struct Item { const char* Key; TraitKind Kind; int Id; };
	static const Item items[] = {
		{"ImageSpace.HDR:EyeAdapt", KindImage, 0}, {"ImageSpace.HDR:BlurRadius", KindImage, 1}, {"ImageSpace.HDR:BlurPasses", KindImage, 2},
		{"ImageSpace.HDR:EmissiveMult", KindImage, 3}, {"ImageSpace.HDR:TargetLUM", KindImage, 4}, {"ImageSpace.HDR:UpperLUMClamp", KindImage, 5},
		{"ImageSpace.HDR:BrightScale", KindImage, 6}, {"ImageSpace.HDR:BrightClamp", KindImage, 7}, {"ImageSpace.HDR:LUMRampNoTex", KindImage, 8},
		{"ImageSpace.HDR:LUMRampMin", KindImage, 9}, {"ImageSpace.HDR:LUMRampMax", KindImage, 10}, {"ImageSpace.HDR:SunlightDimmer", KindImage, 11},
		{"ImageSpace.HDR:GrassDimmer", KindImage, 12}, {"ImageSpace.HDR:TreeDimmer", KindImage, 13}, {"ImageSpace.HDR:SkinDimmer", KindImage, 14},
		{"ImageSpace.Bloom:BlurRadius", KindImage, 15}, {"ImageSpace.Bloom:AlphaMultInterior", KindImage, 16}, {"ImageSpace.Bloom:AlphaMultExterior", KindImage, 17},
		{"ImageSpace.GetHit:BlurRadius", KindImage, 18}, {"ImageSpace.GetHit:BlurDampingContrast", KindImage, 19}, {"ImageSpace.GetHit:DampingContrast", KindImage, 20},
		{"ImageSpace.NightEye:TintR", KindImage, 21}, {"ImageSpace.NightEye:TintG", KindImage, 22}, {"ImageSpace.NightEye:TintB", KindImage, 23},
		{"ImageSpace.NightEye:Brightness", KindImage, 24},
		{"ImageSpace.Cinematic:Saturation", KindImage, 25}, {"ImageSpace.Cinematic:ContrastAvgLum", KindImage, 26}, {"ImageSpace.Cinematic:Contrast", KindImage, 27},
		{"ImageSpace.Cinematic:Brightness", KindImage, 28}, {"ImageSpace.Cinematic:TintR", KindImage, 29}, {"ImageSpace.Cinematic:TintG", KindImage, 30},
		{"ImageSpace.Cinematic:TintB", KindImage, 31}, {"ImageSpace.Cinematic:TintPower", KindImage, 32},
		{"LightingTemplate.Ambient:R", KindTemplate, 1}, {"LightingTemplate.Ambient:G", KindTemplate, 2}, {"LightingTemplate.Ambient:B", KindTemplate, 3},
		{"LightingTemplate.Directional:R", KindTemplate, 4}, {"LightingTemplate.Directional:G", KindTemplate, 5}, {"LightingTemplate.Directional:B", KindTemplate, 6},
		{"LightingTemplate.Directional:RotationXY", KindTemplate, 12}, {"LightingTemplate.Directional:RotationZ", KindTemplate, 13},
		{"LightingTemplate.Directional:Fade", KindTemplate, 14},
		{"LightingTemplate.Fog:R", KindTemplate, 7}, {"LightingTemplate.Fog:G", KindTemplate, 8}, {"LightingTemplate.Fog:B", KindTemplate, 9},
		{"LightingTemplate.Fog:Near", KindTemplate, 10}, {"LightingTemplate.Fog:Far", KindTemplate, 11}, {"LightingTemplate.Fog:Power", KindTemplate, 16},
		{"LightingTemplate.Fog:ClipDistance", KindTemplate, 15},
		{"Ambient.Day:R", KindDay, 0}, {"Ambient.Day:G", KindDay, 1}, {"Ambient.Day:B", KindDay, 2},
		{"Ambient.Sunset:R", KindSunset, 0}, {"Ambient.Sunset:G", KindSunset, 1}, {"Ambient.Sunset:B", KindSunset, 2},
		{"Ambient.Sunset:FadeIn", KindSunset, 3}, {"Ambient.Sunset:FadeOut", KindSunset, 4},
		{"Ambient.Night:R", KindNight, 0}, {"Ambient.Night:G", KindNight, 1}, {"Ambient.Night:B", KindNight, 2},
		{"Ambient.Sunrise:R", KindSunrise, 0}, {"Ambient.Sunrise:G", KindSunrise, 1}, {"Ambient.Sunrise:B", KindSunrise, 2},
		{"Ambient.Sunrise:FadeIn", KindSunrise, 3}, {"Ambient.Sunrise:FadeOut", KindSunrise, 4},
		{"Ambient:Enabled", KindEnabled, 0},
	};
	for (const Item& i : items) map[Lower(i.Key)] = { i.Kind, i.Id };
	return map;
}

// "true" / "false" / a number (like the NVR swapper). False if the text is none of those.
bool ParseValue(const std::string& asText, float& arOut) {
	std::string l = Lower(asText);
	if (l == "true") { arOut = 1.0f; return true; }
	if (l == "false") { arOut = 0.0f; return true; }
	if (l.empty()) return false;
	char* end = nullptr;
	double v = strtod(l.c_str(), &end);
	if (end == l.c_str() || *end != 0) return false;
	arOut = (float)v;
	return true;
}

inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }

bool SameStack(const std::vector<std::string>& a, const std::vector<std::string>& b) {
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); i++) if (Lower(a[i]) != Lower(b[i])) return false;
	return true;
}

bool IsStringSetting(const std::string& asSection, const std::string& asKey) {
	return TheSettingManager->GetSettingType(asSection.c_str(), asKey.c_str()) == SettingManager::Configuration::NodeType::String;
}

std::string GetStringSetting(const std::string& asSection, const std::string& asKey) {
	char value[512];
	TheSettingManager->GetSettingS(asSection.c_str(), asKey.c_str(), value, sizeof(value));
	return value;
}

// String NVR settings (e.g. Shaders.Lut.Main File) switch like bools: set when different. True if it was set.
bool ApplyStringSetting(const std::string& asSection, const std::string& asKey, const std::string& asValue) {
	if (asValue.empty() || asValue.size() >= 512 || GetStringSetting(asSection, asKey) == asValue) return false;
	std::string copy = asValue;
	TheSettingManager->SetSettingS(asSection.c_str(), asKey.c_str(), &copy[0]);
	return true;
}

}

static NVSEConsoleInterface* gConsole = nullptr;

void LocationManager::SetConsoleInterface(NVSEConsoleInterface* apConsole) {
	gConsole = apConsole;
}

bool LocationManager::RunConsoleLine(const char* asLine) {
	return gConsole && gConsole->RunScriptLine && gConsole->RunScriptLine(asLine, nullptr);
}

bool LocationManager::CanGoTo() {
	return gConsole && gConsole->RunScriptLine;
}

/*
* Interior cells and worldspaces of the load order by editor ID, built once (the load order does not change at runtime).
* The plugin is the file whose mod index is the top byte of the form ID ("?" for 0xFF / unknown indexes).
*/
void LocationManager::BuildInstalledIndex() {
	InstalledBuilt = true;
	if (!DataHandler) return;
	auto timer = TimeLogger();

	std::unordered_map<UInt8, std::string> plugins;
	for (TList<ModInfo>::Iterator Itr = DataHandler->modList.modInfoList.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
		if (Itr.Get()->modIndex != 0xFF) plugins[Itr.Get()->modIndex] = Itr.Get()->name;
	}
	auto pluginOf = [&](TESForm* apForm) -> std::string {
		auto it = plugins.find((UInt8)(apForm->refID >> 24));
		return it != plugins.end() ? it->second : "?";
	};

	unsigned interiors = 0, worldspaces = 0;
	NiTArray<TESObjectCELL*>& cells = DataHandler->cellArray;
	for (UInt16 i = 0; i < cells.end && cells.data; i++) {
		TESObjectCELL* cell = cells.data[i];
		if (!cell || !cell->IsInterior()) continue;
		const char* name = ((TESForm*)cell)->GetEditorName();
		if (!name || !*name) continue;
		InstalledInfo info;
		info.Form = cell;
		info.Plugin = pluginOf((TESForm*)cell);
		if (Installed.emplace(Lower(name), info).second) interiors++;
	}
	for (TList<TESWorldSpace>::Iterator Itr = DataHandler->worldSpaceList.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
		TESForm* ws = (TESForm*)Itr.Get();
		const char* name = ws->GetEditorName();
		if (!name || !*name) continue;
		InstalledInfo info;
		info.Form = ws;
		info.Worldspace = true;
		info.Plugin = pluginOf(ws);
		if (Installed.emplace(Lower(name), info).second) worldspaces++;
	}
	Logger::Log("[Locations] installed index: %u interiors, %u worldspaces, %u ms", interiors, worldspaces, (unsigned)timer.LogTime("LocationManager::InstalledIndex"));
}

const LocationManager::InstalledInfo* LocationManager::FindInstalled(const std::string& asEditorId) {
	if (!EnsureInit()) return nullptr;
	if (!InstalledBuilt) BuildInstalledIndex();
	auto it = Installed.find(Lower(asEditorId));
	return it != Installed.end() ? &it->second : nullptr;
}

bool LocationManager::IsWorldSpace(const char* asEditorId) {
	const InstalledInfo* info = FindInstalled(asEditorId);
	return info && info->Worldspace;
}

bool LocationManager::RequestGoTo(const std::string& asEditorId) {
	if (!CanGoTo()) { GoResult = "NVSE console interface not available"; return false; }
	bool bad = asEditorId.empty();
	for (char c : asEditorId) if ((unsigned char)c <= ' ' || c == ';' || c == '"') bad = true;
	if (bad) { GoResult = "invalid editor ID"; return false; }
	PendingGo = asEditorId;
	GoFrames = 0;
	GoResult = "queued: " + asEditorId;
	return true;
}

// A cell inside the worldspace to land in: the middle of its world map's usable area (cow 0 0 is often void or
// empty in mod and DLC worldspaces), else the middle of its cell bounds, else 0,0.
static const char* WorldspaceEntryCell(TESWorldSpace* ws, int& x, int& y) {
	x = 0; y = 0;
	if (!ws) return "no data, 0,0";
	const TESWorldSpace::MapData& m = ws->mapData;
	if (m.cellNWCoordinates.X != 0 || m.cellNWCoordinates.Y != 0 || m.cellSECoordinates.X != 0 || m.cellSECoordinates.Y != 0) {
		x = ((int)m.cellNWCoordinates.X + (int)m.cellSECoordinates.X) / 2;
		y = ((int)m.cellNWCoordinates.Y + (int)m.cellSECoordinates.Y) / 2;
		return "middle of the map's usable area";
	}
	if (ws->min.X != 0.0f || ws->min.Y != 0.0f || ws->max.X != 0.0f || ws->max.Y != 0.0f) {
		// NAM0/NAM9 are world units; a cell is 4096 units
		x = (int)floorf((ws->min.X + ws->max.X) * 0.5f / 4096.0f);
		y = (int)floorf((ws->min.Y + ws->max.Y) * 0.5f / 4096.0f);
		return "middle of the cell bounds";
	}
	return "no data, 0,0";
}

void LocationManager::RunPendingGo() {
	if (PendingGo.empty()) return;
	if (!CanGoTo() || !Player || !Player->parentCell || !InterfaceManager || !InterfaceManager->IsActive(Menu::MenuType::kMenuType_None)) return;
	if (++GoFrames < 3) return;	// let the NVR menu finish closing
	std::string id = PendingGo;
	PendingGo.clear();
	char cmd[512];
	bool ok;
	const InstalledInfo* info = FindInstalled(id);
	if (info) {	// known: pick the command directly
		if (info->Worldspace) {
			int x = 0, y = 0;
			const char* from = WorldspaceEntryCell((TESWorldSpace*)info->Form, x, y);
			Logger::Log("[Presets] worldspace '%s': entry cell %d,%d (%s)", id.c_str(), x, y, from);
			snprintf(cmd, sizeof(cmd), "cow %s %d %d", id.c_str(), x, y);
		}
		else snprintf(cmd, sizeof(cmd), "coc %s", id.c_str());
		ok = gConsole->RunScriptLine(cmd, nullptr);
	} else {	// not in the index: coc, then cow
		snprintf(cmd, sizeof(cmd), "coc %s", id.c_str());
		ok = gConsole->RunScriptLine(cmd, nullptr);
		if (!ok) {	// not a cell: try it as a worldspace
			Logger::Log("[Presets] '%s' failed, trying cow", cmd);
			snprintf(cmd, sizeof(cmd), "cow %s 0 0", id.c_str());
			ok = gConsole->RunScriptLine(cmd, nullptr);
		}
	}
	Logger::Log("[Presets] ran '%s' -> %s", cmd, ok ? "ok" : "failed");
	GoResult = std::string(cmd) + (ok ? " (sent)" : " (failed)");
}

#ifdef NVR_DEV
void RegisterLocationTests();	// dev build only (LocationTests.cpp)
#endif

void LocationManager::Initialize() {
	Logger::Log("Starting the Locations manager...");
	TheLocationManager = new LocationManager();
#ifdef NVR_DEV
	RegisterLocationTests();
#endif
}

void LocationManager::Log(const char* aMessage, ...) {
	if (!TheSettingManager->SettingsMain.Locations.DebugLog) return;
	char buffer[1024];
	va_list args;
	va_start(args, aMessage);
	vsnprintf(buffer, sizeof(buffer), aMessage, args);
	va_end(args);
	Logger::Log("[Locations] %s", buffer);
}

/*
* Runs once, when the game data is there (first frame or first PositionPlayer call).
*/
bool LocationManager::EnsureInit() {
	if (Initialized) return true;
	if (InitFailed || !DataHandler || !Player || !Tes) return false;

	auto timer = TimeLogger();
	Initialized = true;

	for (TList<ModInfo>::Iterator Itr = DataHandler->modList.modInfoList.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
		if (!_stricmp(Itr.Get()->name, "Cartographer.esp")) { Status.CartographerEsp = true; break; }
	}
	if (Status.CartographerEsp) {
		Status.Warning = "Cartographer.esp is loaded. Locations stays off so the two don't fight. Disable Cartographer.esp to use the built-in version.";
		Logger::Log("[Locations] %s", Status.Warning.c_str());
		return true;
	}

	Config.Load("Data", [](const std::string& asMessage) { Logger::Log("[Locations] %s", asMessage.c_str()); });
	Status.ConfigLoadMs = (unsigned)timer.LogTime("LocationManager::Init");
	Logger::Log("[Locations] Ready (%u ms).", Status.ConfigLoadMs);

	ImageSpace = (TESImageSpace*)DataHandler->CreateForm(kFormTypeImageSpace);
	Template = (BGSLightingTemplate*)DataHandler->CreateForm(kFormTypeLightingTemplate);
	if (!ImageSpace || !Template) {
		Logger::Log("[Locations] Could not create the image space / lighting template, interior lighting is off.");
		ImageSpace = nullptr;
		Template = nullptr;
	}
	return true;
}

bool LocationManager::Active() {
	if (!EnsureInit()) return false;
	Status.Enabled = !Status.CartographerEsp;	// always on, no switch; Cartographer.esp takes over when loaded
	return Status.Enabled;
}

void* LocationManager::TargetForm(TESObjectCELL* apCell) {
	if (!apCell) return nullptr;
	return apCell->IsInterior() ? (void*)apCell : (void*)apCell->worldSpace;
}

LocationManager::Target LocationManager::GetTarget(TESObjectCELL* apCell) {
	Target t;
	t.Form = TargetForm(apCell);
	if (!t.Form) return t;
	t.Interior = apCell->IsInterior();
	t.BehaveAsExterior = t.Interior && (apCell->flags0 & TESObjectCELL::kFlags0_BehaveLikeExterior);
	const char* name = ((TESForm*)t.Form)->GetEditorName();
	t.Name = name ? name : "";
	return t;
}

/* ---------------------------------------------------------------- entry points */

void LocationManager::OnDestination(TESObjectCELL* apCell) {
	if (!Active()) return;
	void* form = TargetForm(apCell);
	if (!form || form == LastTarget) return;
	HookFrom = LastTarget;
	Apply(apCell, true);
	HookTarget = form;
	HookTick = GetTickCount64();
}

void LocationManager::Update() {
	if (!Active()) {
		if (LightCell) RestoreLighting();
		return;
	}
	// Baseline for "values changed in the menu" (weather preset save), taken when a menu window opens.
	const bool menuOpen = TheGameMenuManager && TheGameMenuManager->Enabled;
	if (menuOpen && !MenuWasOpen) TakeEditBaseline();
	MenuWasOpen = menuOpen;
	// unsaved preset edits are only shown while the menu is open
	while (!menuOpen && !Previews.empty()) EndPreview(std::string(Previews.begin()->second.Path));

	TESObjectCELL* cell = Player ? Player->parentCell : nullptr;
	if (!cell) return;

	// Fallback: the location changed without going through the PositionPlayer hooks.
	void* form = TargetForm(cell);
	if (HookTarget) {
		// The hook already applied the destination. The player is still in the old location until the load
		// finishes; don't switch back to it (and then forward again). Give up after a minute (load cancelled).
		const bool waiting = form == HookFrom && GetTickCount64() - HookTick < 60000;
		if (form == HookTarget || !waiting) HookTarget = HookFrom = nullptr;
		if (waiting) form = nullptr;
	}
	if (form && form != LastTarget) {
		Log("location changed without a hook, applying now");
		Apply(cell, true);
	}
	// Weather layer: the sky's weather changed (or the layer was switched on/off). Not while a hook-applied load is
	// pending (the target is already the destination, the sky still the old one).
	else if (!HookTarget && LastTarget && CurrentTarget.Form == LastTarget) {
		if (WantedWeather(CurrentTarget) != LastWeather) ApplyWeatherLayer();
		else if (SlotModeWanted(CurrentTarget) != SlotMode) ApplyWeatherLayer(true);	// TimeSlots switched on/off
	}

	unsigned long long now = GetTickCount64();
	float dt = LastTick ? (now - LastTick) / 1000.0f : 0.0f;
	LastTick = now;

	// The last write of a blend is rebuilt by the next FlushPendingReload, so the cost is logged one frame later.
	if (BlendStatsPending && !Blending) {
		BlendStatsPending = false;
		SettingManager* sm = TheSettingManager;
		UInt32 reloads = sm->ReloadCount - BlendStartReloads;
		double ms = sm->ReloadMsTotal - BlendStartMs;
		UInt32 fast = sm->FastCount - BlendStartFast, updates = sm->UpdateCount - BlendStartUpdates;
		double ums = sm->UpdateMsTotal - BlendStartUpdateMs;
		Log("blend cost: %zu value(s) over %.2f s, %u settings rebuild(s), %.3f ms total, avg %.3f ms, max %.3f ms; %u fast write(s), %u effect update pass(es), %.3f ms total, avg %.3f ms, max %.3f ms (BlendHz %g)",
			BlendValueCount, BlendElapsed, reloads, ms, reloads ? ms / reloads : 0.0, sm->ReloadMsMax, fast, updates, ums, updates ? ums / updates : 0.0, sm->UpdateMsMax, sm->SettingsMain.Locations.BlendHz);
	}

	const bool wasBlending = Blending;
	if (Blending) {
		bool stepped = false;
		if (BlendMode == BlendWeatherGame) {
			// Follow the sky's own transition (Sky::fCurrentWeatherPct, 0xF4: rises to 1 over the transition, 1 when
			// there is none). It may still read 1 for a frame or two after the weather pointer changed; if it never
			// drops below 1 the game switched instantly, and BlendSeconds is used instead. Out of range: same.
			float pct = (Tes && Tes->sky) ? Tes->sky->weatherPercent : -1.0f;
			if (pct >= 0.0f && pct < 1.0f) {
				TransitionSeen = true;
				if (pct > BlendT) BlendT = pct;
				stepped = true;
				// A transition that stops moving (seen after a load: the percent held all session until a menu
				// opened) would leave the old look mixed in. After 5 s without movement, finish on BlendSeconds.
				if (fabsf(pct - TransitionLastPct) > 1e-5f) { TransitionLastPct = pct; TransitionStill = 0.0f; }
				else if ((TransitionStill += dt) > 5.0f) {
					Log("weather blend: the sky's transition stopped at %.3f for 5 s, finishing on BlendSeconds", pct);
					BlendMode = BlendWeatherSeconds;
					stepped = false;
				}
			}
			else if (pct >= 1.0f && pct <= 1.001f && (TransitionSeen || ++TransitionWait <= 3)) {
				if (TransitionSeen) BlendT = 1.0f;
				stepped = true;
			}
			else {
				Log("weather blend: the sky's transition gives no progress (%.3f), using BlendSeconds", pct);
				BlendMode = BlendWeatherSeconds;
			}
		}
		if (!stepped) {
			float seconds = BlendMode == BlendLocation ? TheSettingManager->SettingsMain.Locations.BlendSeconds : TheSettingManager->SettingsMain.WeatherPresets.BlendSeconds;
			BlendT += seconds > 0.001f ? dt / seconds : 1.0f;
		}
		if (BlendT >= 1.0f) { BlendT = 1.0f; Blending = false; }
		BlendElapsed += dt;
		BlendWriteAccum += dt;
		// Each NVR write costs one full settings rebuild (FlushPendingReload), so write at BlendHz, not every
		// frame. The final value is always written. Lighting/fog are plain field writes and stay per frame.
		float hz = TheSettingManager->SettingsMain.Locations.BlendHz;
		bool writeNvr = !Blending || hz <= 0.0f || BlendWriteAccum >= 1.0f / hz;
		if (writeNvr) BlendWriteAccum = 0.0f;
		StepBlend(writeNvr);
	}
	if (SlotMode) UpdateSlots(dt, wasBlending && !Blending);
	Status.WeatherBlending = Blending && BlendMode != BlendLocation;
	Status.WeatherFollowsGame = BlendMode == BlendWeatherGame;
	Status.WeatherBlendT = Status.WeatherBlending ? BlendT : 1.0f;

	UpdateAmbientCycle();

	if (RefreshPending && LightCell == cell) {
		RefreshPending = false;
		RefreshImageSpace();
	}
}

void LocationManager::Reload() {
	if (!Active()) return;
	Log("reload");
	Previews.clear();	// the files are read again; an open editor puts its unsaved text back
	Config.Load("Data", [](const std::string& asMessage) { Logger::Log("[Locations] %s", asMessage.c_str()); });
	for (int i = 0; i < FeatureCount; i++) HaveLastStack[i] = false;
	LastTarget = nullptr;
	HookTarget = HookFrom = nullptr;
	TESObjectCELL* cell = Player ? Player->parentCell : nullptr;
	if (cell) Apply(cell, false);
}

/* ---------------------------------------------------------------- applying */

void LocationManager::Apply(TESObjectCELL* apCell, bool abInstant) {
	Target t = GetTarget(apCell);
	if (!t.Form) return;
	auto timer = TimeLogger();

	SnapshotSlots();
	LastTarget = t.Form;
	CurrentTarget = t;
	Status.Target = t.Name;
	Status.Interior = t.Interior;
	BlendMode = BlendLocation;
	Blending = !abInstant && TheSettingManager->SettingsMain.Locations.BlendSeconds > 0.0f;
	BlendT = Blending ? 0.0f : 1.0f;
	NvrBlends.clear();
	SetWeatherState(t);
	Log("destination %s (%s)%s%s", t.Name.c_str(), t.Interior ? "interior" : "exterior", Status.Weather.empty() ? "" : ", weather ", Status.Weather.c_str());

	// Per-phase times, so the next slow door can be pinned on one feature.
	using Clock = std::chrono::steady_clock;
	auto ms = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<float, std::milli>(b - a).count(); };
	auto t0 = Clock::now();
	ApplyNVR(t, abInstant);
	auto t1 = Clock::now();
	ApplyLighting(apCell, t, abInstant);
	auto t2 = Clock::now();
	ApplyFog(t, abInstant);
	auto t3 = Clock::now();
	ApplyGameSettings(t);
	auto t4 = Clock::now();
	Log("phases: NVR %.2f ms, Lighting %.2f ms, Fog %.2f ms, GameSettings %.2f ms", ms(t0, t1), ms(t1, t2), ms(t2, t3), ms(t3, t4));

	Status.Keywords.clear();
	for (int i = 0; i < FeatureCount; i++)
		for (auto& k : Status.Features[i].keywords)
			if (std::find(Status.Keywords.begin(), Status.Keywords.end(), k) == Status.Keywords.end()) Status.Keywords.push_back(k);

	RefreshPending = true;
	float applyMs = timer.LogTime("Locations::Apply");
	Log("applied in %.2f ms", applyMs);
	int applied = 0;
	for (int i = 0; i < FeatureCount; i++) if (Status.Applied[i]) applied += (int)Status.Features[i].values.size();
	CellProfiler::OnLocationsApply(applyMs, applied);
}

/*
* Resolves a feature for the target and stores it in the status. Returns false if there is nothing to apply
* (feature off, no default preset) or the preset stack is the same as the last one applied.
*/
static bool ResolveFeature(LocationConfig& aConfig, LocationStatus& aStatus, Feature aeFeature, const std::string& asTarget, bool abInterior,
	std::vector<std::string>& arLastStack, bool& arHaveLast, bool abSkipSame, const std::vector<std::string>& aExtra = std::vector<std::string>()) {
	Resolution r = Resolve(aConfig, aeFeature, asTarget, abInterior, aExtra);
	aStatus.Features[aeFeature] = r;
	aStatus.Applied[aeFeature] = false;
	if (!r.valid) { arHaveLast = false; return false; }
	if (abSkipSame && arHaveLast && SameStack(arLastStack, r.stack)) return false;
	arLastStack = r.stack;
	arHaveLast = true;
	return true;
}

void LocationManager::ApplyNVR(const Target& aTarget, bool abInstant) {
	if (SlotModeWanted(aTarget)) {	// time slots: the slot track drives the NVR values
		StartSlotTrack();
		return;
	}
	if (SlotMode) {
		SlotMode = false;
		SlotKeys.clear();
		SlotIndex.clear();
		HaveLastStack[FeatureNVR] = false;
		SetSlotStatus();
	}
	if (!ResolveFeature(Config, Status, FeatureNVR, aTarget.Name, aTarget.Interior, LastStack[FeatureNVR], HaveLastStack[FeatureNVR], true, WeatherNames)) {
		Log("NVR: %s", Status.Features[FeatureNVR].valid ? "same presets, nothing to do" : Status.Features[FeatureNVR].reason.c_str());
		if (!Status.Features[FeatureNVR].valid) RestoreExtras(Resolution());	// no presets here: the user's own values come back
		return;
	}
	const Resolution& r = Status.Features[FeatureNVR];
	NoteExtras(r);
	const std::vector<ResolvedValue> values = WithRestores(r);
	std::vector<SettingChange> changes;
	unsigned strings = 0;
	for (const ResolvedValue& v : values) {
		NotePresetKey(v.section, v.key);
		if (IsStringSetting(v.section, v.key)) { strings += ApplyStringSetting(v.section, v.key, v.value); continue; }
		float value;
		if (!ParseValue(v.value, value)) continue;
		int type = TheSettingManager->GetSettingType(v.section.c_str(), v.key.c_str());
		if (type < 0) continue;	// not an NVR setting
		if (!PresetOverrideLogged && TheSettingManager->IsPresetOverridden(v.section.c_str(), v.key.c_str())) {
			PresetOverrideLogged = true;
			Log("NVR: %s.%s is also set by the Performance preset; the preset wins while it is on", v.section.c_str(), v.key.c_str());
		}
		float current = TheSettingManager->GetSettingF(v.section.c_str(), v.key.c_str());
		if (current == value) continue;
		if (Blending && type == SettingManager::Configuration::NodeType::Float) NvrBlends.push_back({ v.section, v.key, current, value });
		else changes.push_back({ v.section, v.key, value });
	}
	UInt32 count = TheSettingManager->SetSettingBatch(changes);
	Status.Applied[FeatureNVR] = true;
	const size_t restored = values.size() - r.values.size();
	ForgetRestored(r);
	Log("NVR: %zu preset(s), %u value(s) set, %u text value(s) set, %zu blending, %zu own value(s) restored", r.stack.size(), count, strings, NvrBlends.size(), restored);
	if (Blending && !NvrBlends.empty()) {	// cost of this blend is logged when it ends (Update)
		BlendStatsPending = true;
		BlendValueCount = NvrBlends.size();
		BlendElapsed = BlendWriteAccum = 0.0f;
		BlendStartReloads = TheSettingManager->ReloadCount;
		BlendStartMs = TheSettingManager->ReloadMsTotal;
		BlendStartFast = TheSettingManager->FastCount;
		BlendStartUpdates = TheSettingManager->UpdateCount;
		BlendStartUpdateMs = TheSettingManager->UpdateMsTotal;
		TheSettingManager->ReloadMsMax = 0.0f;
		TheSettingManager->UpdateMsMax = 0.0f;
	}
}

void LocationManager::ApplyLighting(TESObjectCELL* apCell, const Target& aTarget, bool abInstant) {
	Status.LightingNote.clear();
	Status.Applied[FeatureLighting] = false;
	const FeatureConfig& fc = Config.Features[FeatureLighting];

	const char* skip = nullptr;
	if (!fc.Active()) skip = "off";
	else if (!ImageSpace || !Template) skip = "forms could not be created";
	else if (!aTarget.Interior) skip = "exterior";
	else if (aTarget.BehaveAsExterior) skip = "cell behaves as exterior";
	else if (std::find(fc.Excludes.begin(), fc.Excludes.end(), Lower(aTarget.Name)) != fc.Excludes.end()) skip = "cell is excluded";
	if (skip) {
		RestoreLighting();
		Status.LightingNote = skip;
		Status.Features[FeatureLighting] = Resolution();
		Log("Lighting: %s", skip);
		return;
	}

	Resolution r = Resolve(Config, FeatureLighting, aTarget.Name, aTarget.Interior);
	Status.Features[FeatureLighting] = r;
	if (!r.valid) {
		RestoreLighting();
		Status.LightingNote = r.reason;
		Log("Lighting: %s", r.reason.c_str());
		return;
	}

	// Point only this cell at our forms; remember what it had.
	if (LightCell != apCell) {
		RestoreLighting();
		SavedImageSpace = (void*)ThisCall(kGetCellImageSpace, apCell);
		SavedTemplate = apCell->lightingTemplate;
		SavedInherit = apCell->inheritFlags;
		// Seed our forms with what the cell shows now, so keys the preset does not set keep the cell's values.
		// Forms from CreateForm start with every value at 0 (Cinematic Saturation 0 = black and white interior).
		// Called before the cell is pointed at our image space, so this is the cell's own or the default interior one.
		TESImageSpace* usable = (TESImageSpace*)ThisCall(kGetUsableImageSpace, apCell);
		if (usable && usable != ImageSpace) memcpy(ImageTraits(ImageSpace), ImageTraits(usable), 33 * sizeof(float));
		else ThisCall(kImageSpaceMakeDefault, ImageSpace);
		// Lighting: per field, like TESObjectCELL::GetDataAmbient / GetFogNear etc.: the template's value when its inherit bit is set
		// and the cell has a template, else the cell's own INTERIOR_DATA. Bits 0x1..0x100 = ambient, directional, fog color, fog near,
		// fog far, directional rotation (XY and Z), directional fade, clip distance, fog power.
		LightingData* own = (LightingData*)apCell->lighting;
		LightingData* tmpl = SavedTemplate ? TemplateData((BGSLightingTemplate*)SavedTemplate) : nullptr;
		auto from = [&](unsigned aiBit) { return (tmpl && (SavedInherit & aiBit)) ? tmpl : own; };
		LightingData* dst = TemplateData(Template);
		if (LightingData* s = from(0x1))   memcpy(dst->Ambient, s->Ambient, 4);
		if (LightingData* s = from(0x2))   memcpy(dst->Directional, s->Directional, 4);
		if (LightingData* s = from(0x4))   memcpy(dst->Fog, s->Fog, 4);
		if (LightingData* s = from(0x8))   dst->FogNear = s->FogNear;
		if (LightingData* s = from(0x10))  dst->FogFar = s->FogFar;
		if (LightingData* s = from(0x20))  { dst->DirectionalXY = s->DirectionalXY; dst->DirectionalZ = s->DirectionalZ; }
		if (LightingData* s = from(0x40))  dst->DirectionalFade = s->DirectionalFade;
		if (LightingData* s = from(0x80))  dst->FogClip = s->FogClip;
		if (LightingData* s = from(0x100)) dst->FogPower = s->FogPower;
		ThisCall(kSetCellImageSpace, apCell, ImageSpace);
		apCell->lightingTemplate = Template;
		apCell->inheritFlags |= kInheritAll;
		LightCell = apCell;
	}

	// Current values are the blend start; the targets start as the current values so keys the preset doesn't set stay as they are.
	float* traits = ImageTraits(ImageSpace);
	for (int i = 0; i < 33; i++) ImgFrom[i] = ImgTo[i] = traits[i];
	for (int i = 1; i <= 16; i++) TmplFrom[i] = TmplTo[i] = GetTemplateTrait(Template, i);

	bool cycle = false;
	const auto& map = TraitMap();
	for (const ResolvedValue& v : r.values) {
		auto it = map.find(Lower(v.section + ":" + v.key));
		if (it == map.end()) continue;
		float value;
		if (!ParseValue(v.value, value)) continue;
		const TraitRef& ref = it->second;
		switch (ref.Kind) {
		case KindImage:
			// JIP divides the tint color traits by 255.
			ImgTo[ref.Id] = ((ref.Id >= 21 && ref.Id <= 23) || (ref.Id >= 29 && ref.Id <= 31)) ? value / 255.0f : value;
			break;
		case KindTemplate:	TmplTo[ref.Id] = value; break;
		case KindDay:		Day[ref.Id] = value; break;
		case KindSunset:	Sunset[ref.Id] = value; break;
		case KindNight:		Night[ref.Id] = value; break;
		case KindSunrise:	Sunrise[ref.Id] = value; break;
		case KindEnabled:	cycle = value != 0.0f; break;
		}
	}
	CycleOn = cycle;

	if (!Blending) {
		WriteLightingTargets(1.0f);
	}
	Status.Applied[FeatureLighting] = true;
	Log("Lighting: %zu preset(s), ambient cycle %s", r.stack.size(), cycle ? "on" : "off");
}

void LocationManager::ApplyFog(const Target& aTarget, bool abInstant) {
	Status.Applied[FeatureFog] = false;
	if (aTarget.Interior) {	// the swapper ignores interiors
		Status.Features[FeatureFog] = Resolution();
		return;
	}
	if (!ResolveFeature(Config, Status, FeatureFog, aTarget.Name, false, LastStack[FeatureFog], HaveLastStack[FeatureFog], true)) {
		Log("Fog: %s", Status.Features[FeatureFog].valid ? "same presets, nothing to do" : Status.Features[FeatureFog].reason.c_str());
		return;
	}
	static const char* keys[4] = { "weather.fog:distancedaynear", "weather.fog:distancedayfar", "weather.fog:distancenightnear", "weather.fog:distancenightfar" };
	const Resolution& r = Status.Features[FeatureFog];

	// Weather fog distances are fogDistance[0..3] at 0x0F0 of TESWeather (JIP trait ids 15-18).
	TESWeather* first = nullptr;
	for (TList<TESWeather>::Iterator Itr = DataHandler->weathers.Begin(); !Itr.End() && Itr.Get(); ++Itr) { first = Itr.Get(); break; }
	for (int i = 0; i < 4; i++) {
		FogSet[i] = false;
		FogFrom[i] = first ? ((float*)((UInt8*)first + 0xF0))[i] : 0.0f;
	}
	for (const ResolvedValue& v : r.values) {
		std::string key = Lower(v.section + ":" + v.key);
		for (int i = 0; i < 4; i++) {
			float value;
			if (key == keys[i] && ParseValue(v.value, value)) { FogTo[i] = value; FogSet[i] = true; }
		}
	}
	if (!Blending) WriteFog(1.0f);
	Status.Applied[FeatureFog] = true;
	Log("Fog: %zu preset(s)", r.stack.size());
}

void LocationManager::ApplyGameSettings(const Target& aTarget) {
	Status.Applied[FeatureGameSettings] = false;
	if (!ResolveFeature(Config, Status, FeatureGameSettings, aTarget.Name, aTarget.Interior, LastStack[FeatureGameSettings], HaveLastStack[FeatureGameSettings], true)) {
		Log("GameSettings: %s", Status.Features[FeatureGameSettings].valid ? "same presets, nothing to do" : Status.Features[FeatureGameSettings].reason.c_str());
		return;
	}
	const Resolution& r = Status.Features[FeatureGameSettings];
	void* collection = *(void**)kGameSettingCollection;
	if (!collection) return;
	typedef bool(__thiscall* GetSettingFn)(void*, const char*, void**);
	typedef void* (__cdecl* AllocFn)(size_t);

	UInt32 count = 0;
	for (const ResolvedValue& v : r.values) {
		if (v.key.empty() || v.value.empty()) continue;
		GameSetting* setting = nullptr;
		if (!((GetSettingFn)kGetGameSetting)(collection, v.key.c_str(), (void**)&setting) || !setting) continue;
		char type = setting->Name ? setting->Name[0] : v.key[0];
		float value;
		switch (type) {
		case 'b': case 'i': case 'u': case 'c': case 'f':
			if (!ParseValue(v.value, value)) break;
			if (type == 'f') setting->fValue = value;
			else if (type == 'b') setting->iValue = value != 0.0f ? 1 : 0;
			else setting->iValue = (int)value;
			count++;
			break;
		case 's': case 'S': {
			size_t len = v.value.size();
			char* text = (char*)((AllocFn)kFormHeapAllocate)(len + 1);
			if (!text) break;
			memcpy(text, v.value.c_str(), len + 1);
			setting->pValue = text;	// the old string is left alone, like xNVSE's SetStringSetting
			count++;
			break;
		}
		}
	}
	Status.Applied[FeatureGameSettings] = true;
	Log("GameSettings: %zu preset(s), %u value(s) set", r.stack.size(), count);
}

/* ---------------------------------------------------------------- extra keys */

/*
* Values a preset sets that the default preset doesn't list (Resolution "extra"). Before Locations first writes one,
* the user's own value is remembered; once no preset sets it, that value is written back.
*/
void LocationManager::NoteExtras(const Resolution& aRes) {
	for (const ResolvedValue& v : aRes.values) {
		if (!v.extra) continue;
		std::string id = Lower(v.section + ":" + v.key);
		if (ExtraOwned.count(id)) continue;
		int type = TheSettingManager->GetSettingType(v.section.c_str(), v.key.c_str());
		if (type < 0) continue;
		char own[512];
		if (!TheSettingManager->Config.GetValue(v.section.c_str(), v.key.c_str(), own)) continue;
		ExtraOwned[id] = { v.section, v.key, own, type };
	}
}

// The resolution's values plus the own value of every remembered extra key it no longer sets.
std::vector<ResolvedValue> LocationManager::WithRestores(const Resolution& aRes) const {
	std::vector<ResolvedValue> out = aRes.values;
	if (ExtraOwned.empty()) return out;
	std::unordered_set<std::string> present;
	for (const ResolvedValue& v : aRes.values) present.insert(Lower(v.section + ":" + v.key));
	for (const auto& kv : ExtraOwned) {
		if (present.count(kv.first)) continue;
		ResolvedValue v;
		v.section = kv.second.Section;
		v.key = kv.second.Key;
		v.value = kv.second.Value;
		v.source = "(your setting)";
		v.extra = true;
		out.push_back(v);
	}
	return out;
}

// After the restores were written: the keys this resolution doesn't set are the user's again.
void LocationManager::ForgetRestored(const Resolution& aRes) {
	std::unordered_set<std::string> present;
	for (const ResolvedValue& v : aRes.values) present.insert(Lower(v.section + ":" + v.key));
	for (auto it = ExtraOwned.begin(); it != ExtraOwned.end();) {
		if (present.count(it->first)) ++it;
		else it = ExtraOwned.erase(it);
	}
}

// Writes every remembered own value back now (no presets apply here).
void LocationManager::RestoreExtras(const Resolution& aRes) {
	if (ExtraOwned.empty()) return;
	std::vector<SettingChange> changes;
	for (const ResolvedValue& v : WithRestores(aRes)) {
		if (IsStringSetting(v.section, v.key)) { ApplyStringSetting(v.section, v.key, v.value); continue; }
		float value;
		if (ParseValue(v.value, value)) changes.push_back({ v.section, v.key, value });
	}
	TheSettingManager->SetSettingBatch(changes);
	ForgetRestored(aRes);
}

/* ---------------------------------------------------------------- weather layer */

void* LocationManager::WantedWeather(const Target& aTarget) {
	if (!TheSettingManager->SettingsMain.WeatherPresets.Enabled || !aTarget.Form || aTarget.Interior) return nullptr;	// interiors have no weather
	return (Tes && Tes->sky) ? (void*)Tes->sky->firstWeather : nullptr;
}

void LocationManager::SetWeatherState(const Target& aTarget) {
	TESWeather* weather = (TESWeather*)WantedWeather(aTarget);
	LastWeather = weather;
	const char* id = weather ? ((TESForm*)weather)->GetEditorName() : nullptr;
	Status.WeatherLayerOn = TheSettingManager->SettingsMain.WeatherPresets.Enabled && aTarget.Form && !aTarget.Interior;
	Status.Weather = id ? id : "";
	Status.WeatherPlugin.clear();
	if (weather && DataHandler) {
		UInt8 index = (UInt8)(((TESForm*)weather)->refID >> 24);
		for (TList<ModInfo>::Iterator Itr = DataHandler->modList.modInfoList.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
			if (Itr.Get()->modIndex == index && index != 0xFF) { Status.WeatherPlugin = Itr.Get()->name; break; }
		}
		if (Status.WeatherPlugin.empty()) Status.WeatherPlugin = "?";
	}
	WeatherNames = WeatherPresetNames(Config, FeatureNVR, Status.Weather, aTarget.Name);
	Status.WeatherPresets = WeatherNames;
	// Location slot presets (<preset>_<slot> next to a preset of this location's stack): checked once per location, not per frame.
	LocationSlots = aTarget.Form && HasLocationSlotPresets(Config, FeatureNVR, aTarget.Name, aTarget.Interior);
	Status.LocationTopPreset = aTarget.Form ? LocationTopPreset(Config, FeatureNVR, aTarget.Name, aTarget.Interior) : std::string();
	SetSlotStatus();
}

/*
* Lighting and fog keep blending to their targets, starting from where they are now (a fresh BlendT = 0 would
* otherwise jump them back to their old start). NVR blends are written at the current point, so ApplyNVR reads
* them as the new start values.
*/
void LocationManager::RebaseBlend() {
	if (Blending) for (const NvrBlend& b : NvrBlends) TheSettingManager->SetSettingFast(b.Section.c_str(), b.Key.c_str(), Lerp(b.From, b.To, BlendT));
	for (int i = 0; i < 33; i++) ImgFrom[i] = Lerp(ImgFrom[i], ImgTo[i], BlendT);
	for (int i = 1; i <= 16; i++) TmplFrom[i] = Lerp(TmplFrom[i], TmplTo[i], BlendT);
	for (int i = 0; i < 4; i++) FogFrom[i] = Lerp(FogFrom[i], FogTo[i], BlendT);
}

void LocationManager::ApplyWeatherLayer(bool abForce) {
	const Target& t = CurrentTarget;
	std::vector<std::string> oldNames = WeatherNames;
	const std::string oldWeather = Status.Weather;
	SnapshotSlots();
	SetWeatherState(t);
	Log("weather %s -> %s (%s), presets: %s", oldWeather.empty() ? "none" : oldWeather.c_str(), Status.Weather.empty() ? "none" : Status.Weather.c_str(),
		Status.WeatherPlugin.empty() ? "-" : Status.WeatherPlugin.c_str(), WeatherNames.empty() ? "none" : WeatherNames.back().c_str());
	// Same presets (e.g. neither weather has one): any running blend goes on untouched. Not with time slots: the
	// slot presets (Weather_<id>_<slot>) can differ even when the weather presets don't.
	if (!abForce && !SlotMode && !SlotModeWanted(t) && SameStack(oldNames, WeatherNames)) return;

	const auto& wp = TheSettingManager->SettingsMain.WeatherPresets;
	// No weather before and no blend running (first sky after a load, applied instant): nothing on screen to blend
	// from. The old side would be the values applied at the load-time hour, not the save's. A location blend that
	// is still running (through a door) keeps blending.
	const bool firstSky = oldWeather.empty() && !Blending;
	RebaseBlend();
	BlendMode = wp.FollowGameTransition ? BlendWeatherGame : BlendWeatherSeconds;
	const bool instant = firstSky || (!wp.FollowGameTransition && wp.BlendSeconds <= 0.0f);
	Blending = !instant;
	BlendT = Blending ? 0.0f : 1.0f;
	TransitionSeen = false;
	TransitionWait = 0;
	TransitionLastPct = -1.0f;
	TransitionStill = 0.0f;
	NvrBlends.clear();
	HaveLastStack[FeatureNVR] = false;	// re-apply every value from where it is now, even if the stack happens to match
	ApplyNVR(t, instant);
	if (!Blending) {	// lighting/fog were rebased to their current values; write them once
		if (LightCell) WriteLightingTargets(1.0f);
		if (Status.Applied[FeatureFog]) WriteFog(1.0f);
	}
}

/* ---------------------------------------------------------------- live preset edits (menu preset editor) */

void LocationManager::DropFromBlend(const std::string& asId) {
	NvrBlends.erase(std::remove_if(NvrBlends.begin(), NvrBlends.end(), [&](const NvrBlend& b) { return Lower(b.Section + ":" + b.Key) == asId; }), NvrBlends.end());
}

Preset* LocationManager::FindPreset(const std::string& asPath, int& arFeature) {
	for (int f = 0; f < FeatureCount; f++)
		for (auto& item : Config.Features[f].Presets)
			if (!_stricmp(item.second.path.c_str(), asPath.c_str())) { arFeature = f; return &item.second; }
	return nullptr;
}

void LocationManager::PreviewPreset(const std::string& asPath, const std::string& asText) {
	const std::string id = Lower(asPath);
	auto it = Previews.find(id);
	if (it != Previews.end() && it->second.Text == asText) return;
	int feature = -1;
	Preset* preset = FindPreset(asPath, feature);
	if (!preset) return;
	if (it == Previews.end()) it = Previews.emplace(id, PresetPreview{ asPath, preset->ini, std::string() }).first;
	it->second.Text = asText;
	IniFile ini;
	ini.Parse(asText);
	ReplacePreset(*preset, feature, ini);
}

void LocationManager::EndPreview(const std::string& asPath) {
	auto it = Previews.find(Lower(asPath));
	if (it == Previews.end()) return;
	const IniFile original = it->second.Original;
	Previews.erase(it);
	int feature = -1;
	if (Preset* preset = FindPreset(asPath, feature)) ReplacePreset(*preset, feature, original);
}

bool LocationManager::CommitPreview(const std::string& asPath, const std::string& asText) {
	int feature = -1;
	if (!FindPreset(asPath, feature)) return false;
	PreviewPreset(asPath, asText);
	Previews.erase(Lower(asPath));
	return true;
}

bool LocationManager::PresetActive(const std::string& asPath) {
	int feature = -1;
	const Preset* preset = FindPreset(asPath, feature);
	if (!preset) return false;
	auto in = [&](const std::vector<std::string>& aNames) {
		for (const std::string& n : aNames) if (!_stricmp(n.c_str(), preset->name.c_str())) return true;
		return false;
	};
	const Resolution& r = Status.Features[feature];
	if (r.valid && in(r.stack)) return true;
	return feature == FeatureNVR && SlotMode && (in(Status.SlotPresetsB) || in(Status.LocationSlotPresetsB));
}

// What the presets give here now. Time slots: with the presets of slot aiSlot (SlotDefs index, else no slot presets).
Resolution LocationManager::ResolveNvrNow(int aiSlot) {
	std::vector<std::string> extra = WeatherNames;
	std::string slotName;
	if (SlotMode) {
		if (aiSlot >= 0 && aiSlot < (int)SlotDefs.size()) slotName = SlotDefs[aiSlot].Name;
		const std::vector<std::string> slotNames = SlotPresetNames(Config, FeatureNVR, Status.Weather, CurrentTarget.Name, slotName);
		extra.insert(extra.end(), slotNames.begin(), slotNames.end());
	}
	return Resolve(Config, FeatureNVR, CurrentTarget.Name, CurrentTarget.Interior, extra, slotName);
}

/*
* Writes only the keys whose resolved value the new preset content changes (slot A or B), so menu edits and blends of
* other keys are left alone. A key no preset sets any more goes back to the user's own value.
*/
void LocationManager::ReplaceNvrPreset(Preset& aPreset, const IniFile& aIni) {
	typedef std::unordered_map<std::string, const ResolvedValue*> ValueMap;
	auto map = [](const Resolution& aRes) {
		ValueMap m;
		if (aRes.valid) for (const ResolvedValue& v : aRes.values) m[Lower(v.section + ":" + v.key)] = &v;
		return m;
	};
	auto find = [](const ValueMap& aMap, const std::string& asId) {
		auto it = aMap.find(asId);
		return it == aMap.end() ? nullptr : it->second;
	};

	const Resolution oldA = ResolveNvrNow(SlotA), oldB = ResolveNvrNow(SlotB);
	aPreset.ini = aIni;
	const Resolution newA = ResolveNvrNow(SlotA), newB = ResolveNvrNow(SlotB);

	const ValueMap before[2] = { map(oldA), map(oldB) }, after[2] = { map(newA), map(newB) };
	std::unordered_set<std::string> changed;
	for (int i = 0; i < 2; i++) {
		for (const auto& kv : after[i]) {
			const ResolvedValue* was = find(before[i], kv.first);
			if (!was || was->value != kv.second->value) changed.insert(kv.first);
		}
		for (const auto& kv : before[i]) if (!after[i].count(kv.first)) changed.insert(kv.first);
	}
	if (changed.empty()) return;

	NoteExtras(newA);
	NoteExtras(newB);
	const bool unsaved = TheSettingManager->hasUnsavedChanges;
	unsigned count = 0;
	for (const std::string& id : changed) {
		ResolvedValue own;	// the user's value, for a cache no preset sets the key in
		auto owned = ExtraOwned.find(id);
		if (owned != ExtraOwned.end()) { own.section = owned->second.Section; own.key = owned->second.Key; own.value = owned->second.Value; }
		const ResolvedValue* a = find(after[0], id);
		const ResolvedValue* b = find(after[1], id);
		if (!a && owned != ExtraOwned.end()) a = &own;
		if (!b && owned != ExtraOwned.end()) b = &own;
		if (!a) a = b;
		if (!b) b = a;
		if (!a) continue;	// no value anywhere: it stays as it is

		NotePresetKey(a->section, a->key);
		const int type = TheSettingManager->GetSettingType(a->section.c_str(), a->key.c_str());
		float value, valueB;
		if (type == SettingManager::Configuration::NodeType::String) count += ApplyStringSetting(a->section, a->key, a->value);
		else if (type >= 0 && ParseValue(a->value, value)) {
			DropFromBlend(id);
			if (SlotMode && type == SettingManager::Configuration::NodeType::Float) {
				if (!ParseValue(b->value, valueB)) valueB = value;
				auto it = SlotIndex.find(id);
				if (it == SlotIndex.end()) {
					SlotKey k = {};
					k.Section = a->section;
					k.Key = a->key;
					it = SlotIndex.emplace(id, SlotKeys.size()).first;
					SlotKeys.push_back(k);
				}
				SlotKey& k = SlotKeys[it->second];
				k.OldA = k.NewA = value;
				k.OldB = k.NewB = valueB;
				k.Held = false;
				value = k.Written = k.Snap = Lerp(value, valueB, TimeT);
			}
			if (TheSettingManager->GetSettingF(a->section.c_str(), a->key.c_str()) != value) {
				TheSettingManager->SetSettingF(a->section.c_str(), a->key.c_str(), value);	// one rebuild per frame (FlushPendingReload)
				count++;
			}
		}
		// the key is the user's again (time slots keep it: other slots may still need it)
		if (!SlotMode && !after[0].count(id)) ExtraOwned.erase(id);
	}
	TheSettingManager->hasUnsavedChanges = unsaved;	// preset values are not an edit of the settings file
	Status.Features[FeatureNVR] = newA;
	Status.Applied[FeatureNVR] = newA.valid;
	if (!SlotMode) LastStack[FeatureNVR] = newA.stack;
}

void LocationManager::ReplacePreset(Preset& aPreset, int aiFeature, const IniFile& aIni) {
	// no applied location to update (loading, Locations off): only the loaded copy changes
	if (!Active() || !CurrentTarget.Form || CurrentTarget.Form != LastTarget || HookTarget) { aPreset.ini = aIni; return; }
	if (aiFeature == FeatureNVR) { ReplaceNvrPreset(aPreset, aIni); return; }

	const Feature feature = (Feature)aiFeature;
	auto values = [&]() {
		std::string out;
		const Resolution r = Resolve(Config, feature, CurrentTarget.Name, CurrentTarget.Interior);
		if (r.valid) for (const ResolvedValue& v : r.values) out += v.section + ":" + v.key + "=" + v.value + "\n";
		return out;
	};
	const std::string before = values();
	aPreset.ini = aIni;
	if (values() == before) return;

	TESObjectCELL* cell = Player ? Player->parentCell : nullptr;
	const bool blending = Blending;
	Blending = false;	// write the new values now
	HaveLastStack[feature] = false;
	if (feature == FeatureLighting && cell && TargetForm(cell) == LastTarget) {
		RestoreLighting();	// seed again from the cell, so a removed key shows what is below
		ApplyLighting(cell, CurrentTarget, true);
		memcpy(ImgFrom, ImgTo, sizeof(ImgFrom));
		memcpy(TmplFrom, TmplTo, sizeof(TmplFrom));
		RefreshPending = true;
	}
	else if (feature == FeatureFog) {
		ApplyFog(CurrentTarget, true);
		memcpy(FogFrom, FogTo, sizeof(FogFrom));
	}
	else if (feature == FeatureGameSettings) ApplyGameSettings(CurrentTarget);
	Blending = blending;
}

/* ---------------------------------------------------------------- time slots (Phase 3) and weather x time (Phase 4) */

bool LocationManager::SlotModeWanted(const Target& aTarget) {
	// Slots drive the values when there is a weather (its Weather_<id>_<slot> presets) or the location has slot presets
	// of its own (<preset>_<slot>): so also in interiors and with the weather layer off.
	return TheSettingManager->SettingsMain.WeatherPresets.TimeSlots && (WantedWeather(aTarget) != nullptr || (LocationSlots && aTarget.Form));
}

/*
* Slots in hour order. Dawn/Day/Dusk/Night default (-1) to the climate's sunrise begin / sunrise end / sunset begin /
* sunset end (like ShaderManager), Midday and LateNight are only used when set (>= 0).
*/
void LocationManager::BuildSlotDefs() {
	const auto& wp = TheSettingManager->SettingsMain.WeatherPresets;
	float sunriseBegin = 6.0f, sunriseEnd = 8.0f, sunsetBegin = 18.0f, sunsetEnd = 20.0f;
	if (Tes && Tes->sky && Tes->sky->firstClimate) {
		sunriseBegin = Tes->sky->GetSunriseBegin();
		sunriseEnd = Tes->sky->GetSunriseEnd();
		sunsetBegin = Tes->sky->GetSunsetBegin();
		sunsetEnd = Tes->sky->GetSunsetEnd();
	}
	auto pick = [](float afSet, float afAuto) { return afSet >= 0.0f ? afSet : afAuto; };
	SlotDefs.clear();
	SlotDefs.push_back({ "Dawn", pick(wp.DawnStart, sunriseBegin) });
	SlotDefs.push_back({ "Day", pick(wp.DayStart, sunriseEnd) });
	if (wp.MiddayStart >= 0.0f) SlotDefs.push_back({ "Midday", wp.MiddayStart });
	SlotDefs.push_back({ "Dusk", pick(wp.DuskStart, sunsetBegin) });
	SlotDefs.push_back({ "Night", pick(wp.NightStart, sunsetEnd) });
	if (wp.LateNightStart >= 0.0f) SlotDefs.push_back({ "LateNight", wp.LateNightStart });
	for (SlotDef& s : SlotDefs) s.Start = fmodf(fmodf(s.Start, 24.0f) + 24.0f, 24.0f);
	std::stable_sort(SlotDefs.begin(), SlotDefs.end(), [](const SlotDef& a, const SlotDef& b) { return a.Start < b.Start; });
}

/*
* Each slot's center is the middle of its span (start to the next slot's start, wrapping at 24). Between the centers
* of A and the next slot B, T goes 0 -> 1. A preview (menu open) shows one slot, or "Plain" (-2 = weather presets only).
*/
bool LocationManager::SlotPosition(int& arA, int& arB, float& arT) {
	BuildSlotDefs();
	const int n = (int)SlotDefs.size();
	if (!n) return false;
	if (!SlotPreview.empty()) {
		int p = -2;
		for (int i = 0; i < n; i++) if (!_stricmp(SlotDefs[i].Name.c_str(), SlotPreview.c_str())) p = i;
		arA = arB = p;
		arT = 0.0f;
		return true;
	}
	auto wrap = [](float h) { return fmodf(fmodf(h, 24.0f) + 24.0f, 24.0f); };
	std::vector<float> centers(n);
	for (int i = 0; i < n; i++) {
		float span = wrap(SlotDefs[(i + 1) % n].Start - SlotDefs[i].Start);
		if (span <= 0.0f) span = 24.0f;
		centers[i] = wrap(SlotDefs[i].Start + span * 0.5f);
	}
#ifdef NVR_DEV
	const float hour = wrap(TestHour >= 0.0f && TestRunner::Running() ? TestHour : TimeGlobals::Get()->GameHour->data);	// dev build: test hour
#else
	const float hour = wrap(TimeGlobals::Get()->GameHour->data);
#endif
	for (int i = 0; i < n; i++) {
		float span = wrap(centers[(i + 1) % n] - centers[i]);
		if (span <= 0.0f) span = 24.0f;
		float d = wrap(hour - centers[i]);
		if (d < span || i == n - 1) {
			arA = i;
			arB = (i + 1) % n;
			arT = d < span ? d / span : 1.0f;
			return true;
		}
	}
	return false;
}

static inline float SlotEval(float aOldA, float aOldB, float aNewA, float aNewB, float aTimeT, float aBlendT) {
	return Lerp(Lerp(aOldA, aOldB, aTimeT), Lerp(aNewA, aNewB, aTimeT), aBlendT);
}

// Before Apply / ApplyWeatherLayer reset the blend: the values the slot track shows now become the next "old".
void LocationManager::SnapshotSlots() {
	SnapValid = SlotMode && !SlotKeys.empty();
	SnapSteady = SnapValid && !Blending;
	if (!SnapValid) return;
	for (SlotKey& k : SlotKeys) k.Snap = k.Held ? TheSettingManager->GetSettingF(k.Section.c_str(), k.Key.c_str())
		: SlotEval(k.OldA, k.OldB, k.NewA, k.NewB, TimeT, Blending ? BlendT : 1.0f);
}

/*
* One cache: the full NVR resolution for the target + weather presets + this slot's presets (aiSlot < 0 = none),
* float values stored in SlotKeys (aiWhich 0 = NewA, 1 = NewB). Bools/ints that differ from now are collected when asked.
*/
void LocationManager::FillSlotCache(int aiSlot, int aiWhich, std::vector<SettingChange>* apDiscrete) {
	const std::string slotName = aiSlot >= 0 && aiSlot < (int)SlotDefs.size() ? SlotDefs[aiSlot].Name : std::string();
	std::vector<std::string> extra = WeatherNames;
	std::vector<std::string> slotNames = SlotPresetNames(Config, FeatureNVR, Status.Weather, CurrentTarget.Name, slotName);
	extra.insert(extra.end(), slotNames.begin(), slotNames.end());
	// The slot's location presets (<preset>_<slot>) sit right above their presets, under the weather presets given as extra.
	Resolution r = Resolve(Config, FeatureNVR, CurrentTarget.Name, CurrentTarget.Interior, extra, slotName);
	if (aiWhich == 0) { Status.Features[FeatureNVR] = r; Status.SlotPresetsA = slotNames; Status.LocationSlotPresetsA = r.locationSlotPresets; }
	else { Status.SlotPresetsB = slotNames; Status.LocationSlotPresetsB = r.locationSlotPresets; }
	if (!r.valid) return;
	for (const ResolvedValue& v : WithRestores(r)) {	// extra keys this slot doesn't set: the user's own value
		NotePresetKey(v.section, v.key);
		if (IsStringSetting(v.section, v.key)) { if (apDiscrete) ApplyStringSetting(v.section, v.key, v.value); continue; }	// text: switches with slot A
		float value;
		if (!ParseValue(v.value, value)) continue;
		int type = TheSettingManager->GetSettingType(v.section.c_str(), v.key.c_str());
		if (type < 0) continue;
		if (type != SettingManager::Configuration::NodeType::Float) {
			if (apDiscrete && TheSettingManager->GetSettingF(v.section.c_str(), v.key.c_str()) != value) apDiscrete->push_back({ v.section, v.key, value });
			continue;
		}
		auto it = SlotIndex.find(Lower(v.section + ":" + v.key));
		if (it == SlotIndex.end()) continue;
		(aiWhich == 0 ? SlotKeys[it->second].NewA : SlotKeys[it->second].NewB) = value;
	}
}

/*
* (Re)starts the slot track for CurrentTarget / WeatherNames / the time now. Blending and BlendT were set by the
* caller (location blend, weather blend or instant). The previous values come from SnapshotSlots, else the live
* settings; bools/ints take slot A's value now (the target weather's, at the start of its blend).
*/
void LocationManager::StartSlotTrack() {
	int a = -2, b = -2;
	float t = 0.0f;
	if (!SlotPosition(a, b, t)) { a = b = -2; t = 0.0f; }

	// Previous track by key, before SlotKeys is rebuilt.
	std::unordered_map<std::string, SlotKey> prev;
	if (SnapValid) for (const SlotKey& k : SlotKeys) prev[Lower(k.Section + ":" + k.Key)] = k;
	const bool follow = SnapValid && SnapSteady && a == SlotA && b == SlotB;

	// Key set: every float NVR key of the default preset, plus extra keys any slot preset of this weather sets (their
	// own values are remembered first, so caches without them go back to the user's value).
	SlotKeys.clear();
	SlotIndex.clear();
	Resolution base = Resolve(Config, FeatureNVR, CurrentTarget.Name, CurrentTarget.Interior, WeatherNames);
	std::vector<ResolvedValue> keyValues;
	if (base.valid) {
		NoteExtras(base);
		for (const SlotDef& d : SlotDefs) {
			std::vector<std::string> names = WeatherNames;
			std::vector<std::string> slotNames = SlotPresetNames(Config, FeatureNVR, Status.Weather, CurrentTarget.Name, d.Name);
			names.insert(names.end(), slotNames.begin(), slotNames.end());
			Resolution withSlot = Resolve(Config, FeatureNVR, CurrentTarget.Name, CurrentTarget.Interior, names, d.Name);
			if (slotNames.empty() && withSlot.locationSlotPresets.empty()) continue;
			NoteExtras(withSlot);
		}
		keyValues = WithRestores(base);
	}
	if (base.valid) {
		for (const ResolvedValue& v : keyValues) {
			if (TheSettingManager->GetSettingType(v.section.c_str(), v.key.c_str()) != SettingManager::Configuration::NodeType::Float) continue;
			std::string id = Lower(v.section + ":" + v.key);
			if (SlotIndex.count(id)) continue;
			SlotKey k = {};
			k.Section = v.section;
			k.Key = v.key;
			auto p = prev.find(id);
			if (p != prev.end() && follow && !p->second.Held) { k.OldA = p->second.NewA; k.OldB = p->second.NewB; }
			else if (p != prev.end()) k.OldA = k.OldB = p->second.Snap;
			else k.OldA = k.OldB = TheSettingManager->GetSettingF(v.section.c_str(), v.key.c_str());
			k.Written = k.Snap = Lerp(k.OldA, k.OldB, t);
			k.NewA = k.NewB = k.Written;	// keys a cache does not set keep the old value
			SlotIndex[id] = SlotKeys.size();
			SlotKeys.push_back(k);
		}
	}
	SnapValid = false;

	std::vector<SettingChange> discrete;
	SlotMode = true;
	SlotA = a;
	SlotB = b;
	TimeT = t;
	SlotWriteAccum = 0.0f;
	FillSlotCache(a, 0, &discrete);
	FillSlotCache(b, 1, nullptr);
	if (!base.valid) {
		Status.Features[FeatureNVR] = base;
		Status.Applied[FeatureNVR] = false;
		Log("NVR (time slots): %s", base.reason.c_str());
		SetSlotStatus();
		return;
	}
	UInt32 count = TheSettingManager->SetSettingBatch(discrete);
	Status.Applied[FeatureNVR] = true;
	HaveLastStack[FeatureNVR] = false;	// leaving the slot track re-applies everything
	SetSlotStatus();
	Log("NVR (time slots): %zu float(s) on the track, slots %s -> %s at %.2f, %u bool/int value(s) set, %s%s",
		SlotKeys.size(), Status.SlotA.c_str(), Status.SlotB.c_str(), t, count, Blending ? "blending from " : "instant", Blending ? (follow ? "the old slots" : "a snapshot") : "");
	if (Blending) {	// cost logged when the blend ends (Update)
		BlendStatsPending = true;
		BlendValueCount = SlotKeys.size();
		BlendElapsed = BlendWriteAccum = 0.0f;
		BlendStartReloads = TheSettingManager->ReloadCount;
		BlendStartMs = TheSettingManager->ReloadMsTotal;
		BlendStartFast = TheSettingManager->FastCount;
		BlendStartUpdates = TheSettingManager->UpdateCount;
		BlendStartUpdateMs = TheSettingManager->UpdateMsTotal;
		TheSettingManager->ReloadMsMax = 0.0f;
		TheSettingManager->UpdateMsMax = 0.0f;
	}
	WriteSlotValues(true);
}

/*
* Every frame while the slot track runs. When the time passes the center of B, B becomes A and only the next slot is
* resolved; a jump (wait, sleep, set GameHour, preview) rebuilds both. During a blend the old side holds where it got
* to (no pops). Time stands still while the menu is open, so edits stay until saved. Writes at Locations BlendHz,
* plus once when a blend ends or the slots change.
*/
void LocationManager::UpdateSlots(float afDt, bool abBlendEnded) {
	const bool menuOpen = TheGameMenuManager && TheGameMenuManager->Enabled;
	#ifdef NVR_DEV
	const bool testing = TestRunner::Running();	// the test runner previews without a menu
#else
	const bool testing = false;
#endif
	if (!menuOpen && !SlotPreview.empty() && !testing) SlotPreview.clear();
	bool changed = false;
	if (!menuOpen || !SlotPreview.empty()) {
		int a, b;
		float t;
		if (SlotPosition(a, b, t)) {
			if (a != SlotA || b != SlotB) {
				changed = true;
				const float bt = Blending ? BlendT : 1.0f;
				const bool next = a == SlotB && a >= 0 && SlotPreview.empty();
				for (SlotKey& k : SlotKeys) {
					if (next) {
						if (Blending) k.OldA = k.OldB;	// old side: hold where it got to
						k.NewA = k.NewB;
					}
					else {
						float now = SlotEval(k.OldA, k.OldB, k.NewA, k.NewB, TimeT, bt);
						if (Blending) k.OldA = k.OldB = now;
						k.NewA = k.NewB = now;
					}
				}
				std::vector<SettingChange> discrete;
				SlotA = a;
				SlotB = b;
				FillSlotCache(a, 0, &discrete);
				for (SlotKey& k : SlotKeys) k.NewB = k.NewA;
				FillSlotCache(b, 1, nullptr);
				TheSettingManager->SetSettingBatch(discrete);
				SetSlotStatus();
				Log("time slots: %s -> %s%s", Status.SlotA.c_str(), Status.SlotB.c_str(), SlotPreview.empty() ? "" : " (menu preview)");
			}
			TimeT = t;
		}
	}
	SetSlotStatus();
	SlotWriteAccum += afDt;
	const float hz = TheSettingManager->SettingsMain.Locations.BlendHz;
	if (changed || abBlendEnded || hz <= 0.0f || SlotWriteAccum >= 1.0f / hz) {
		SlotWriteAccum = 0.0f;
		WriteSlotValues(false);
	}
}

// Writes the values that moved since the last write (all SetSettingF calls of a frame are one settings rebuild).
void LocationManager::WriteSlotValues(bool abForce) {
	const float bt = Blending ? BlendT : 1.0f;
	for (SlotKey& k : SlotKeys) {
		if (k.Held) continue;
		float v = SlotEval(k.OldA, k.OldB, k.NewA, k.NewB, TimeT, bt);
		float scale = fabsf(v) > 1.0f ? fabsf(v) : 1.0f;
		if (!abForce && fabsf(v - k.Written) <= 1e-5f * scale) continue;
		TheSettingManager->SetSettingFast(k.Section.c_str(), k.Key.c_str(), v);
		k.Written = v;
	}
}

void LocationManager::SetSlotStatus() {
	Status.TimeSlotsOn = SlotMode;
	if (!SlotMode) BuildSlotDefs();	// the Locations window's slot picker can name the slots before the first slot file exists
	Status.SlotNames.clear();
	Status.SlotStarts.clear();
	for (const SlotDef& s : SlotDefs) { Status.SlotNames.push_back(s.Name); Status.SlotStarts.push_back(s.Start); }
	auto name = [&](int i) { return i >= 0 && i < (int)SlotDefs.size() ? SlotDefs[i].Name : std::string("Plain"); };
	Status.SlotA = SlotMode ? name(SlotA) : std::string();
	Status.SlotB = SlotMode ? name(SlotB) : std::string();
	Status.TimeT = TimeT;
	Status.Preview = SlotPreview;
	if (!SlotMode) { Status.SlotPresetsA.clear(); Status.SlotPresetsB.clear(); Status.LocationSlotPresetsA.clear(); Status.LocationSlotPresetsB.clear(); }
}

void LocationManager::SetSlotPreview(const std::string& asSlot) {
	SlotPreview = asSlot;
	Status.Preview = asSlot;
}

std::string LocationManager::WeatherFileName(const std::string& asWeather, const std::string& asSlot, bool abWorldspace) const {
	const std::string ws = abWorldspace && CurrentTarget.Form && !CurrentTarget.Interior ? CurrentTarget.Name : std::string();
	return "Weather_" + asWeather + (ws.empty() ? std::string() : "@" + ws) + (asSlot.empty() ? std::string() : "_" + asSlot);
}

std::string LocationManager::WeatherPresetPath(const std::string& asWeather, const std::string& asSlot, bool abWorldspace) const {
	auto it = Config.Features[FeatureNVR].Presets.find(Lower(WeatherFileName(asWeather, asSlot, abWorldspace)));
	return it != Config.Features[FeatureNVR].Presets.end() ? it->second.path : std::string();
}

/*
* Every NVR value under Shaders.* as it is when the menu opens. At save time, a value that is not in the default
* Exterior preset (so no preset sets it) and differs from this baseline was changed by the user in the menu.
*/
void LocationManager::TakeEditBaseline() {
	EditBaseline.clear();
	StringList effects, groups;
	SettingManager::Configuration::SettingList nodes;
	TheSettingManager->Config.FillSections(&effects, "Shaders");
	for (const std::string& effect : effects) {
		const std::string parent = "Shaders." + effect;
		TheSettingManager->Config.FillSections(&groups, parent.c_str());
		for (const std::string& group : groups) {
			const std::string section = parent + "." + group;
			TheSettingManager->Config.FillSettings(&nodes, section.c_str());
			for (const auto& node : nodes) {
				char value[512];
				if (!TheSettingManager->Config.GetValue(section.c_str(), node.Key, value)) continue;
				EditBaseline[Lower(section + ":" + node.Key)] = { section, node.Key, value, (int)node.Type };
			}
		}
	}
	EditBaselineValid = true;
}

/*
* "Save NVR preset for this weather": writes Weather_<id>[@<worldspace>][_<slot>].ini in the NVR preset folder.
*  - Keys of the default Exterior preset: written when the value differs from what the presets below this file give
*    here (location, keyword/weather presets, plain before slot), or when the file already has the key.
*  - Other NVR values changed in the menu since it opened: written to this file too. Presets may set values the default
*    preset doesn't list (extra keys); the value from before the edit is remembered as the user's own and comes back
*    wherever no preset sets it.
*  - Keys the Performance preset overrides are skipped (the preset wins while it is on).
* On/off switches in the file are reported: turning an effect on during a blend can hitch once.
*/
bool LocationManager::SaveWeatherPreset(const std::string& asWeather, const std::string& asSlot, bool abWorldspace, std::string& arMessage) {
	if (!Active()) { arMessage = "Locations is off."; return false; }
	if (asWeather.empty()) { arMessage = "This weather has no editor ID."; return false; }
	const FeatureConfig& fc = Config.Features[FeatureNVR];
	if (!fc.Active()) { arMessage = "NVR presets are switched off (bNVR in Data\\Config\\Cartographer\\Settings.ini)."; return false; }
	if (CurrentTarget.Form && CurrentTarget.Interior) { arMessage = "Weather presets only apply outside. Save it from an exterior."; return false; }
	if (!CurrentTarget.Form) { arMessage = "No current location yet."; return false; }

	// With time slots on, the values on screen must be the ones being saved: the picker shows that slot (or Plain).
	if (SlotMode) {
		const std::string want = asSlot.empty() ? std::string("Plain") : asSlot;
		if (_stricmp(SlotPreview.c_str(), want.c_str())) { arMessage = "Time slots are on: pick " + want + " in the slot picker first, so the values shown are " + want + "'s."; return false; }
		if (_stricmp(Status.Weather.c_str(), asWeather.c_str())) { arMessage = "Time slots are on: force this weather first (the preview shows the current weather)."; return false; }
	}

	// The presets below this file in the stack: keyword presets, Weather_<id>, Weather_<id>@<ws>, then the same with _<slot>.
	const std::string fileName = WeatherFileName(asWeather, asSlot, abWorldspace);
	const std::string ws = abWorldspace ? CurrentTarget.Name : std::string();
	std::vector<std::string> cands = WeatherCandidates(Config, FeatureNVR, asWeather, CurrentTarget.Name);
	std::vector<std::string> order = cands;
	if (!asSlot.empty()) for (const std::string& c : cands) order.push_back(c + "_" + asSlot);
	std::vector<std::string> below;
	for (const std::string& n : order) { if (!_stricmp(n.c_str(), fileName.c_str())) break; below.push_back(n); }
	Resolution base = Resolve(Config, FeatureNVR, CurrentTarget.Name, false, below, asSlot);	// with the location's own slot presets
	if (!base.valid) { arMessage = "NVR presets: " + base.reason; return false; }

	return WritePresetValues(fileName, base, true, "the presets below " + fileName, arMessage);
}

/*
* Writes fileName.ini in the NVR preset folder: the NVR values that differ from aBase (the presets below the file, or for a
* location slot preset the whole stack that is on screen), plus values changed in the menu that no preset lists. With
* abKeepFileKeys keys already in the file are updated too. Reloads and re-takes the edit baseline.
*/
bool LocationManager::WritePresetValues(const std::string& fileName, const Resolution& base, bool abKeepFileKeys, const std::string& asBelow, std::string& arMessage) {
	const FeatureConfig& fc = Config.Features[FeatureNVR];
	const std::string folder = Config.Root + "\\" + fc.PresetFolder;
	const std::string path = folder + "\\" + fileName + ".ini";
	IniDocument doc;
	const bool existed = doc.Load(path);
	if (!existed) doc.Parse("");

	unsigned changed = 0, kept = 0;
	std::vector<std::string> switches;	// on/off values this save changes
	std::unordered_set<std::string> inDefault;
	for (const ResolvedValue& v : base.values) {
		inDefault.insert(Lower(v.section + ":" + v.key));
		int type = TheSettingManager->GetSettingType(v.section.c_str(), v.key.c_str());
		if (type < 0) continue;
		if (TheSettingManager->IsPresetOverridden(v.section.c_str(), v.key.c_str())) continue;
		if (type == SettingManager::Configuration::NodeType::String) {
			const std::string live = GetStringSetting(v.section, v.key);
			const bool differs = _stricmp(live.c_str(), v.value.c_str()) != 0;
			const bool inFile = abKeepFileKeys && doc.Get(v.section, v.key) != nullptr;
			if (!differs && !inFile) continue;
			doc.Set(v.section, v.key, live);
			if (differs) changed++; else kept++;
			continue;
		}
		float baseValue;
		if (!ParseValue(v.value, baseValue)) continue;
		float live = TheSettingManager->GetSettingF(v.section.c_str(), v.key.c_str());
		const bool differs = fabsf(live - baseValue) > 1e-5f * (fabsf(baseValue) > 1.0f ? fabsf(baseValue) : 1.0f);
		const bool inFile = abKeepFileKeys && doc.Get(v.section, v.key) != nullptr;
		if (!differs && !inFile) continue;
		char text[64];
		if (type == SettingManager::Configuration::NodeType::Boolean) snprintf(text, sizeof(text), "%s", live != 0.0f ? "true" : "false");
		else if (type == SettingManager::Configuration::NodeType::Integer) snprintf(text, sizeof(text), "%d", (int)live);
		else snprintf(text, sizeof(text), "%.6g", live);
		doc.Set(v.section, v.key, text);
		if (differs) {
			changed++;
			if (type == SettingManager::Configuration::NodeType::Boolean) switches.push_back(v.section + " " + v.key);
		}
		else kept++;
	}

	// Values changed in the menu that no preset lists yet.
	std::vector<const EditValue*> added;
	if (EditBaselineValid) {
		for (const auto& item : EditBaseline) {
			const EditValue& e = item.second;
			if (inDefault.count(item.first)) continue;
			if (TheSettingManager->IsPresetOverridden(e.Section.c_str(), e.Key.c_str())) continue;
			char now[512];
			if (!TheSettingManager->Config.GetValue(e.Section.c_str(), e.Key.c_str(), now) || e.Value == now) continue;
			if (e.Type != SettingManager::Configuration::NodeType::String) {	// same number written differently is no change
				float a, b;
				if (ParseValue(e.Value, a) && ParseValue(now, b) && fabsf(a - b) <= 1e-5f * (fabsf(a) > 1.0f ? fabsf(a) : 1.0f)) continue;
			}
			doc.Set(e.Section, e.Key, now);
			changed++;
			added.push_back(&e);
			if (e.Type == SettingManager::Configuration::NodeType::Boolean) switches.push_back(e.Section + " " + e.Key);
		}
	}
	if (!existed && !changed) { arMessage = "Nothing to save: every NVR value here is what " + asBelow + " give. Change some values first."; return false; }

	// New keys: the value from before the edit is the user's own, restored wherever no preset sets the key.
	for (const EditValue* e : added) {
		const std::string id = Lower(e->Section + ":" + e->Key);
		if (!ExtraOwned.count(id)) ExtraOwned[id] = *e;
	}

	std::string err;	// Save creates the folders
	if (!doc.Save(path, &err)) { arMessage = "Save failed: " + err; return false; }
	Logger::Log("[Locations] saved preset %s (%u value(s) changed, %u kept, %zu new key(s))", path.c_str(), changed, kept, added.size());
	arMessage = "Saved " + fileName + ".ini (" + std::to_string(changed) + " value(s) changed" + (kept ? ", " + std::to_string(kept) + " kept" : std::string()) + ").";
	if (!added.empty()) arMessage += " " + std::to_string(added.size()) + " of them no preset listed before; other places keep your previous value.";
	if (!switches.empty()) {
		std::string list;
		for (size_t i = 0; i < switches.size() && i < 4; i++) list += (i ? ", " : "") + switches[i];
		if (switches.size() > 4) list += ", ...";
		arMessage += " Note: on/off switches saved (" + list + "). They flip at the start of a blend; turning an effect on can hitch once while it loads. Fade its strength instead if you see one.";
	}
	PendingSavedElsewhere();
	Reload();	// pick up the new file; the values are already live, so nothing visible changes
	TakeEditBaseline();
	return true;
}

/* ---------------------------------------------------------------- the menu's Save */

void LocationManager::NotePresetKey(const std::string& asSection, const std::string& asKey) {
	PresetKeys.emplace(Lower(asSection + ":" + asKey), std::make_pair(asSection, asKey));
}

void LocationManager::PendingSavedElsewhere() {
	for (auto it = PendingEdits.begin(); it != PendingEdits.end();) {
		if (_strnicmp(it->second.Section.c_str(), "Shaders.", 8)) { ++it; continue; }
		NotePresetKey(it->second.Section, it->second.Key);
		it = PendingEdits.erase(it);
	}
}

std::string LocationManager::LiveText(const std::string& asSection, const std::string& asKey, int aiType) const {
	if (aiType == SettingManager::Configuration::NodeType::String) return GetStringSetting(asSection, asKey);
	const float live = TheSettingManager->GetSettingF(asSection.c_str(), asKey.c_str());
	char text[64];
	if (aiType == SettingManager::Configuration::NodeType::Boolean) snprintf(text, sizeof(text), "%s", live != 0.0f ? "true" : "false");
	else if (aiType == SettingManager::Configuration::NodeType::Integer) snprintf(text, sizeof(text), "%d", (int)live);
	else snprintf(text, sizeof(text), "%.6g", live);
	return text;
}

std::string LocationManager::EditTarget(const char* asSection, const char* asKey) {
	if (!Active() || !CurrentTarget.Form || !Config.Features[FeatureNVR].Active()) return std::string();
	if (_strnicmp(asSection, "Shaders.", 8)) return std::string();
	const Resolution& stack = Status.Features[FeatureNVR];
	if (!stack.valid) return std::string();
	// A time slot is picked on the weather page: the values on screen are that slot's, so its preset gets them.
	if (!SlotPreview.empty() && _stricmp(SlotPreview.c_str(), "Plain")) {
		const bool weather = !CurrentTarget.Interior && Status.WeatherLayerOn && !Status.Weather.empty();
		const std::string ofWeather = weather ? WeatherFileName(Status.Weather, SlotPreview, false) : std::string();
		const std::string ofPlace = Status.LocationTopPreset.empty() ? std::string() : Status.LocationTopPreset + "_" + SlotPreview;
		const auto& presets = Config.Features[FeatureNVR].Presets;
		if (!ofWeather.empty() && presets.count(Lower(ofWeather))) return ofWeather;
		if (!ofPlace.empty() && presets.count(Lower(ofPlace))) return ofPlace;
		return !ofWeather.empty() ? ofWeather : ofPlace;
	}
	return SaveTargetFor(stack, Status.LocationTopPreset, asSection, asKey);
}

void LocationManager::NoteMenuEdit(const char* asSection, const char* asKey) {
	const int type = TheSettingManager->GetSettingType(asSection, asKey);
	if (type < 0 || TheSettingManager->IsPresetOverridden(asSection, asKey)) return;	// Performance preset values have their own place in the toml
	PendingEdit e;
	e.Section = asSection;
	e.Key = asKey;
	e.Type = type;
	e.Value = LiveText(e.Section, e.Key, type);
	e.Target = EditTarget(asSection, asKey);
	PendingEdits[Lower(e.Target + "|" + e.Section + ":" + e.Key)] = e;
	// The edit wins over a running blend and the time slot track until the presets are applied again.
	const std::string id = Lower(e.Section + ":" + e.Key);
	DropFromBlend(id);
	auto slot = SlotIndex.find(id);
	if (slot != SlotIndex.end()) SlotKeys[slot->second].Held = true;
}

std::string LocationManager::SaveDestination() const {
	std::vector<std::string> files;
	bool toml = false;
	for (const auto& item : PendingEdits) {
		if (item.second.Target.empty()) { toml = true; continue; }
		const std::string name = item.second.Target + ".ini";
		bool seen = false;
		for (const std::string& f : files) if (!_stricmp(f.c_str(), name.c_str())) seen = true;
		if (!seen) files.push_back(name);
	}
	if (files.empty()) return std::string();
	std::string out;
	for (const std::string& f : files) out += (out.empty() ? "" : ", ") + f;
	return toml ? out + " + settings file" : out;
}

bool LocationManager::SaveMenuEdits(std::string& arMessage) {
	std::unordered_map<std::string, std::vector<std::string>> byFile;	// target -> PendingEdits ids
	for (const auto& item : PendingEdits) if (!item.second.Target.empty()) byFile[item.second.Target].push_back(item.first);

	const FeatureConfig& fc = Config.Features[FeatureNVR];
	std::unordered_set<std::string> inDefault;
	for (const ResolvedValue& v : Status.Features[FeatureNVR].values) if (!v.extra) inDefault.insert(Lower(v.section + ":" + v.key));
	std::string saved, failed;
	std::vector<std::string> done;
	for (const auto& file : byFile) {
		const std::string path = Config.Root + "\\" + fc.PresetFolder + "\\" + file.first + ".ini";
		IniDocument doc;
		if (!doc.Load(path)) {
			// only a time slot's preset may be new; an existing preset that cannot be read is not replaced
			if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) { failed += " " + file.first + ".ini could not be read."; continue; }
			doc.Parse("");
		}
		for (const std::string& id : file.second) {
			const PendingEdit& e = PendingEdits[id];
			const std::string key = Lower(e.Section + ":" + e.Key);
			// a key only presets of this place set: remember the user's own value for everywhere else
			if (!inDefault.count(key) && !PresetKeys.count(key) && !ExtraOwned.count(key) && EditBaselineValid && EditBaseline.count(key))
				ExtraOwned[key] = EditBaseline[key];
			NotePresetKey(e.Section, e.Key);
			doc.Set(e.Section, e.Key, e.Value);
		}
		std::string err;
		if (!doc.Save(path, &err)) { failed += " " + file.first + ".ini: " + err + "."; continue; }
		Logger::Log("[Locations] menu save: %zu value(s) to %s", file.second.size(), path.c_str());
		saved += (saved.empty() ? "" : ", ") + file.first + ".ini (" + std::to_string(file.second.size()) + ")";
		done.insert(done.end(), file.second.begin(), file.second.end());
	}
	// keys of a file that failed stay out of the toml too
	for (const auto& file : byFile) for (const std::string& id : file.second) NotePresetKey(PendingEdits[id].Section, PendingEdits[id].Key);

	const bool tomlSaved = TheSettingManager->SaveSettings();
	for (const std::string& id : done) PendingEdits.erase(id);
	for (auto it = PendingEdits.begin(); it != PendingEdits.end();) {
		if (tomlSaved && it->second.Target.empty()) it = PendingEdits.erase(it);	// not written: kept for the next Save
		else ++it;
	}
	if (!byFile.empty()) {
		Reload();	// pick up the new files; the values are already live
		TakeEditBaseline();
		TheSettingManager->hasUnsavedChanges = false;	// re-applying the presets is not an edit
	}
	if (!tomlSaved) failed += " Your settings file could not be written (read-only, or blocked by antivirus?).";
	if (!failed.empty()) {
		TheSettingManager->hasUnsavedChanges = true;
		arMessage = "Not everything was saved:" + failed;
		return false;
	}
	arMessage = saved.empty() ? std::string("Settings saved.") : "Saved to " + saved + " and your settings file.";
	return true;
}

/*
* "Save slot preset" on the Locations window: writes <top location preset>_<slot>.ini. The values on screen are the whole
* stack (location, its slot presets, weather, weather slot presets) for that slot, so the baseline is that stack and only
* values changed since then are written (weather values that merely show through are not copied into the file).
*/
bool LocationManager::SaveLocationSlotPreset(const std::string& asSlot, std::string& arMessage) {
	if (!Active()) { arMessage = "Locations is off."; return false; }
	const FeatureConfig& fc = Config.Features[FeatureNVR];
	if (!fc.Active()) { arMessage = "NVR presets are switched off (bNVR in Data\\Config\\Cartographer\\Settings.ini)."; return false; }
	if (!CurrentTarget.Form) { arMessage = "No current location yet."; return false; }
	if (!TheSettingManager->SettingsMain.WeatherPresets.TimeSlots) { arMessage = "Time slots are off (Weather presets, Time slots in the settings menu)."; return false; }
	BuildSlotDefs();
	bool known = false;
	for (const SlotDef& s : SlotDefs) if (!_stricmp(s.Name.c_str(), asSlot.c_str())) known = true;
	if (!known) { arMessage = "Pick a time slot first."; return false; }
	if (Status.LocationTopPreset.empty()) { arMessage = "This location has no preset to attach a slot preset to."; return false; }
	if (SlotMode && _stricmp(SlotPreview.c_str(), asSlot.c_str())) { arMessage = "Time slots are running: pick " + asSlot + " in the slot picker first, so the values shown are " + asSlot + "'s."; return false; }

	std::vector<std::string> extra = WeatherNames;
	std::vector<std::string> slotNames = SlotPresetNames(Config, FeatureNVR, Status.Weather, CurrentTarget.Name, asSlot);
	extra.insert(extra.end(), slotNames.begin(), slotNames.end());
	Resolution base = Resolve(Config, FeatureNVR, CurrentTarget.Name, CurrentTarget.Interior, extra, asSlot);
	if (!base.valid) { arMessage = "NVR presets: " + base.reason; return false; }
	const std::string fileName = Status.LocationTopPreset + "_" + asSlot;
	const bool saved = WritePresetValues(fileName, base, false, "the stack shown (location, weather and slot presets)", arMessage);
	if (saved && SlotMode) SetSlotPreview(asSlot);	// the reload restarted the track: keep showing this slot
	return saved;
}

/*
* LUT page: saves the current weather preset (Plain, or the slot previewed on the weather page). The LUT keys are
* extra keys like any other: no default preset needs to list them.
*/
bool LocationManager::SaveLutToWeatherPreset(std::string& arMessage) {
	if (!Active()) { arMessage = "Locations is off."; return false; }
	if (!CurrentTarget.Form || CurrentTarget.Interior || Status.Weather.empty()) { arMessage = "Go outside first: weather presets only apply in exteriors."; return false; }
	if (SlotMode && SlotPreview.empty()) { arMessage = "Time slots are on: pick Plain or a slot on the weather page first (it shows that preset's values)."; return false; }
	const std::string slot = (SlotMode && _stricmp(SlotPreview.c_str(), "Plain")) ? SlotPreview : std::string();
	return SaveWeatherPreset(Status.Weather, slot, false, arMessage);
}

/*
* "Dump weathers": Data\KEYWORDS\NVR_Weathers.ini, [0] WeatherID=Weather_WeatherID, one "; --- Plugin ---" block per
* plugin (the file that created the weather, i.e. the top byte of its form ID). A re-dump never changes or removes a
* line: weathers already in the file (any "ID=" line, user edits and regrouping included) are skipped, new ones go to
* the end of their plugin's block, or a new block at the end of the file.
*/
bool LocationManager::DumpWeathers(std::string& arMessage) {
	if (!EnsureInit() || !DataHandler) { arMessage = "The game data is not ready yet."; return false; }
	if (Status.CartographerEsp) { arMessage = "Cartographer.esp is loaded, Locations stays off."; return false; }
	auto timer = TimeLogger();

	const std::string folder = std::string("Data") + "\\KEYWORDS";
	const std::string path = folder + "\\NVR_Weathers.ini";

	// Existing file as lines (CR stripped), and the weather IDs it already lists (lowercase key of any "key=value" line).
	std::vector<std::string> lines;
	std::unordered_set<std::string> known;
	if (FILE* f = fopen(path.c_str(), "rb")) {
		std::string text;
		char buffer[4096];
		size_t n;
		while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0) text.append(buffer, n);
		fclose(f);
		size_t pos = 0;
		while (pos <= text.size()) {
			size_t e = text.find('\n', pos);
			std::string line = text.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
			if (!line.empty() && line.back() == '\r') line.pop_back();
			lines.push_back(line);
			if (e == std::string::npos) break;
			pos = e + 1;
		}
		while (!lines.empty() && lines.back().empty()) lines.pop_back();
		for (const std::string& l : lines) {
			size_t s = l.find_first_not_of(" \t");
			if (s == std::string::npos || l[s] == ';' || l[s] == '[') continue;
			size_t eq = l.find('=');
			if (eq == std::string::npos) continue;
			std::string key = l.substr(s, eq - s);
			while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
			if (!key.empty()) known.insert(Lower(key));
		}
	}
	const bool existed = !lines.empty();

	// Plugins in load order.
	std::vector<std::pair<UInt8, std::string>> plugins;
	for (TList<ModInfo>::Iterator Itr = DataHandler->modList.modInfoList.Begin(); !Itr.End() && Itr.Get(); ++Itr)
		if (Itr.Get()->modIndex != 0xFF) plugins.push_back({ Itr.Get()->modIndex, Itr.Get()->name });
	std::sort(plugins.begin(), plugins.end(), [](const std::pair<UInt8, std::string>& a, const std::pair<UInt8, std::string>& b) { return a.first < b.first; });

	// New weathers per plugin.
	std::unordered_map<UInt8, std::vector<std::string>> added;
	unsigned total = 0, skippedNoId = 0, newCount = 0, clashes = 0;
	std::unordered_set<std::string> seen;
	for (TList<TESWeather>::Iterator Itr = DataHandler->weathers.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
		TESForm* form = (TESForm*)Itr.Get();
		const char* id = form->GetEditorName();
		if (!id || !*id) { skippedNoId++; continue; }
		total++;
		std::string lower = Lower(id);
		if (!seen.insert(lower).second) continue;
		if (FindInstalled(id)) {
			clashes++;
			Logger::Log("[Locations] weather dump: '%s' is also a cell or worldspace editor ID; a KEYWORDS line for it applies to both", id);
		}
		if (known.count(lower)) continue;
		added[(UInt8)(form->refID >> 24)].push_back(id);
		newCount++;
	}

	if (!existed) {
		lines.push_back("; Weathers of the load order, written by NVGX (Dump weathers).");
		lines.push_back("; Plugin = the file that CREATED the weather (top byte of its form ID), not the last one that edits it.");
		lines.push_back("; WeatherID=Keyword: the NVR preset of that name (NVRPresets\\<Keyword>.ini) is added for this weather.");
		lines.push_back("; Point many weathers at one preset by giving them the same keyword. A re-dump only adds new weathers.");
		lines.push_back("[0]");
	}
	else {
		// New blocks must land in [0]: if the file's last section is something else, open [0] again at the end.
		std::string lastSection;
		for (const std::string& l : lines) {
			size_t s = l.find_first_not_of(" \t");
			if (s != std::string::npos && l[s] == '[') lastSection = l.substr(s);
		}
		if (Lower(lastSection).compare(0, 3, "[0]") != 0 && !added.empty()) { lines.push_back(""); lines.push_back("[0]"); }
	}

	auto header = [](const std::string& plugin) { return "; --- " + plugin + " ---"; };
	auto pluginName = [&](UInt8 index) -> std::string {
		for (auto& p : plugins) if (p.first == index) return p.second;
		return "?";
	};
	std::vector<UInt8> order;
	for (auto& p : plugins) if (added.count(p.first)) order.push_back(p.first);
	for (auto& a : added) if (std::find(order.begin(), order.end(), a.first) == order.end()) order.push_back(a.first);

	for (UInt8 index : order) {
		const std::string h = header(pluginName(index));
		std::vector<std::string> entries;
		for (const std::string& id : added[index]) entries.push_back(id + "=Weather_" + id);
		// Existing block: insert after its last non-empty line (the block ends at the next "; ---" header or section).
		size_t at = std::string::npos;
		for (size_t i = 0; i < lines.size(); i++) {
			if (lines[i] != h) continue;
			size_t end = i + 1;
			while (end < lines.size() && lines[end].compare(0, 5, "; ---") != 0 && lines[end].find_first_of('[') != 0) end++;
			while (end > i + 1 && lines[end - 1].empty()) end--;
			at = end;
			break;
		}
		if (at != std::string::npos) lines.insert(lines.begin() + at, entries.begin(), entries.end());
		else {
			if (!lines.empty() && !lines.back().empty() && lines.back() != "[0]") lines.push_back("");
			lines.push_back(h);
			lines.insert(lines.end(), entries.begin(), entries.end());
		}
	}

	if (existed && !newCount) {
		arMessage = "NVR_Weathers.ini already lists all " + std::to_string(total) + " weathers; nothing added.";
		return true;
	}

	CreateDirectoryA(folder.c_str(), nullptr);
	std::string out;
	for (const std::string& l : lines) out += l + "\r\n";
	FILE* f = fopen(path.c_str(), "wb");
	if (!f) { arMessage = "Could not write " + path + "."; return false; }
	const bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
	fclose(f);
	if (!ok) { arMessage = "Could not write " + path + "."; return false; }

	Logger::Log("[Locations] weather dump: %s, %u weather(s), %u new, %u without editor ID, %u also a cell/worldspace ID, %u ms",
		path.c_str(), total, newCount, skippedNoId, clashes, (unsigned)timer.LogTime("LocationManager::DumpWeathers"));
	arMessage = std::string(existed ? "Added " : "Wrote ") + std::to_string(newCount) + " weather(s) to Data\\KEYWORDS\\NVR_Weathers.ini" +
		(existed ? " (existing lines kept)." : ".") + (clashes ? " " + std::to_string(clashes) + " ID(s) are also cells/worldspaces, see the log." : std::string());
	if (Active()) Reload();
	else Config.Load("Data", [](const std::string& asMessage) { Logger::Log("[Locations] %s", asMessage.c_str()); });
	return true;
}

/* ---------------------------------------------------------------- lighting helpers */

void LocationManager::RestoreLighting() {
	CycleOn = false;
	if (!LightCell) return;
	ThisCall(kSetCellImageSpace, LightCell, SavedImageSpace);
	LightCell->lightingTemplate = (BGSLightingTemplate*)SavedTemplate;
	LightCell->inheritFlags = SavedInherit;
	LightCell = nullptr;
	SavedImageSpace = nullptr;
	SavedTemplate = nullptr;
}

void LocationManager::WriteLightingTargets(float afT) {
	if (!ImageSpace || !Template) return;
	float* traits = ImageTraits(ImageSpace);
	for (int i = 0; i < 33; i++) traits[i] = Lerp(ImgFrom[i], ImgTo[i], afT);
	for (int i = 1; i <= 16; i++) SetTemplateTrait(Template, i, Lerp(TmplFrom[i], TmplTo[i], afT));
}

void LocationManager::WriteFog(float afT) {
	for (TList<TESWeather>::Iterator Itr = DataHandler->weathers.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
		float* fog = (float*)((UInt8*)Itr.Get() + 0xF0);
		for (int i = 0; i < 4; i++) if (FogSet[i]) fog[i] = Lerp(FogFrom[i], FogTo[i], afT);
	}
}

void LocationManager::StepBlend(bool abWriteNvr) {
	if (abWriteNvr) for (const NvrBlend& b : NvrBlends) TheSettingManager->SetSettingFast(b.Section.c_str(), b.Key.c_str(), Lerp(b.From, b.To, BlendT));
	if (LightCell) WriteLightingTargets(BlendT);
	if (Status.Applied[FeatureFog]) WriteFog(BlendT);
	if (!Blending) NvrBlends.clear();
	if (LightCell && Player && Player->parentCell == LightCell) RefreshImageSpace();
}

void LocationManager::RefreshImageSpace() {
	if (!ImageSpace || !LightCell || !Player || Player->parentCell != LightCell) return;
	((void(__cdecl*)(float*))kSetImageSpaceParameters)(ImageTraits(ImageSpace));	// as JohnnyGuitar does after SetCellImageSpace
}

/*
* CRTLightingCycle: ambient color from the time of day, written on our template.
*/
void LocationManager::UpdateAmbientCycle() {
	if (!CycleOn || !LightCell || !Template || !Player || Player->parentCell != LightCell || !Tes || !Tes->sky) return;
	TESClimate* climate = Tes->sky->firstClimate;
	if (!climate) return;

	float time = fmod(TimeGlobals::Get()->GameHour->data, 24.0f);
	// Climate times are in 10 minute units; Cartographer works in hours.
	float sunriseBegin = climate->sunriseBegin * 10.0f / 60.0f;
	float sunriseEnd = climate->sunriseEnd * 10.0f / 60.0f;
	float sunsetBegin = climate->sunsetBegin * 10.0f / 60.0f;
	float sunsetEnd = climate->sunsetEnd * 10.0f / 60.0f;
	float sunriseFadeIn = Sunrise[3], sunriseFadeOut = Sunrise[4];
	float sunsetFadeIn = Sunset[3], sunsetFadeOut = Sunset[4];

	auto frac = [](float a, float b) { return b > 0.0f ? a / b : 1.0f; };
	const float* from = Day;
	const float* to = Day;
	float t = 0.0f;

	if (time > sunriseEnd + sunriseFadeOut && time <= sunsetBegin - sunsetFadeIn) { from = to = Day; }
	else if (time > sunsetBegin - sunsetFadeIn && time <= sunsetBegin) { from = Day; to = Sunset; t = 1.0f - frac(sunsetBegin - time, sunsetFadeIn); }
	else if (time > sunsetBegin && time <= sunsetEnd) { from = to = Sunset; }
	else if (time > sunsetEnd && time <= sunsetEnd + sunsetFadeOut) { from = Sunset; to = Night; t = frac(time - sunsetEnd, sunsetFadeOut); }
	else if (time > sunsetEnd + sunsetFadeOut && time <= 24.0f) { from = to = Night; }
	else if (time >= 0.0f && time <= sunriseBegin - sunriseFadeIn) { from = to = Night; }
	else if (time > sunriseBegin - sunriseFadeIn && time <= sunriseBegin) { from = Night; to = Sunrise; t = 1.0f - frac(sunriseBegin - time, sunriseFadeIn); }
	else if (time > sunriseBegin && time <= sunriseEnd) { from = to = Sunrise; }
	else { from = Sunrise; to = Day; t = frac(time - sunriseEnd, sunriseFadeOut); }

	t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
	for (int i = 0; i < 3; i++) SetTemplateTrait(Template, 1 + i, Lerp(from[i], to[i], t));
}
