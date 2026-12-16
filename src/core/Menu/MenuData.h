#pragma once
/*
* What the menu pages need from the rest of the plugin, as one interface. The game implements it in
* MenuDataGame.cpp (the only menu file that touches the engine singletons); the preview program in
* tools/MenuPreview implements it with fake data. This header is engine-free (std only).
*/

#include "../Locations/LocationStatus.h"
#include "../Locations/LocationConfig.h"
#include <string>
#include <vector>
#include <map>
#include <set>

struct MenuNode {
	char			Section[64] = {};	// full path, e.g. "Shaders.Bloom.Main"
	char			Key[40] = {};
	char			Value[512] = {};
	std::string		Description;
	unsigned		Type = 0;			// MenuNodeType
};

namespace MenuNodeType {
	enum { Boolean = 0, Integer = 1, Float = 2, String = 3 };	// same values as SettingManager::Configuration::NodeType
}

struct MenuTiming {
	std::string		name;
	float			update, render, total;
};

struct MenuCloudLooks {	// the volumetric clouds' look library (VolumetricClouds.cpp)
	bool			loaded = false, enabled = false;
	std::string		a, b, forced;	// look showing, look fading in ("" none), ForceLook
	float			t = 0.0f;		// the fade 0..1
	std::vector<std::string> names;
};

struct MenuCloudsInfo {	// the Clouds renderer's weather state (HorizonClouds.cpp)
	bool			available = false;
	std::string		weather, map;			// the sky's weather (editor ID), the weather map it uses now
	int				cls = 0, poolSize = 0, variant = 0;	// class 0 pleasant, 1 cloudy, 2 rain, 3 snow
	bool			forcedClass = false, forcedVariant = false;
	std::string		hold;					// HoldUntilLoad's status line, empty when off
	bool			on = false;				// HorizonClouds is enabled: the classic clouds draw nothing
	std::vector<std::string> maps;			// the weather map files
	std::vector<std::string> altoMaps;		// the high-layer texture files (for AltoTexture)
	float			clearing = 0.0f;		// the clearing weight now, 0..1
	std::vector<std::string> pool[5];		// each class's map list
};

struct MenuCloudPresetRow { std::string section, key, value; };
struct MenuCloudPresetInfo {	// the Clouds page's cloud presets (HorizonClouds.cpp: Data\NVGX\CloudPresets\*.ini)
	std::vector<std::string> names;			// the preset files
	std::string		active;					// the one in use ("" = none)
	std::string		source;					// where the choice comes from: "settings", "location preset X", "weather preset X"
	std::string		folder;					// where the files are
	std::vector<MenuCloudPresetRow> rows;	// the active preset's values
	std::vector<MenuCloudPresetRow> look;	// the keys a preset usually holds, with their value now (for adding keys and Save current as)
};

struct MenuInstalled {
	bool			worldspace = false;
	std::string		plugin;
};

class IMenuData {
public:
	virtual ~IMenuData() {}

	// ---- settings tree (sidebar, search, pages)
	virtual void	MenuSections(std::vector<std::string>& out, const char* parent) = 0;		// parent null = top level
	virtual void	MenuSettings(std::vector<MenuNode>& out, const std::string& section) = 0;
	virtual bool	FillNode(MenuNode& out, const std::string& section, const std::string& key) = 0;
	virtual void	SearchIndex(std::vector<std::pair<std::string, std::string>>& out) = 0;	// (path, lower-case blob of names below it)
	virtual bool	DefaultValue(const MenuNode& node, bool preset, std::string& out) = 0;
	virtual bool	IsPresetOverridden(const char* section, const char* key) = 0;

	// ---- writes (the caller queues ApplyChanges once per frame)
	virtual void	SetSetting(const MenuNode& node) = 0;
	virtual bool	SetLiveSetting(const MenuNode& node) { return false; }	// written without a full reload; false = use SetSetting and ApplyChanges
	virtual void	SetPresetSetting(const MenuNode& node) = 0;
	virtual void	RemovePresetSetting(const char* section, const char* key) = 0;
	virtual void	SetBool(const char* section, const char* key, bool value) = 0;
	virtual void	ApplyChanges() = 0;			// LoadSettings + refresh of the menu colors
	virtual bool	HasUnsaved() = 0;
	virtual bool	Save() = 0;					// false: something could not be written
	virtual std::string SaveDestination() = 0;	// preset INIs Save will write, "" if only the settings file
	virtual void	Revert(const std::set<std::string>& toggledShaders) = 0;

	// ---- shaders / performance
	virtual bool	ShaderEnabled(const std::string& name) = 0;
	virtual void	ToggleShader(const std::string& name) = 0;
	virtual void	Timings(std::vector<MenuTiming>& rows, float& shadowMaps) = 0;
	virtual std::string OcclusionStatus() = 0;
	virtual std::string DxvkStatus() = 0;						// which DXVK runs and what DisableTMSAAWithDXVK did
	virtual std::string DxvkPath(const char* key) { return std::string(); }	// what the compute switch did lately ("Compute (Bloom)"), "" when nothing ran
	virtual bool DxvkCompute() = 0;								// our DXVK build's compute extension is there
	virtual void	ForceWeather(const std::string& name) = 0;
	virtual bool	ForceRain(bool on, std::string& message) = 0;				// a rainy weather held (on) or released to the climate (off)
	virtual bool	ForceSnow(bool on, std::string& message) = 0;				// a snow weather held (on) or released to the climate (off)
	virtual std::string CurrentWeather() = 0;						// editor ID of the sky's current weather, "" if none
	virtual bool	SaveWeatherPreset(const std::string& weather, const std::string& slot, bool worldspace, std::string& message) = 0;	// NVR preset Weather_<weather>[@<worldspace>][_<slot>]
	virtual bool	SaveLocationSlotPreset(const std::string& slot, std::string& message) = 0;	// NVR preset <top location preset>_<slot>
	virtual std::string WeatherPresetPath(const std::string& weather, const std::string& slot, bool worldspace) = 0;					// "" if that preset does not exist
	virtual std::string WeatherFileName(const std::string& weather, const std::string& slot, bool worldspace) = 0;
	virtual void	SetSlotPreview(const std::string& slot) = 0;	// time slots: show this slot while the menu is open ("" none, "Plain")
	virtual bool	TimeSlotsEnabled() = 0;							// WeatherPresets.TimeSlots
	virtual std::vector<std::string> LutFiles() = 0;				// *.dds in Data\Textures\Effects\LUT
	virtual std::string LutFile() = 0;								// Shaders.Lut.Main File
	virtual void	SetLutFile(const std::string& file) = 0;
	virtual bool	SaveLutToWeatherPreset(std::string& message) = 0;	// current weather (or previewed slot) preset
	virtual bool	BakeLut(const std::string& name, std::string& message) = 0;	// File + grade -> <name>.dds, switch to it
	virtual void	ResetLutGrade() = 0;
	virtual bool	WeatherPresetsEnabled() = 0;											// WeatherPresets.Enabled
	virtual bool	DumpWeathers(std::string& message) = 0;								// Data\KEYWORDS\NVR_Weathers.ini
	virtual void	CloudLooks(MenuCloudLooks& out) = 0;								// cloud looks: what is showing, the library
	virtual void	CloudLooksNext() = 0;												// another look from the current weather's pool, faded in
	virtual void	SetForceLook(const std::string& name) = 0;							// "" = pick by weather
	virtual std::string WeatherLookPool(const std::string& weatherEditorId, std::vector<std::string>& pool) = 0;	// the looks a weather draws from; returns where the pool comes from ("" none)
	virtual void	CloudPresets(MenuCloudPresetInfo& out) {}							// the Clouds page: cloud preset files, the active one
	virtual bool	SaveCloudPreset(const std::string& name, const std::vector<MenuCloudPresetRow>& rows, std::string& message) { return false; }	// write a preset file (the active one reloads)
	// a setting the active cloud preset sets: its value there and the preset's name (false: the setting is used)
	virtual bool	CloudPresetValue(const char* section, const char* key, std::string& value, std::string& preset) { return false; }
	virtual bool	SetCloudPresetValue(const char* section, const char* key, const char* value) { return false; }
	virtual bool	CloudLookValue(const char* section, const char* key, std::string& value, std::string& look) { return false; }	// a key the Look owns
	virtual std::string	CloudLookName(int look) { return std::string(); }
	virtual std::string	CloudLookText(int look) { return std::string(); }
	virtual void	CloudsInfo(MenuCloudsInfo& out) {}									// the Clouds page: weather class, map and the files to pick from
	virtual bool	SkyColorsActive() = 0;												// Shaders.SkyColors: hook installed and the tables in use
	virtual bool	SkyColorsCopyWeather(std::string& message) = 0;						// the current weather's colours -> all five time tables
	virtual bool	SkyColorsCopyCurrent(int time, std::string& message) = 0;			// the colours on screen -> one time table (SkyColors::kTimeSections order)

	// ---- style
	virtual void	StyleRgb(const char* key, unsigned char out[3]) = 0;	// AccentColor, BackgroundColor, PanelColor, FrameColor, TextColor, CursorColor
	virtual bool	CursorMatchesAccent() = 0;

	// ---- menu
	virtual void	CloseMenu() = 0;
	virtual void	OpenLocationsWindow() = 0;		// switch the open menu to the Locations window
	virtual std::string LocationsKeyName() = 0;
	virtual std::string KeyName(int scancode) = 0;			// DirectInput scancode as text
	virtual void	BeginKeyCapture() = 0;					// Keybinds page: capture the next key press
	virtual void	CancelKeyCapture() = 0;
	virtual bool	KeyCaptureActive() = 0;					// true until PollCapturedKey delivered
	virtual int		PollCapturedKey() = 0;					// -1 nothing yet, else a scancode (1 = Esc = cancel)
	virtual float	SettingF(const char* section, const char* key) = 0;
	virtual int		SettingType(const char* section, const char* key) = 0;	// MenuNodeType, -1 if unknown

	// ---- Locations
	virtual bool	PresetEditor() = 0;
	virtual const LocationStatus&		LocStatus() = 0;
	virtual const Locations::LocationConfig& LocConfig() = 0;
	virtual void	LocReload() = 0;
	virtual void	LocPreviewPreset(const std::string& path, const std::string& text) = 0;	// unsaved editor text, applied at once
	virtual void	LocEndPreview(const std::string& path) = 0;
	virtual bool	LocCommitPreview(const std::string& path, const std::string& text) = 0;	// saved; false: reload instead
	virtual bool	LocPresetActive(const std::string& path) = 0;
	virtual const MenuInstalled* FindInstalled(const std::string& editorId) = 0;
	virtual bool	CanGoTo() = 0;
	virtual bool	RequestGoTo(const std::string& editorId) = 0;
	virtual std::string GoStatus() = 0;
	virtual const char* FeatureName(int feature) = 0;
};

IMenuData& Data();	// the game's (MenuDataGame.cpp) or the preview's implementation
