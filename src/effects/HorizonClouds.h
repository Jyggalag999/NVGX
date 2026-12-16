#pragma once
#include "CloudCommon.h"
#include <string>
#include <vector>
#include <map>
#include <unordered_map>

// UNOFFICIAL: HorizonClouds (Effects\HorizonClouds.fx.hlsl) -- a second cloud renderer that follows "The Real-time Volumetric
// Cloudscapes of Horizon Zero Dawn" (Schneider & Vos, SIGGRAPH 2015) as closely as D3D9 / ps_3_0 allows: weather map (R coverage,
// G precipitation, B cloud type), a shell round a curved earth, shape and detail noise, curl distortion, a cone of light samples,
// a 1/16 march buffer reconstructed over 16 frames. A method only: no code from the talk or from Guerrilla.
// It replaces VolumetricClouds while on: CloudCommon::HorizonActive makes VolumetricClouds draw nothing, and the game's own cloud
// layers are hidden through VolumetricClouds' SKYTEX / culling path. Plan: _PLAN/HZD_CLOUDS_PLAN.md.
class HorizonCloudsEffect : public EffectRecord
{
public:
	HorizonCloudsEffect() : EffectRecord("HorizonClouds") {};

	struct SettingsStruct {
		int		ReflectionMapSize;		// the water reflection's sky map width in texels (read at start; 0 = march the reflection as before)
		float	RenderScale;			// cloud buffer size, a share of the screen each way, 0.25-1 (read at start)
		float	CloudBase, CloudTop;		// metres above sea level
		float	MaxDistance, HorizonStart;	// metres
		float	ShapeSize, DetailSize, CurlSize, CurlStrength, WeatherSize, RegionSize, TopSkew;
		float	CoverageChannel, AnvilBias;
		float	CoverageScale, CoverageBias, TypeBias, Density, Precipitation;
		float	Absorption, RainAbsorption, Forward, Powder, ConeRadius, HistoryPad;
		float	SunStrength, AmbientStrength, HazeDistance, Brightness;
		int		StepsUp, StepsHorizon, EmptyRun;
		float	WindSpeed, Evolution;
		float	AltoStrength, CirrusStrength, AltoAltitude, CirrusAltitude, AltoSize, CirrusSize, AltoDrift, CirrusDrift, CirrusStretch, AltoCoverage, CirrusCoverage, Erosion;
		bool	Layers;					// pass 14: the mid deck, a thin second volume above the low clouds
		float	MidCoverage, MidDensity, MidBase, MidTop;
		bool	SkipHidden, SkipClearSky, LightWeatherReuse, DeepLightSamples, SkipFarDetail, EarlyRayEnd;	// pass 14 speed-ups, each on its own to compare
		float	SharpBias;				// pass 14: the shape noise is read this many mips finer within 15 km (0 = off)
		float	StrayClouds;			// pass 11: how much of the weak coverage (the small lone cloudlets) stays; 1 = all
		float	EdgeSharpness, MaxStep;	// pass 10: how sharply the cloud edges turn solid; the longest full march step (m)
		float	EdgeDefinition;			// crisper edges on top of the look's EdgeSharpness (not owned by the look), 0-1
		bool	GameTime;
		bool	HoldUntilLoad;			// pass 9: in view the clouds change only slowly; big changes wait for a loading screen or a wait
		float	ChangeMinutes;			// real minutes for a full-range change in view
		float	AmbientTint, ShadowFloor;
		int		ScatterOctaves;		// multiple-scattering octaves (1 = the old beer pair)
		float	OctaveAttenuation, OctavePhase, BackScatter;
		float	GroundBounce;		// physical sky only: the share of the horizon light on the cloud bases
		float	TintR, TintG, TintB, ShadeTintR, ShadeTintG, ShadeTintB, TintStrength;	// cloud colour (0-255, sRGB); strength 0 = off
		float	CoverageFloor;			// least coverage everywhere in the layer (0 = off): "lots of clouds" in one slider
		float	Breaks, BreakSize;		// holes of blue carved in the cover: how much, and the size (m) of the field that places them
		float	CoverageSwing, SwingHours, AirDrift;	// cover that goes up and down over the game day; how fast the air masses move (share of the wind)
		float	AltoPatchSize;			// size (m) of the field that places the alto patches
		std::string	AltoTexture;		// the alto cell texture: a file name in Textures\Effects\HorizonClouds\High
		std::string	ForceClass;			// "auto" or pleasant / cloudy / rain / snow
		int		ForceVariant;		// -1 = by the weather's form ID, else the entry of the class's map pool
		std::string	WeatherMap;				// "auto" = the weather library; a file name in Textures\Effects\HorizonClouds\Weather forces that map
	};
	SettingsStruct	Settings = {};
	// One weather class's look (the sections Pleasant / Cloudy / Rain / Snow): its map pool and the pushes on the shared settings.
	struct ClassLook {
		std::vector<std::string> maps;
		float coverage = 0, type = 0, precip = 0, channel = 0, anvil = 0, density = 1, wind = 1, alto = 1, cirrus = 1, erosion = 1, hours = 0, mid = 0.35f;
		float rainCover = 0, rainRadius = 8000, rainType = 0.3f, rainDrop = 0;	// Rain and Snow only: the cover that follows the camera
	};
	ClassLook	Classes[5];			// 0 pleasant, 1 cloudy, 2 rain, 3 snow, 4 clearing (the sky after rain)
	// For the menu: what the sky's weather maps to right now.
	struct Info { std::string weather, map; int cls = 0, poolSize = 0, variant = 0; bool forcedClass = false, forcedMap = false; float clearing = 0; };
	Info		Current;
	// Cloud presets: named bundles of cloud settings, one file each (Data\NVGX\CloudPresets\<Name>.ini, sections Shaders.HorizonClouds.*).
	// Layered under the location and weather presets' own keys and over the settings file: UpdateSettings reads every key through Val.
	struct PresetRow { std::string section, key, value; };
	struct PresetFile { std::string name; std::vector<PresetRow> rows; std::unordered_map<std::string, size_t> index; };
	static std::vector<std::string> PresetNames();					// the *.ini names (no extension) in the cloud preset folder
	static bool LoadPresetFile(const std::string& name, PresetFile& out);
	static bool SavePresetFile(const std::string& name, const std::vector<PresetRow>& rows, std::string& message);
	static std::string CleanPresetName(const std::string& name);	// a name that is safe as a file name ("" = unusable)
	const std::string& ActivePreset() const { return activePreset; }
	float	Effective(const char* section, const char* key) { return Val(section, key); }	// the setting as the sky uses it (preset layered in)
	std::string	EffectiveText(const char* section, const char* key) { return ValS(section, key); }
	void	ReloadPreset() { presetReload = true; }					// the active preset's file changed
	// the menu edits a value the active preset sets: changes that line of the preset's file and uses it at once
	bool	SetPresetValue(const char* section, const char* key, const char* value);
	// the key (section = the menu's name, "Shaders.HorizonClouds.Main") as the sky uses it now: the preset's value when it sets one and no
	// location or weather preset does, else the setting; empty when neither has it
	bool	LiveValue(const char* section, const char* key, std::string& out);
	static std::vector<std::string> LookKeys();					// "section|key" the "Save current as" writes
	static std::string	PresetFolder();
	static std::vector<std::string> MapFiles(const char* folder = "Weather");	// the *.dds names (no extension) in a folder of the cloud textures

	struct ConstantsStruct {
		D3DXVECTOR4	Layer;		// x: layer bottom (m), y: top, z: max distance, w: horizon rule start
		D3DXVECTOR4	Shape;		// x: shape tile (m), y: detail tile, z: curl tile, w: curl strength
		D3DXVECTOR4	Weather;	// x: coverage scale, y: coverage bias, z: type bias, w: weather map tile (m)
		D3DXVECTOR4	Light;		// x: absorption, y: rain absorption gain, z: HG g, w: powder strength
		D3DXVECTOR4	March;		// x: steps up, y: steps at the horizon, z: frame, w: empty run
		D3DXVECTOR4	Wind;		// xy: wind offset (m), z: detail drift (m)
		D3DXVECTOR4	Dir;		// xy: wind direction, z: top skew (m)
		D3DXVECTOR4	Colour;		// x: sun, y: ambient, z: haze distance (m), w: density
		D3DXVECTOR4	State;		// x: precipitation, y: weather blend, z: cone radius, w: brightness
		D3DXVECTOR4	Layout;		// xy: one cloud-buffer texel in UV, z: history weight (0 = start over)
		D3DXVECTOR4	Blocks;		// xy: one march texel (4 x 4 block) in UV, zw: the block pixel marched this frame
		D3DXVECTOR4	High;		// x: alto strength, y: cirrus strength, z: alto altitude (m), w: cirrus altitude
		D3DXVECTOR4	Extra;		// x: region tile (m), y: coverage channel, z: anvil bias
		D3DXVECTOR4	Tone;		// x: ambient tint toward grey, y: shadow floor, z: ground bounce
		D3DXVECTOR4	Scatter;	// x: octaves, y: octave attenuation, z: octave phase, w: back-scatter
		D3DXVECTOR4	SkyTop, SkyLow;	// physical sky light (linear); SkyTop.w: share of it (0 = off or night)
		D3DXVECTOR4	Tint;		// rgb: tint of the sun light on the clouds (linear), w: strength
		D3DXVECTOR4	Tint2;		// rgb: tint of the sky light on the clouds (linear)
		D3DXVECTOR4	More;		// x: lightning glow soft cap
		D3DXVECTOR4	SkyData;	// the reflection's sky map: x: in use, yz: size (texels), w: 1 = draw every texel
		D3DXVECTOR4	ReflectData;	// x: strength in the reflection, yz: its size (texels), w: depth of the far plane
		D3DXVECTOR4	High2;		// x: alto tile (m), y: cirrus tile, z: alto drift (x wind), w: cirrus drift
		D3DXVECTOR4	Vary;		// x: coverage floor, y: breaks, z: break field tile (m), w: alto patch field tile (m)
		D3DXVECTOR4	Drift;		// xy: air-mass field offset (m), zw: break field offset (m)
		D3DXVECTOR4	Rain;		// x: rain cover, y: radius (m), z: cloud type inside it, w: base drop (m)
		D3DXVECTOR4	Fine;		// x: shape mip bias near the camera
		D3DXVECTOR4	Mid;		// x: mid deck cover (0 = off), y: density, z: base (m), w: top
		D3DXVECTOR4	Perf;		// x: skip hidden blocks, y: clear-sky skip on, z: light reuses the weather, w: 3 light samples deep inside
		D3DXVECTOR4	MapA, MapB;	// weather map A / B: xy uv offset, z cos, w sin of the turn picked for it
	};
	ConstantsStruct	Constants = {};
	D3DXMATRIX	PrevViewProj;	// TESR_HZDPrevViewProj
	D3DXMATRIX	ReflectInvVP, ReflectHistoryVP;	// TESR_HZDReflectInvVP / TESR_HZDReflectVP (the water reflection camera, last frame's main view)

	struct TexturesStruct {
		IDirect3DTexture9* HistoryTexture[2] = {};
		IDirect3DSurface9* HistorySurface[2] = {};
		IDirect3DTexture9* SkyTexture = nullptr;	// TESR_HZDSkyMap: the clouds over the upper sky, for the water reflection (technique 5)
		IDirect3DSurface9* SkySurface = nullptr;
		IDirect3DTexture9* CurrentTexture = nullptr;	// this frame's march: one pixel per 4 x 4 block of the cloud buffer
		IDirect3DSurface9* CurrentSurface = nullptr;
		IDirect3DTexture9* HistoryRead = nullptr;	// TESR_HZDHistory follows this one
		IDirect3DBaseTexture9* Shape = nullptr; IDirect3DBaseTexture9* Detail = nullptr;
		IDirect3DBaseTexture9* DetailFine = nullptr; IDirect3DBaseTexture9* DetailSoft = nullptr;	// Detail is one of these (the look)
		IDirect3DBaseTexture9* Curl = nullptr;
		IDirect3DBaseTexture9* WeatherA = nullptr; IDirect3DBaseTexture9* WeatherB = nullptr;
		IDirect3DBaseTexture9* Alto = nullptr; IDirect3DBaseTexture9* Cirrus = nullptr;
		IDirect3DTexture9* Sdf = nullptr;	// TESR_HZDSdf: how far the nearest cover is, per texel of the weather map (fraction of its tile)
	};
	TexturesStruct	Textures;

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	// The cloud shadow map (technique 3) into VolumetricClouds' shared TESR_CloudShadow, once a frame, before SunShadows reads it.
	void	RenderShadowMap(IDirect3DDevice9* Device);
	bool	ShouldRender();
	// Water reflection (technique 4, drawn by VolumetricClouds::DrawIntoReflection with this effect): set the reflection camera first.
	bool	RecentlyDrawn() const;
	bool	HasSkyMap() const;	// the water's screen-space reflection can take clouds from TESR_HZDSkyMap: it exists and is being refreshed
	// The technique DrawIntoReflection draws: 7 (reads the sky map) while the map is fresh, else 4 (marches the reflection itself).
	UINT	ReflectionTechnique() const { return Constants.SkyData.x > 0.5f ? 7 : 4; }
	void	SetReflectionCamera(const D3DXMATRIX& invVP, float strength, float width, float height, float farDepth);
	// Draws into the frame chain, in place of VolumetricClouds (ShaderManager.cpp, the same call site).
	void	RenderClouds(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface,
		IDirect3DSurface9* SourceSurface);

private:
	bool		loggedBoth = false;
	UINT		frame = 0, read = 0, shadowMapFrame = (UINT)-1;
	UINT		bufferWidth = 0, bufferHeight = 0;
	CloudWindClock	windClock;
	double		airX = 0.0, airY = 0.0, breakX = 0.0, breakY = 0.0;	// how far the air-mass and break fields have drifted (m)
	double		lastUpdateTime = -1.0;
	double		lastRenderTime = -1.0;
	double		skyMapTime = -1.0;			// when the sky map was last drawn into
	bool		skyMapBlend = false;		// the device blends A16B16G16R16F targets
	bool		resetHistory = true;
	D3DXMATRIX	lastViewProj;
	IDirect3DBaseTexture9*	MapTexture(const std::string& name);
	PresetFile	curPreset, prevPreset;				// the active cloud preset, and the one being left (fades over 8 s)
	std::string	activePreset;
	float		presetFade = 1.0f;
	bool		presetReload = true, presetInit = false;
	bool		presetEdited = false;				// a value of the active preset changed: read the settings again
	float		Val(const char* section, const char* key);
	std::string	ValS(const char* section, const char* key);
	const std::string* PresetText(const PresetFile& p, const char* section, const char* key) const;
	struct WeatherPick { std::string map; UInt32 key = 0; float ox = 0, oy = 0, cosR = 1, sinR = 0; float coverage = 0, type = 0, precip = 0, channel = 0, anvil = 0, density = 1, wind = 1, alto = 1, cirrus = 1; float erosion = 1, mid = 0.35f, rainCover = 0, rainRadius = 8000, rainType = 0.3f, rainDrop = 0; int cls = 0; UInt32 weatherId = 0; };
	WeatherPick PickWeather(TESWeather* weather);
	WeatherPick fromPick, shownPick;		// a changed variant or class fades over 8 s: the look being left, and the one shown last
	IDirect3DBaseTexture9*	fromMap = nullptr;
	float		pickFade = 1.0f;
	double		lastRainEnd = -1e9;		// game time (hours) the Rain class last showed; the Clearing class counts from it
	float		clearW = 0.0f;			// the clearing weight now, 0..1
	void		StepClearing();
	std::map<std::string, IDirect3DBaseTexture9*> mapCache;
	std::string	currentMapName;
	std::string	altoName;		// the alto texture loaded
	std::string	forcedName;		// the WeatherMap setting last seen (a preset can change it: the old map fades out)
	IDirect3DBaseTexture9*	forcedFrom = nullptr;
	float		forcedFade = 1.0f;
	// Pass 9 (HoldUntilLoad). The clouds shown ease toward what the weather and settings ask for; a change over kHoldThreshold of a
	// value's range, a different weather map or class, and every pattern size wait for a snap point (FindSnap), where all apply at once.
	bool	FindSnap(double now);					// true while the clouds take the live values at once
	void	ApplyHold(bool snap, float dt);			// eases / holds the live constants (UpdateConstants)
	double	snapUntil = -1.0;						// real seconds: values still settle after a load
	bool	snapping = false;						// the last FindSnap: UpdateSettings may switch the cloud preset
	bool	snapResets = false;						// start the cloud history over when that window closes
	TESObjectCELL*	seenCell = nullptr;				// last frame's place and time, to see loads, doors, waits
	TESWorldSpace*	seenWorld = nullptr;
	bool	seenInterior = false;
	float	seenX = 0.0f, seenY = 0.0f;
	double	seenHours = -1.0, waitFrom = -1.0;		// game hours; waitFrom: at the opening of the wait / sleep menu
	const char*	snapWhy = "first draw";
	double	snapHours = 0.0;
	WeatherPick heldPick;							// the weather map and class pushes shown
	float	shown[96] = {};							// the eased constants, in ApplyHold's order
	bool	haveShown = false;
	bool	waiting = false;						// a change is waiting for the next snap point
	// Clear-sky skip: the distance field of the weather map shown, rebuilt when the map or the cover threshold changes.
	bool	UpdateSdf(const std::string& map, float channel, float threshold);
	struct CoverGrid { std::vector<unsigned char> r, g; };	// per cell of a 128 x 128 grid over the map: the highest R and G in it
	std::map<std::string, CoverGrid> coverGrids;
	std::string	sdfMap;
	float	sdfChannel = -1.0f, sdfThreshold = -1.0f;
	float	rainLight = 0.0f;						// rain darkening of the light, eased over 30 s
public:
	std::string	HoldStatus() const;					// for the menu; empty when HoldUntilLoad is off
	// Pass 14, the Look key: 0 Soft decks, 1 Crisp cumulus (fixed values for the keys a look owns: they win over every preset and
	// setting), 2 Custom (owns nothing).
	static const int kLookCount = 3;
	static const char*	LookName(int look);
	static const char*	LookText(int look);		// two lines for the menu
	static const char*	LookValue(int look, const char* section, const char* key);	// null when the look does not own the key
	int		ActiveLook() const { return activeLook; }
private:
	int		activeLook = -1, wantLook = 0;		// shown / asked for (with the hold on they differ until a snap point)
public:
};
