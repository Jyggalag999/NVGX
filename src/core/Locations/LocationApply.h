#pragma once
/*
* Locations (built-in Cartographer): applies the resolved presets to the game.
*
*   NVR settings   one batch through SettingManager, one deferred reload
*   Lighting       our own TESImageSpace + BGSLightingTemplate, pointed at the player's interior cell only
*                  (previous image space / template / inherit flags are remembered and restored on leave),
*                  plus the dynamic ambient cycle
*   Fog            fog distances of every loaded weather (exteriors)
*   Game settings  GameSettingCollection values
*
* Presets are applied from OnDestination, called by the PositionPlayer call-site hooks before the destination
* loads. Update (called every frame from ShaderManager::UpdateConstants) is the fallback for any location change
* that did not go through the hooks, runs the ambient cycle and the blending.
*/

#include "LocationResolver.h"

#include "LocationStatus.h"
#include "SaveRouting.h"

#include <cstdlib>

struct NVSEConsoleInterface;
class TESObjectCELL;
class TESImageSpace;
class BGSLightingTemplate;
class TESWorldSpace;

class LocationManager {
public:
	static void Initialize();
	static void SetConsoleInterface(NVSEConsoleInterface* apConsole);	// from the plugin load, before Initialize; may be null
	static bool CanGoTo();												// NVSE's console interface is available
	static bool RunConsoleLine(const char* asLine);						// run a console command (main thread); false if it failed

	// Go to a location: the menu calls this, the command runs from Update on a later frame once no game menu is
	// open ("cow <id> 0 0" for a worldspace, "coc <id>" otherwise). Only valid on the main thread.
	bool RequestGoTo(const std::string& asEditorId);
	const std::string& GoStatus() const { return GoResult; }	// last Go outcome, for the menu

	// A cell (interior) or worldspace in the current load order, found by editor ID.
	struct InstalledInfo {
		void*		Form = nullptr;
		bool		Worldspace = false;
		std::string	Plugin;				// file the form comes from, "?" if unknown
	};
	// Null if no interior cell or worldspace has this editor ID. Built once on first call; main thread only.
	const InstalledInfo* FindInstalled(const std::string& asEditorId);

	void Update();								// every frame
	void RunPendingGo();						// queued Go from the menu; call from the main loop, never from inside rendering
	void OnDestination(TESObjectCELL* apCell);	// before the player is moved to apCell (loads, doors, coc, fast travel)
	void Reload();								// re-read all files and re-apply for the current location (with blending)

	// Live preset editing (menu preset editor). The loaded copy of a preset takes the editor's text and the values it
	// changes are applied at once, without reading the disk or blending. Ends when the menu closes or on Reload.
	void PreviewPreset(const std::string& asPath, const std::string& asText);	// no-op when the text is already applied
	void EndPreview(const std::string& asPath);									// unsaved edits dropped: the file's values again
	bool CommitPreview(const std::string& asPath, const std::string& asText);	// saved: keep them; false if not a loaded preset
	bool PresetActive(const std::string& asPath);								// the preset supplies values here and now

	const LocationStatus& GetStatus() const { return Status; }
	const Locations::LocationConfig& GetConfig() const { return Config; }	// the loaded Cartographer files (preset manager)
	const char* FeatureName(int aiFeature) const { return Config.Features[aiFeature].Name; }

	// Weather layer. Path of the NVR preset for a weather editor ID ("" if it does not exist), and saving the current
	// NVR values to it: only values that differ from the location presets (or already in the file) are written.
	// asSlot: "" = Weather_<id>, else the time slot preset Weather_<id>_<slot> (values that differ from the weather presets).
	// abWorldspace: Weather_<id>@<current worldspace>, used only in that worldspace (wins over Weather_<id>).
	std::string WeatherFileName(const std::string& asWeather, const std::string& asSlot, bool abWorldspace) const;
	std::string WeatherPresetPath(const std::string& asWeather, const std::string& asSlot = std::string(), bool abWorldspace = false) const;
	bool		SaveWeatherPreset(const std::string& asWeather, const std::string& asSlot, bool abWorldspace, std::string& arMessage);

	// The menu's Save (see SaveRouting.h). NoteMenuEdit: the menu changed a setting; where it is to be saved is decided
	// now, so walking elsewhere before Save does not redirect it. SaveMenuEdits writes the preset INIs and then the toml.
	void		NoteMenuEdit(const char* asSection, const char* asKey);
	bool		SaveMenuEdits(std::string& arMessage);
	void		ForgetMenuEdits() { PendingEdits.clear(); }		// Revert
	bool		HasMenuEdits() const { return !PendingEdits.empty(); }	// menu changes not saved yet
	std::string	SaveDestination() const;						// "Default.ini + settings file"; "" when no INI is to be written
	// toml about to be written (a copy of the live config): preset-supplied keys go back to the file's values.
	template <class Value> void PrepareToml(Value& arOut, Value& arDisk) const;
	std::string	EditTarget(const char* asSection, const char* asKey);	// preset name an edit made now would go to, "" = toml
	// Location slot preset <top location preset>_<slot> (Status.LocationTopPreset): works in interiors and with the weather layer off.
	// Writes the NVR values changed since the slot's values were shown (the picker must show that slot while time slots run).
	bool		SaveLocationSlotPreset(const std::string& asSlot, std::string& arMessage);
	// Time slots: while the menu is open, show one slot's values ("" = normal, "Plain" = weather presets only) so
	// they can be edited and saved. Ends when the menu closes.
	void		SetSlotPreview(const std::string& asSlot);
	void		BeginEdit() { TakeEditBaseline(); }	// "the menu opened": later changes count as edits for weather saves
	void		SetTestHour(float afHour) { TestHour = afHour; }	// DEV ONLY test runner: time slots use this hour (< 0 = game hour)
	// LUT page: make sure the default Exterior NVR preset lists Shaders.Lut.Main File/Strength (neutral values, added
	// once), then save the current weather's preset (Plain, or the slot previewed on the weather page).
	bool		SaveLutToWeatherPreset(std::string& arMessage);
	// Writes every weather of the load order to Data\KEYWORDS\NVR_Weathers.ini, grouped by the plugin that created it.
	// An existing file keeps every line; only weathers not in it yet are added. Then reloads the config.
	bool		DumpWeathers(std::string& arMessage);

private:
	struct Target {
		void*		Form = nullptr;		// cell (interior) or worldspace (exterior), used to detect a change
		std::string	Name;
		bool		Interior = false;
		bool		BehaveAsExterior = false;
	};

	bool	EnsureInit();
	bool	Active();
	void*	TargetForm(TESObjectCELL* apCell);			// cell (interior) or worldspace (exterior); cheap
	Target	GetTarget(TESObjectCELL* apCell);			// also builds the editor ID
	void	Apply(TESObjectCELL* apCell, bool abInstant);
	void	ApplyNVR(const Target& aTarget, bool abInstant);
	void*	WantedWeather(const Target& aTarget);			// the sky's current weather if the weather layer applies, else null
	void	SetWeatherState(const Target& aTarget);		// LastWeather, WeatherNames and the status for the current sky
	void	ApplyWeatherLayer(bool abForce = false);		// the weather changed: re-resolve NVR and blend from the current values
	void	RebaseBlend();									// lighting/fog blends restart from where they are now
	// Time slots / weather x time blend
	bool	SlotModeWanted(const Target& aTarget);
	bool	WritePresetValues(const std::string& fileName, const Locations::Resolution& base, bool abKeepFileKeys, const std::string& asBelow, std::string& arMessage);
	void	BuildSlotDefs();
	bool	SlotPosition(int& arA, int& arB, float& arT);	// from the game hour (or the preview); false if no slots
	void	SnapshotSlots();								// before a re-apply: remember the current blended values
	void	StartSlotTrack();								// (re)build the caches for the current target/weather/time; uses Blending/BlendT
	void	FillSlotCache(int aiSlot, int aiWhich, std::vector<SettingChange>* apDiscrete);	// aiWhich 0 = NewA, 1 = NewB
	void	UpdateSlots(float afDt, bool abBlendEnded);
	void	WriteSlotValues(bool abForce);
	void	SetSlotStatus();
	void	ApplyLighting(TESObjectCELL* apCell, const Target& aTarget, bool abInstant);
	void	ApplyFog(const Target& aTarget, bool abInstant);
	void	ApplyGameSettings(const Target& aTarget);
	void	RestoreLighting();
	void	StepBlend(bool abWriteNvr = true);
	void	UpdateAmbientCycle();
	void	WriteLightingTargets(float afT);
	void	WriteFog(float afT);
	void	RefreshImageSpace();
	void	Log(const char* aMessage, ...);

	bool	IsWorldSpace(const char* asEditorId);
	void	BuildInstalledIndex();

	std::unordered_map<std::string, InstalledInfo> Installed;	// lowercase editor ID -> form
	bool		InstalledBuilt = false;

	std::string PendingGo;
	std::string GoResult;
	unsigned	GoFrames = 0;

	LocationStatus Status;
	Locations::LocationConfig Config;
	bool		Initialized = false;
	bool		InitFailed = false;
	void*		LastTarget = nullptr;
	Target		CurrentTarget;					// what LastTarget was resolved as (weather layer re-applies use it)
	// Set when a PositionPlayer hook applied a destination ahead of the load. Until the player's cell becomes that
	// destination, the old location (HookFrom) is expected and the fallback in Update leaves it alone.
	void*		HookTarget = nullptr;
	void*		HookFrom = nullptr;
	unsigned long long	HookTick = 0;
	std::vector<std::string> LastStack[Locations::FeatureCount];
	bool		HaveLastStack[Locations::FeatureCount] = {};
	bool		PresetOverrideLogged = false;	// logged once: a Locations key that the Performance preset also sets

	// Lighting
	TESImageSpace*			ImageSpace = nullptr;
	BGSLightingTemplate*	Template = nullptr;
	TESObjectCELL*			LightCell = nullptr;		// the cell currently pointed at our forms
	void*					SavedImageSpace = nullptr;
	void*					SavedTemplate = nullptr;
	unsigned				SavedInherit = 0;
	bool					RefreshPending = false;
	bool					CycleOn = false;
	float					Day[3] = {}, Sunset[5] = {}, Night[3] = {}, Sunrise[5] = {};
	float					ImgFrom[33] = {}, ImgTo[33] = {};
	float					TmplFrom[17] = {}, TmplTo[17] = {};	// index = JohnnyGuitar template trait id (1..16)

	// Fog
	float					FogFrom[4] = {}, FogTo[4] = {};
	bool					FogSet[4] = {};

	// NVR float blending
	struct NvrBlend { std::string Section, Key; float From, To; };
	std::vector<NvrBlend>	NvrBlends;

	// Weather layer
	void*					LastWeather = nullptr;		// TESWeather the NVR stack was resolved with (null: layer off / none)
	std::vector<std::string> WeatherNames;				// weather presets in the NVR stack
	bool					LocationSlots = false;		// some preset of this location's stack has a slot preset file (_Dawn, _Day, ...)
	bool					TransitionSeen = false;		// the sky's weather percent was below 1 since the blend started
	unsigned				TransitionWait = 0;			// frames the percent stayed at 1 after a weather change
	float					TransitionLastPct = -1.0f;	// the sky's weather percent when it last moved
	float					TransitionStill = 0.0f;		// seconds the percent has not moved (stuck transition guard)

	// Time slots (Phase 3) and the weather x time blend (Phase 4). Each key: value = lerp(old, new, BlendT), where
	// old = lerp(OldA, OldB, TimeT) and new = lerp(NewA, NewB, TimeT). Old is the previous state's slot caches when it
	// was steady, else a frozen snapshot (OldA == OldB) of where the values were.
	struct SlotDef { std::string Name; float Start; };
	struct SlotKey { std::string Section, Key; float OldA, OldB, NewA, NewB, Written, Snap; bool Held; };	// Held: edited in the menu, not written
	std::vector<SlotDef>	SlotDefs;
	std::vector<SlotKey>	SlotKeys;
	std::unordered_map<std::string, size_t> SlotIndex;	// "section:key" lowercase -> SlotKeys index
	bool					SlotMode = false;
	int						SlotA = -1, SlotB = -1;		// SlotDefs index; -2 = plain (weather presets only)
	float					TimeT = 0.0f;
	float					SlotWriteAccum = 0.0f;
	bool					SnapValid = false;			// SnapshotSlots ran for the current SlotKeys
	bool					SnapSteady = false;			// ... and no blend was running then (Old can keep following the time)
	std::string				SlotPreview;				// "" none, "Plain", or a slot name (menu open only)
	float					TestHour = -1.0f;			// DEV ONLY: test runner hour for the slot track (no game clock jumps)

	// NVR values when the menu opened (weather preset save: values no preset lists that the user changed)
	struct EditValue { std::string Section, Key, Value; int Type; };
	void					TakeEditBaseline();
	std::unordered_map<std::string, EditValue> EditBaseline;	// "section:key" lowercase
	bool					EditBaselineValid = false;
	bool					MenuWasOpen = false;

	// Extra keys (set by a preset, not listed in the default preset): the user's own value, restored when no preset sets it.
	std::unordered_map<std::string, EditValue> ExtraOwned;	// "section:key" lowercase
	void					NoteExtras(const Locations::Resolution& aRes);
	std::vector<Locations::ResolvedValue> WithRestores(const Locations::Resolution& aRes) const;
	void					ForgetRestored(const Locations::Resolution& aRes);
	void					RestoreExtras(const Locations::Resolution& aRes);

	// Live preset edits: lowercase path -> the preset as loaded and the editor text now in Config
	struct PresetPreview { std::string Path; Locations::IniFile Original; std::string Text; };
	std::unordered_map<std::string, PresetPreview> Previews;
	Locations::Preset*		FindPreset(const std::string& asPath, int& arFeature);
	Locations::Resolution	ResolveNvrNow(int aiSlot);
	void					ReplacePreset(Locations::Preset& aPreset, int aiFeature, const Locations::IniFile& aIni);
	void					ReplaceNvrPreset(Locations::Preset& aPreset, const Locations::IniFile& aIni);
	void					DropFromBlend(const std::string& asId);	// "section:key" lowercase

	// Menu Save
	struct PendingEdit { std::string Section, Key, Value, Target; int Type; };
	std::unordered_map<std::string, PendingEdit> PendingEdits;	// "target|section:key" lowercase
	std::unordered_map<std::string, std::pair<std::string, std::string>> PresetKeys;	// every section/key a preset supplied: never saved to the toml
	void					NotePresetKey(const std::string& asSection, const std::string& asKey);
	void					PendingSavedElsewhere();	// a preset save button wrote the values: the main Save leaves them alone
	std::string				LiveText(const std::string& asSection, const std::string& asKey, int aiType) const;

	// Blending state
	enum BlendKind { BlendLocation, BlendWeatherSeconds, BlendWeatherGame };
	BlendKind				BlendMode = BlendLocation;
	bool					Blending = false;
	float					BlendT = 1.0f;
	unsigned long long		LastTick = 0;

	// Blend write throttle (BlendHz) and cost log
	float					BlendWriteAccum = 0.0f;
	float					BlendElapsed = 0.0f;
	bool					BlendStatsPending = false;
	size_t					BlendValueCount = 0;
	UInt32					BlendStartReloads = 0;
	double					BlendStartMs = 0.0;
	UInt32					BlendStartFast = 0;			// SetSettingFast writes / effect update passes at the blend start
	UInt32					BlendStartUpdates = 0;
	double					BlendStartUpdateMs = 0.0;
};

template <class Value> void LocationManager::PrepareToml(Value& arOut, Value& arDisk) const {
	for (const auto& item : PresetKeys) Locations::KeepDiskValue(arOut, arDisk, item.second.first, item.second.second);
	// edits bound for the toml: the value as the user left it, even if a preset has since written over it
	for (const auto& item : PendingEdits) {
		const PendingEdit& e = item.second;
		if (!e.Target.empty()) continue;
		Value* table = Locations::TomlTable(arOut, "_" + e.Section);
		if (!table || !table->contains(e.Key)) continue;
		Value& v = table->at(e.Key);
		if (v.is_boolean()) v = Value(atof(e.Value.c_str()) != 0.0 || e.Value == "true");
		else if (v.is_integer()) v = Value((int)atof(e.Value.c_str()));
		else if (v.is_floating()) v = Value((double)(float)atof(e.Value.c_str()));
		else if (v.is_string()) v = Value(e.Value);
	}
}

extern LocationManager* TheLocationManager;
