#pragma once

#define TOML11_PRESERVE_COMMENTS_BY_DEFAULT
#include "../lib/toml11/toml.hpp"
#include <set>


struct SettingsMainStruct {

	struct MainStruct {
		bool	RemoveUnderwater;
		bool	ForceMSAA;
		bool	DisableTMSAAWithDXVK;
		bool	ForceReflections;
		bool	RemovePrecipitations;
		bool	MemoryHeapManagement;
		bool	MemoryTextureManagement;
		bool	ReplaceIntro;
        bool    SkipFog;
        bool    RenderEffects;
        bool    RenderPreTonemapping;
		bool	FrameChain;
		bool	ChainUsesGameTexture;
		bool	DedicatedGodRays;
		bool	SlimDepthBuffer;
		bool	DedicatedAO;
		bool	CompositeFog;
		bool	MergedPointShadows;
		bool	CubeMapFaceCulling;
		bool	SkipUnusedCubeMap;
		bool	CubeMapCameraCulling;
		bool	LampShadowSplit;
		bool	LampShadowFarEveryOther;	// far lamps redraw their shadow cube every second frame
		int		LampShadowNearDistance;		// units: lamps closer than this redraw every frame
		bool	NormalsPacked10;			// Normals buffer as 10-bit A2B10G10R10 (4 bytes/pixel) instead of fp16
		bool	NormalsSinglePass;			// Normals: skip the two blur passes
		bool	WaterReflectionSkip;		// skip the game's water reflection render while no water was drawn
		int		WaterReflectionSkipFrames;	// frames without water before it is skipped
		bool	WaterReflectionHalfRate;	// reflection redrawn every other frame while water covers little of the screen
		float	WaterReflectionSmallShare;	// screen share (0-1) under which water counts as small
		int		LampShadowSplitStableFrames;
		int		LampShadowSplitRebuildFaces;
		int		LampShadowSplitRefreshFrames;
		int		LampShadowSplitPool;
		bool	PartialShadowAtlasUpdate;
		bool	StaggeredSunShadows;
		bool	SkipRedundantConstants;	// p84 port: skip shader-constant uploads the device already holds (live)
		bool	SharedShadowWalk;
		bool	PortalLightPriority;		// interiors: shadow slots go to lamps that can light what the camera sees (room/portal graph), not just the nearest (live)
		bool	PortalCullUnshadowed;		// with PortalLightPriority: lamps behind walls also stay out of the unshadowed tracked lights (live)
		bool	HiddenObjectCulling;		// Vegas Shaders port: skip later lamp-only passes of objects that drew 0 pixels (needs a restart to switch on)
		UInt8	HiddenObjectCullingMaxAge;	// oldest occlusion answer (frames) that counts, 1-7
		bool	OriginalBehaviour;		// Main.Main.Compat: true forces every p84-port feature and p84 perf port off (stock NVR code paths)
		bool	BatchScriptSettings;	// script NVRSetSetting calls rebuild the settings once per frame (false = on every call, as in stock NVR)
		UInt8	AnisotropicFilter;
		UInt16	ScreenshotKey;
		bool	HDRScreenshot;
		float	FarPlaneDistance;
	};
	
	struct FrameRateStruct {
		bool	SmartControl;
		bool	SmartBackgroundProcess;
		UInt32	SmartControlFPS;
		UInt32  BackgroundThreadPriority;
		float	FlowControl;
	};

	struct CullingProcessStruct {
		bool EnableCulling;
		bool EnableReflectionCulling;
		float CullMinSize;
		float CullMinSizeReflection;
	};

	struct OcclusionCullingStruct {
		bool	Enabled;
		bool	OccludingStatic;
		bool	OccludedStatic;
		bool	OccludedDistantStatic;
		bool	OccludedDistantStaticIC;
		UInt32	OcclusionMapRatio;
		float	OccludingStaticMin;
		float	OccludedStaticMin;
		float	OccludedStaticMax;
		float	OccludedDistantStaticMax;
	};

	struct CameraModeStruct {
		bool		Enabled;
		bool		ChasingFirst;
		bool		ChasingThird;
		UInt8		Crosshair;
		NiPoint3	Offset;
		NiPoint3	AimingOffset;
		NiPoint3	DialogOffset;
		float		FoV;
	};
	
	struct IKFootStruct {
		bool		Enabled;
		float		Coeff;
		float		CoeffThigh;
		float		CoeffCalf;
		float		CoeffFoot;
		float		CoeffToe;
	};

	struct EquipmentModeStruct {
		bool		Enabled;
		bool		SleepingEquipment;
		bool		SwimmingEquipment;
		UInt16		TorchKey;
		UInt16		CombatEquipmentKey;
		float		DualBlockDelay;
		NiPoint3	ShieldOnBackPos;
		NiPoint3	ShieldOnBackRot;
		NiPoint3	WeaponOnBackPos;
		NiPoint3	WeaponOnBackRot;
		NiPoint3	TwoHandWeaponOnBackPos;
		NiPoint3	TwoHandWeaponOnBackRot;
		NiPoint3	BowOnBackPos;
		NiPoint3	BowOnBackRot;
		NiPoint3	StaffOnBackPos;
		NiPoint3	StaffOnBackRot;
		NiPoint3	TorchOnBeltPos;
		NiPoint3	TorchOnBeltRot;
	};

	struct GrassModeStruct {
		bool	Enabled;
	};

	struct MountedCombatStruct {
		bool		Enabled;
		NiPoint3	WeaponOnBackPos;
		NiPoint3	WeaponOnBackRot;
		NiPoint3	TwoHandWeaponOnBackPos;
		NiPoint3	TwoHandWeaponOnBackRot;
		NiPoint3	BowOnBackPos;
		NiPoint3	BowOnBackRot;
		NiPoint3	StaffOnBackPos;
		NiPoint3	StaffOnBackRot;
	};
	
	struct SleepingModeStruct {
		bool	Enabled;
		UInt8	Mode;
	};
	
	struct WeatherModeStruct {
		bool		Enabled;
		NiPoint3	CoeffNight;
		NiPoint3	CoeffFog;
		NiPoint3	CoeffSun;
	};
	
	struct ShadowModeStruct {
		float	NearQuality;
	};

	struct ShadersStruct {
		bool Blood;
		bool Grass;
		bool HDR;
		bool NightEye;
		bool POM;
		bool Skin;
		bool Terrain;
		bool Water;
		bool Extra;
	};


	struct MenuStruct {
		UInt8	KeyEnable;
		UInt8	KeySave;
		UInt8	KeyLocations;
		UInt8	KeySeeThrough;		// menu open: switches see-through edit mode (faint backgrounds)
		float	EditOpacity;		// background opacity in see-through mode (0..1)
		UInt8	AccentColor[3];
		UInt8	BackgroundColor[3];
		UInt8	PanelColor[3];
		UInt8	FrameColor[3];
		UInt8	TextColor[3];
		UInt8	CursorColor[3];
		bool	CursorMatchesAccent;
		bool	PlainFont;			// body text in Inter instead of Rye
	};

	struct PurgerStruct {
		bool	Enabled;
		bool	PurgeTextures;
		bool	PurgeCells;
		UInt16	Key;
		int		Time;
	};

	struct GravityStruct {
		bool	Enabled;
		float	Value;
	};

	struct DodgeStruct {
		bool	Enabled;
		bool	DoubleTap;
		UInt8	AcrobaticsLevel;
		float	DoubleTapTime;
	};
	
	struct FlyCamStruct {
		bool	Enabled;
		UInt8	KeyAdd;
		UInt8	KeySubtract;
		float	ScrollMultiplier;
		float	StepValue;
	};

	struct LocationsStruct {
		float	BlendSeconds;
		float	BlendHz;		// NVR value writes per second during a blend (each write = one settings rebuild); 0 = every frame
		bool	DebugLog;
		bool	PresetEditor;
	};

	struct WeatherPresetsStruct {
		bool	Enabled;				// weather layer on top of Locations (exteriors)
		bool	FollowGameTransition;	// blend with Sky::weatherPercent instead of BlendSeconds
		float	BlendSeconds;
		bool	TimeSlots;				// NVR values follow the time of day between Weather_<id>_<slot> presets
		float	DawnStart, DayStart, MiddayStart, DuskStart, NightStart, LateNightStart;	// hours; -1 = climate (Midday/LateNight: unused)
	};

	struct ProfilerStruct {
		bool	Enabled;			// log GPU time per effect / shadow map pass
		float	IntervalSeconds;
		bool	AutoBenchmark;		// alternate the Performance preset off/on every AutoBenchmarkSeconds and write a CSV row per window
		float	AutoBenchmarkSeconds;
		bool	CellChangeTiming;	// log a [CellChange] line with frame times and settings work for 300 frames after each location change
		bool	WorldBreakdown;		// per-category GPU time of the world render in the [GPU] report (needs Enabled)
		bool	StartupLog;			// [Startup] stage lines + loaded DLL list in NVGX.log
		bool	MemoryLog;			// [Mem] address space / NVGX heap lines in NVGX.log
		float	MemoryLogSeconds;	// seconds between two timed [Mem] lines (0 = only marks and cell changes)
		bool	Csv;				// append each report to NVGX.profile.csv (one row per number) plus a system-info block per session
	};

	struct DevelopStruct {
		bool    DebugMode;       // enables hotkeys to print textures
		UInt8	TraceShaders;
	};

	MainStruct					Main;
	CullingProcessStruct		CullingProcess;
	OcclusionCullingStruct		OcclusionCulling;
	CameraModeStruct			CameraMode;
	IKFootStruct				IKFoot;
	EquipmentModeStruct			EquipmentMode;
	FrameRateStruct				FrameRate;
	GrassModeStruct				GrassMode;
	MountedCombatStruct			MountedCombat;
	SleepingModeStruct			SleepingMode;
	WeatherModeStruct			WeatherMode;
	ShadowModeStruct			ShadowMode;
	ShadersStruct				Shaders;
	MenuStruct					Menu;
	PurgerStruct				Purger;
	GravityStruct				Gravity;
	DodgeStruct					Dodge;
	FlyCamStruct				FlyCam;
	DevelopStruct				Develop;
	LocationsStruct				Locations;
	WeatherPresetsStruct		WeatherPresets;
	ProfilerStruct				Profiler;
};

typedef std::vector<UInt32> FormsList;

struct SettingsWaterStruct {
	float choppiness;
	float waveWidth;
	float waveSpeed;
	float reflectivity;
	float causticsStrength;
	float causticsStrengthS;
	float shoreFactor;
	float shoreMovement;
	float turbidity;
	float inScattCoeff;
	float inExtCoeff_R;
	float inExtCoeff_G;
	float inExtCoeff_B;
	float depthDarkness;
};


struct SettingsColoringStruct {
	float Strength;
	float BaseGamma;
	float Fade;
	float Contrast;
	float Saturation;
	float Bleach;
	float BleachLuma;
	float ColorCurve;
	float ColorCurveR;
	float ColorCurveG;
	float ColorCurveB;
	float EffectGamma;
	float EffectGammaR;
	float EffectGammaG;
	float EffectGammaB;
	float Linearization;
};


struct SettingsWeatherStruct {
	char					LowerLayer[80];
	char					UpperLayer[80];
	UInt8					WindSpeed;
	UInt8					CloudSpeedLower;
	UInt8					CloudSpeedUpper;
	UInt8					TransDelta;
	UInt8					SunGlare;
	UInt8					SunDamage;
	float					FogNearDay;
	float					FogNearNight;
	float					FogFarDay;
	float					FogFarNight;
	TESWeather::ColorData	Colors[TESWeather::kNumColorTypes];
	float					HDR[14];
};

typedef std::map<std::string, SettingsWaterStruct> SettingsWaterMap;
typedef std::map<std::string, SettingsColoringStruct> SettingsColoringMap;
typedef std::map<std::string, SettingsWeatherStruct> SettingsWeatherMap;
typedef std::vector<std::string> StringList;
typedef toml::basic_value<toml::preserve_comments, std::map, std::vector> tomlValue;

struct SettingChange {
	std::string	Section;
	std::string	Key;
	float		Value;
};

class SettingManager : public SettingManagerBase {
public:
	class Configuration {
	public:
		enum NodeType {
			Boolean	 = 0,
			Integer  = 1,
			Float    = 2,
			String   = 3,
		};
		
		struct SectionPosition {
			char* Start;
			char* End;
			bool Found;
		};

		class ConfigNode {
		public:
			char		Section[40];
			char		Key[40];
			char		MidSection[80];
			char		Value[512];		// long enough for a comma list such as the cloud maps; every copy into it is bounded
			std::string Description;
			bool		Reboot;
			UInt32		Type;
			
			bool operator < (const ConfigNode& Node) const { return (strcoll(Key, Node.Key) < 0 ? true : false); }
		};

		typedef	std::vector<ConfigNode> SettingList;

		void			Init();
		bool			FillNode(ConfigNode* Node, const char* Section, const char* Key);
		void			FillSections(StringList* Sections, const char* ParentSection);
		void			FillSettings(SettingList* Nodes, const char* Section);
		void			SetValue(ConfigNode* Node, bool abKeepCache = false);	// abKeepCache: drop only this key from ValueCache
		void			SetPresetValue(ConfigNode* Node);	// writes the user's override of a Performance preset value (_Preset.Performance.<Section>.<Key>)
		bool			RemovePresetValue(const char* Section, const char* Key);	// deletes that override (back to the preset's default); true if one existed
		bool			GetValue(const char* Section, const char* Key, char* Value); // cached FillNode value; Value must hold ConfigNode::Value (512)
		bool			PresetActive();	// Main.Main.Performance PerformancePreset (user value, else default); cached until the config changes
		bool			PresetLookup(const char* Section, const char* Key, tomlValue& Out); // value the Performance preset sets for this key, if active and listed
		int				PresetState = -1;	// cache of PresetActive: -1 unknown, 0 off, 1 on
		void			CreateWeatherSection(const char* WeatherName, TESWeather* Weather);
		tomlValue*		FindSection(tomlValue* table, StringList* keys);

		tomlValue		TomlConfig;
		tomlValue		DefaultConfig;
		std::set<std::string> MenuWritten;	// "Section|Key" the menu switched at runtime: counts as a user key until the file is read again (HasUserKey)
		tomlValue		UserSnapshot;	// the user's toml as loaded (reading a default writes it into TomlConfig, so TomlConfig can't say what the user set)
		// Keys the user's file did not have, with the default that was copied into TomlConfig. A save leaves out the ones
		// nobody changed, so a later retune of a default still reaches the user. {"_Section.Path", "Key"} -> value.
		std::map<std::pair<std::string, std::string>, tomlValue> DefaultFilled;
		void			StripDefaults(tomlValue& Out);	// removes those keys (and the tables left empty) from a copy about to be saved
		// Read cache for GetValue. Cleared whenever TomlConfig/DefaultConfig change (Init, SetValue).
		// All callers are on the game/render main thread, so no locking.
		std::unordered_map<std::string, std::pair<bool, std::string>> ValueCache; // "Section\x1fKey" -> (found, Node.Value)
		// "SectionKey" -> NodeType, or -1 when the key is not a setting. Types come from the defaults, which never change
		// at runtime, so this is only cleared by Init.
		std::unordered_map<std::string, int> TypeCache;
		bool			configLoaded;
		char*			Config;
		char*			ConfigB;
		UInt32			FileSize;
	};

	static void				Initialize();
	void					LoadSettings();
	bool					SetSettingLive(Configuration::ConfigNode* Node); // a menu number the effects alone read: no full reload; false = not that kind, nothing written
	void					FlushPendingReload(); // runs the LoadSettings that script/Locations setters deferred (once, however many values changed)
	bool					SaveSettings();	// false: the file could not be written
	int						GetSettingI(const char* Section, const char* Key);
	float					GetSettingF(const char* Section, const char* Key);
	char*					GetSettingS(const char* Section, const char* Key, char* Value);	// Value holds 80 bytes: a longer text is cut
	char*					GetSettingS(const char* Section, const char* Key, char* Value, size_t Size);	// bounded to Size bytes
	float					GetSettingTransition(const char* Section, const char* Key, bool isExterior, float isDaytime);
	void					SetSetting(const char* Section, const char* Key, float Value);
	void					SetSetting(const char* Section, const char* Key, int Value);
	void					SetSetting(const char* Section, const char* Key, bool Value);
	void					SetSettingS(const char* Section, const char* Key, char* Value);
	void					SetSettingF(const char* Section, const char* Key, float Value);
	// Blend writes (Locations): a Shaders.* float the effects read in their UpdateSettings. Writes just that value
	// and asks the effects to re-read (SettingsChanged) instead of a full LoadSettings. Anything LoadSettings itself
	// reads (Main.*, Shaders.Coloring, Shaders.Water) or that is not a float goes through SetSettingF.
	void					SetSettingFast(const char* Section, const char* Key, float Value);
	// p84 key aliases: a p84 preset names some settings differently. These read the user's toml only (never written);
	// false when the key is absent or has another type. Use as: ours if present in the user's toml, else the alias.
	bool					HasUserKey(const char* Section, const char* Key);
	bool					GetAliasF(const char* Section, const char* Key, float& Out);
	bool					GetAliasB(const char* Section, const char* Key, bool& Out);
	bool					GetAliasS(const char* Section, const char* Key, std::string& Out);
	bool					Original() const { return SettingsMain.Main.OriginalBehaviour; }
	int						GetSettingType(const char* Section, const char* Key); // Configuration::NodeType, or -1 if the setting doesn't exist
	UInt32					SetSettingBatch(const std::vector<SettingChange>& Changes); // sets many values, one deferred reload (FlushPendingReload); returns how many were set
	void					SetSetting(Configuration::ConfigNode* Node);
	void					SetPresetSetting(Configuration::ConfigNode* Node);	// edits the Performance preset's value for this key (marks unsaved)
	void					RemovePresetSetting(const char* Section, const char* Key);	// back to the preset's default value (marks unsaved)
	bool					IsPresetOverridden(const char* Section, const char* Key); // true while the Performance preset supplies this key's value (the menu shows a PRESET badge; the row stays editable)
	void					Increment(const char* Section, const char* Key);
	void					Decrement(const char* Section, const char* Key);
	void					SetSettingWeather(const char* Section, const char* Key, float Value);
	void					FillMenuSections(StringList* Sections, const char* ParentSection);
	void					FillMenuSettings(Configuration::SettingList* Settings, const char* Section);
	void					GetFormList(const char* Name, FormsList* SettingsList);
	void					CreateNode(Configuration::ConfigNode* Node, const char* Section, const char* Key, float Value, bool Reboot);
	void					CreateNode(Configuration::ConfigNode* Node, const char* Section, const char* Key, int Value, bool Reboot);
	void					CreateNode(Configuration::ConfigNode* Node, const char* Section, const char* Key, bool Value, bool Reboot);
	void					CreateNodeS(Configuration::ConfigNode* Node, const char* Section, const char* Key, const char* Value, bool Reboot);
	bool					GetMenuShaderEnabled(const char* Name);
	void					SetMenuShaderEnabled(const char* Name, bool enabled);
	bool					GetMenuMiscEnabled(const char* Name);
	void					SetMenuMiscEnabled(const char* Name, bool enabled);
	SettingsWaterStruct*	GetSettingsWater(const char* PlayerLocation);
	SettingsColoringStruct* GetSettingsColoring(const char* PlayerLocation);
	SettingsWeatherStruct*	GetSettingsWeather(const char* WeatherName);
	void					SetSettingsWeather(TESWeather* Weather);
	bool					IsShaderForced(const char* Name);

	template <typename T> static std::string	ToString(const T Value);
	template <typename T> static T				FromString(const char* Value);
	static void									SplitString(const char* String, const char* Delimiter, StringList* Values);
	template <typename T> static void			FillFromString(const char* String, const char* Delimiter, T* Values);

	Configuration					Config;
	bool							GameLoading;
	bool							SettingsChanged;
	bool							hasUnsavedChanges;
	bool							ReloadPending; // SetSettingF changed values; the settings structs are rebuilt once by FlushPendingReload
	UInt32							ReloadCount = 0;	// FlushPendingReload rebuilds so far (Locations blend cost log)
	double							ReloadMsTotal = 0.0;
	float							ReloadMsMax = 0.0f;	// slowest rebuild since the last ReloadMsMax reset
	UInt32							FastCount = 0;		// SetSettingFast writes so far (no LoadSettings)
	UInt32							UpdateCount = 0;	// effect/shader UpdateSettings passes (SettingsChanged) so far
	double							UpdateMsTotal = 0.0;
	float							UpdateMsMax = 0.0f;
	SettingsMainStruct				SettingsMain;
	SettingsWaterMap				SettingsWater;
	SettingsColoringMap				SettingsColoring;
	SettingsWeatherMap				SettingsWeather;

private:
	void					FilterMenuSections(StringList* Sections, const char* ParentSection);
};
