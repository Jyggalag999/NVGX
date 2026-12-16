#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "CloudCommon.h"

// UNOFFICIAL: volumetric clouds (Effects\VolumetricClouds.fx.hlsl) -- a layer of 3D clouds marched and lit by the sun, in
// place of the game's flat cloud layers. Each frame: a march of one pixel in four of a low-resolution grid, a temporal pass
// that keeps the other three from earlier frames, then a full-resolution composite over the sky at the start of the HDR
// chain. Coverage follows the game's current weather (its own cloud textures, or its type); the light follows its sun and
// sky colours. The game's cloud layers are hidden (SKYTEX.pso, TESR_CloudsHide) in the main view only.
// Ported from Vegas Shaders (adeesababa), commit 2bf51104: the D3D9 path only (no towers,
// physical sky, RenderScale or Vulkan passes).
// Cloud shadows (the sun's light under a cloud dims, in SunShadows.fx.hlsl) and the clouds in the water reflection are ported too.
class HorizonCloudsEffect;
class VolumetricCloudsEffect : public EffectRecord
{
public:
	VolumetricCloudsEffect() : EffectRecord("VolumetricClouds") {};

	struct SettingsStruct {
		float	Base, Thickness;				// metres
		float	Coverage[4];					// pleasant, cloudy, rainy, snow
		float	TypeBias[4];					// flat layers (-1) .. tall heaps (+1), the same four
		float	CoverageScale;					// multiplies the final coverage (for per-weather presets)
		float	MinSkyFill;						// least share of the sky around the player that has cloud (0 = no floor)
		float	Density;
		float	ShapeSize, DetailSize, WeatherSize;	// metres per tile of each noise texture
		float	Erosion;
		float	SunStrength, AmbientStrength, Forward;
		int		Steps;
		float	MaxDistance, HazeDistance;		// metres
		float	WindSpeed, Evolution;			// wind multiplier, detail drift in metres per second
		float	History;						// how much of the earlier frames each refresh keeps
		float	Brightness;
		float	EdgeSharpness, ShapeSmoothing, Turbulence, DetailSmoothness;
		bool	HideGameClouds;
		bool	GameTime;						// the wind follows the game's clock
		float	CumulusShape;
		float	Sharpness;
		float	FromWeatherTextures;			// share of the coverage taken from the weather's own cloud textures
		bool	FixedMarchExit;					// technique MarchFixedExit: the march stops at Steps / when opaque
		float	WeatherTint;
		float	RainOverhead;				// [0-1] clouds filled in over the player while it rains
		float	WaterReflections;			// the clouds in the water's reflection, 0 = the game's flat clouds there
		int		ReflectionDebug;			// 1: red sky / blue ground in the reflection, 2: also without the depth test; 3: sun shadows show only the raw cloud shadow, 4: the cloud shadow map's grid on the ground
		bool	WaterReflectionCopy;	// MSAA reflection: copy it, clouds included, into the texture the water samples
		float	Shadows;					// cloud shadow strength on the sunlight, 0 = off (no map drawn)
		float	ShadowRange;				// metres across the shadow map
		float	TransitionSeconds;			// how long the clouds take to reach a new weather's look					// how much the weather's own cloud colours tint the clouds
		bool	LooksEnabled;				// cloud looks (CloudLooks.toml): a weather map + shape set + multipliers picked per weather
		int		LookQuality;				// 0 = the Maps / Shapes folders, 1 = Maps4K / Shapes4K first (read at start)
		float	GlowCap;					// the most light (linear) a lightning glow adds to the clouds before it is held back (soft cap)
		int		LookMapFormat;				// 0 = the shipped 1K uncompressed maps (Maps), 1 = 2K BC1 (MapsBC1) or 2 = 2K uncompressed (MapsRaw2K), the edge A/B, where installed (read at start)
		float	LookChangeHours;			// game hours between look changes inside one weather, 0 = off
		float	LookFadeSeconds;			// real seconds a drift fade takes
		std::string	ForceLook;				// a look's name: shown at once, nothing is picked (testing, screenshots)
		float	CirrusStrength;				// the thin high cirrus layer's strength, 0 = off (no cost beyond two taps)
		float	CirrusAltitude;				// metres above sea level
		float	CirrusSize;					// metres per tile of the cirrus texture
		float	MidStrength;				// the mid-level sheet's strength, 0 = off (a look's MidStrength multiplies it)
		float	MidAltitude;				// metres above sea level
		float	MidSize;					// metres per tile of its pattern
		float	MidBands;					// 0 uniform clumps .. 1 rolls
		float	MidShadow;					// its share in the cloud shadows
		bool	MidDebug;					// the mid layer (and cirrus) alone
		float	MarchSpacing;				// 0: even march steps; higher: finer near side, coarser behind
	};
	SettingsStruct	Settings = {};

	struct ConstantsStruct {
		D3DXVECTOR4	Shape;		// x: base altitude (m), y: thickness (m), z: coverage, w: density
		D3DXVECTOR4	Noise;		// x: shape tile (m), y: detail tile (m), z: erosion, w: weather map tile (m); x and w are look A's
		D3DXVECTOR4	Light;		// x: sun strength, y: ambient strength, z: forward scattering, w: rain darkening
		D3DXVECTOR4	Wind;		// xy: wind offset (m), z: detail drift (m), w: cloud type bias
		D3DXVECTOR4	March;		// x: steps, y: max distance (m), z: frame number, w: haze distance (m)
		D3DXVECTOR4	Layout;		// xy: one low-resolution texel in UV, z: history weight, w: brightness
		D3DXVECTOR4	Blocks;		// xy: one march texel in UV, zw: the block's pixel marched this frame
		D3DXVECTOR4	Hide;		// x: 1 = the game's cloud layers are hidden (set per draw by SetShadersHook)
		D3DXVECTOR4	Look;		// x: edge sharpness, y: shape noise mip bias, z: turbulence, w: smooth share of the detail
		D3DXMATRIX	PrevViewProj;	// last frame's view-projection
		D3DXVECTOR4	Detail;		// w: cumulus shaping 0..1
		D3DXVECTOR4	Motion;		// xy: the cloud pattern's move this frame (m), z: layer probe mip, w: sharpness
		D3DXVECTOR4	Shadow;		// x: shadow strength now (0 = off), y: map range (m), z: map size (texels), w: ReflectionDebug
		D3DXMATRIX	ReflectInvVP;		// the water reflection camera's clip space -> world direction (no translation)
		D3DXMATRIX	HistoryViewProj;	// the view-projection the cloud history was drawn with
		D3DXVECTOR4	ReflectData;		// x: strength, yz: the reflection target's size (texels), w: the far plane's depth
		D3DXVECTOR4	Tint;		// xyz: the weather's cloud colour now (linear, brightness 1), w: WeatherTint
		D3DXVECTOR4	Blend;		// x: look fade 0..1 (0 = only slot A is sampled), y: 1 when the two looks' shapes differ, zw: 1 / look B's shape and weather map tile
		D3DXVECTOR4	Mid;		// x: mid layer strength, y: altitude (m), z: tile (m), w: bands
		D3DXVECTOR4	Mid2;		// x: share in the cloud shadows, y: debug
		D3DXVECTOR4	Cirrus;		// x: cirrus density of look A (0 = none), y: of look B, z: altitude (m), w: texture tile (m)
	};
	ConstantsStruct	Constants = {};
	// ---- Lightning glow (cloud phase 5): the clouds lit from inside by a strike (Lightning.cpp GlowState) or by the engine's own flash ----
	struct GlowStruct {
		D3DXVECTOR4	Position = D3DXVECTOR4(0, 0, 0, 3000.0f);	// xyz: where in the cloud layer (metres, world), w: radius (metres)
		D3DXVECTOR4	Colour = D3DXVECTOR4(0, 0, 0, 0);			// rgb: the glow's light (linear, already scaled), a: share that lights every cloud evenly
	};
	GlowStruct	Glow;
	// A point on the ground (metres, world): is there cloud above it? From a 64 x 64 copy of the weather map's coverage next to the map
	// (tools/CloudNoise --cover), against this weather's coverage. Lightning picks its strike points with it.
	bool	CoverAt(float xMetres, float yMetres);
	// The Storminess key of the look on show (the one fading in once it is past halfway); -1 when it has none.
	int		CurrentStorminess() const;

	struct TexturesStruct {
		IDirect3DTexture9* CurrentTexture = nullptr;
		IDirect3DSurface9* CurrentSurface = nullptr;
		IDirect3DTexture9* HistoryTexture[2] = {};
		IDirect3DSurface9* HistorySurface[2] = {};
		IDirect3DTexture9* HistoryRead = nullptr;	// the slot TESR_CloudHistory follows
		IDirect3DTexture9* ProbeTexture = nullptr;	// the layer probe's 1 x 1 target
		IDirect3DSurface9* ProbeSurface = nullptr;
		IDirect3DTexture9* ShadowTexture = nullptr;	// TESR_CloudShadow: the clouds' shadow map (r: sunlight let through)
		IDirect3DSurface9* ShadowSurface = nullptr;
		// The look slots (pointer-bound: TESR_CloudWeather / Shape / Detail = A, the same names + B = the look fading in).
		IDirect3DBaseTexture9* WeatherA = nullptr; IDirect3DBaseTexture9* ShapeA = nullptr; IDirect3DBaseTexture9* DetailA = nullptr;
		IDirect3DBaseTexture9* WeatherB = nullptr; IDirect3DBaseTexture9* ShapeB = nullptr; IDirect3DBaseTexture9* DetailB = nullptr;
		IDirect3DBaseTexture9* CirrusA = nullptr; IDirect3DBaseTexture9* CirrusB = nullptr;	// the cirrus texture of each look (a stand-in when it has none: density 0)
	};
	TexturesStruct	Textures;

	float	HideGameClouds = 0.0f;	// 1 while these clouds replace the game's (UpdateConstants), for SetShadersHook
	// Set by RenderReflectionsHook while a water reflection is drawn. The game's cloud layers are hidden only in the main
	// view: not in the water reflection, not in other plugins' cubemaps or any other target smaller than the screen.
	static inline int	InReflections = 0;
	static inline bool	SuppressReflection = false;	// the water's world reflection is skipped (screen-space reflections): draw no clouds into it
	// The value SKYTEX.pso's TESR_CloudsHide gets for the pass being set up (SetShadersHook; Shader: its pixel shader).
	// The game draws the sky before the world scene, so the main view is told apart by its full-screen render target.
	float	HideForCurrentDraw(const void* Shader);

	// 0 = not seen yet, 1 = the SKYTEX shader in use reads TESR_CloudsHide, 2 = another mod's SKYTEX wins (no TESR_CloudsHide).
	static inline int	SkyTexState = 0;
	// Fallback for state 2: the game's cloud layers are culled (AppCulled) around the main-view draw (RenderHook), and put back
	// for water reflections (RenderReflectionsHook). The layers' own flags are only rewritten by Clouds::Update, outside Render.
	void	CullGameClouds();
	void	RestoreGameClouds();

	// The clouds in the water reflection. Drawn when on, outdoors, and the clouds were drawn a moment ago (the reflection pass comes
	// before this frame's march: it shows last frame's clouds). While wanted, the game's flat clouds are hidden in the reflection.
	bool	ReflectionWanted() const;
	// SetShadersHook, inside the reflection pass: notes its target, depth buffer and camera at the first shader bind.
	void	CaptureReflection(IDirect3DDevice9* Device);
	// RenderReflectionsHook, right after the game's reflection pass: draws the clouds into the noted target.
	void	EndReflectionPass(IDirect3DDevice9* Device);
	// SetShadersHook, at a water pixel shader outside the reflection pass, before it draws: the clouds go into the texture an
	// earlier water draw showed to be the one the water samples, so the frame's first water draw has them too.
	void		CopyReflectionBeforeWater(IDirect3DDevice9* Device);
	// SetShadersHook, at the bind after a water pass: s0 holds the reflection texture that water sampled.
	bool		ReflectionCopyPending() const { return reflectResolve != nullptr; }
	void		CopyReflectionToWater(IDirect3DDevice9* Device);

	// ---- Cloud looks ----
	// One look: a weather map, a shape set and multipliers / offsets on the Main settings (so the user's tuning and the
	// Weather_<id> presets keep working on top). Multipliers (1 = neutral): Base, Thickness, ShapeSize, Density, CoverageScale,
	// WeatherTile, Turbulence, WindSpeed, WeatherTint. Offsets (0 = neutral): ShapeSmoothing, CumulusShape, TypeBias, DetailMix.
	// Darkness 0..1 darkens like rain does, Tint multiplies the cloud colour.
	struct LookParams {
		float Base = 1, Thickness = 1, ShapeSize = 1, Density = 1, CoverageScale = 1, WeatherTile = 1, Turbulence = 1, WindSpeed = 1, WeatherTint = 1;
		float ShapeSmoothing = 0, CumulusShape = 0, TypeBias = 0, DetailMix = 0, Darkness = 0;
		float CirrusDensity = 1;	// multiplies the cirrus layer's density for this look (the Cirrus key names the texture)
		float Tint[3] = { 1, 1, 1 };
		float MidStrength = 0;	// mid-level sheet in this look (multiplies the Main MidStrength; 0 = this look has none)
		float MidAltitude = 0;	// its height in metres, 0 = the Main MidAltitude
		float MidBands = -1;	// 0 clumps .. 1 rolls, -1 = the Main MidBands
		int Storminess = -1;	// lightning (LIGHTNING_PLAN): 0 none, 1 rare far, 2 normal, 3 heavy; -1 = not set (the weather decides)
	};
	struct Look {
		std::string name, weatherMap, shapeSet, cirrusName;
		LookParams params;
		IDirect3DBaseTexture9 *map = nullptr, *shape = nullptr, *detail = nullptr;	// from the cache (GetFileTexture), never released here
		IDirect3DBaseTexture9 *cirrus = nullptr;	// null = this look has no cirrus layer
	};
	// For the menu (VolumetricClouds page, Weathers tab).
	struct LooksStatus { bool loaded = false, enabled = false; std::string a, b, forced; float t = 0.0f; std::vector<std::string> names; };
	void	GetLooksStatus(LooksStatus& out) const;
#ifdef NVR_DEV
	std::string	LookSequenceReport();	// dev: logs the next 30 slot picks per pool + a usage count (TestRunner "lookseq")
#endif
	void	RequestNextLook() { nextRequested = true; }	// pick another look from the current weather's pool now (a fade over LookFadeSeconds)
	// The look names a weather draws from (its own pool by editor id / form id, else its weather type's pool); source says which.
	void	PoolFor(TESWeather* weather, std::vector<std::string>& pool, std::string& source) const;
	void	LoadLooks();	// parse CloudLooks.toml and load its textures (once; the first LooksEnabled switch-on if it started off)

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender();
	// The cloud shadow map (technique 5), once a frame, before SunShadows reads it (ShaderManager.cpp). Does nothing with Shadows = 0.
	void	RenderShadowMap(IDirect3DDevice9* Device);
	// March, temporal, then the composite into the frame chain.
	void	RenderClouds(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface,
		IDirect3DSurface9* SourceSurface);

private:
	friend class HorizonCloudsEffect;	// shares the cloud shadow map, the shadow strength and the lightning glow
	float		coverage = -1.0f, rain = 0.0f, typeBias = 0.0f;	// ramped toward the weather's
	float		rampFrom[3] = {}, rampTo[3] = {}, rampT = 1.0f;	// coverage, rain, type: the ramp to the current look
	D3DXVECTOR3	lastCamera = D3DXVECTOR3(0, 0, 0);
	bool		cameraJumped = false;		// this frame's camera moved more than 8192 units (fast travel, a door)
	D3DXVECTOR3	wind = D3DXVECTOR3(0, 0, 0);
	CloudWindClock	windClock;				// the wind offsets (metres) and the clouds' clock
	D3DXMATRIX	lastViewProj;
	UINT		frame = 0, read = 0;
	// With MSAA the game has already resolved its reflection when the clouds are drawn: the drawn target waits here until
	// the first water draw, which shows the texture the water samples (CopyReflectionToWater).
	IDirect3DSurface9*	reflectResolve = nullptr;
	bool		reflectCopyLogged = false;
	IDirect3DTexture9*	reflectWaterMap = nullptr;	// the texture the water samples, as last seen (a reference is held)
	bool		reflectCopied = false;		// this reflection has been copied into reflectWaterMap
	bool		reflectNoted = false, reflectLogged = false;
	IDirect3DSurface9*	reflectTarget = nullptr;
	IDirect3DSurface9*	reflectDepth = nullptr;
	D3DXMATRIX	reflectView, reflectProj;
	IDirect3DStateBlock9*	reflectState = nullptr;
	UINT		shadowMapFrame = (UINT)-1, shadowMapSize = 256;
	float		ShadowStrength();
	double		lastRenderTime = -1.0;		// TheFrameRateManager->Time of the last frame drawn
	double		lastUpdateTime = -1.0;		// TheFrameRateManager->Time of the last UpdateConstants
#ifdef NVR_DEV
	UINT		diagShadowRenders = 0;		// cloud shadow diagnostics: RenderShadowMap draws since the last log line
	double		diagLogTime = -1.0, diagReadTime = -1.0;
	int			diagLines = 0;
	IDirect3DSurface9*	diagReadback = nullptr;	// system-memory copy of the cloud shadow map
	IDirect3DSurface9*	diagPointReadback = nullptr;	// system-memory copy of the point shadow buffer (TESR_PointShadowBuffer)
#endif
	UINT		lowWidth = 0, lowHeight = 0, blockWidth = 0, blockHeight = 0;
	// Weather sync: how much of the sky each weather's own cloud layers fill (0-1), read from the game's loaded cloud
	// textures the first time that weather is shown.
	// Cloud looks: library, the two slots and the picker.
	std::vector<Look>	looks;						// the library; the built-in default look (today's textures) is separate
	Look				defaultLook;
	IDirect3DBaseTexture9*	standInCirrus = nullptr;	// bound to the cirrus slots of a look with no cirrus (its density is 0): never a null binding
	std::unordered_map<std::string, std::vector<std::string>>	typePools, weatherPools;	// look names; weather pools by lower-case editor id / form id
	bool				looksLoaded = false, looksTried = false;
	const Look*			lookA = nullptr;			// slot A: showing (or fading out); never null once UpdateLooks has run
	const Look*			lookB = nullptr;			// slot B: fading in (when fadeT >= 0)
	float				fadeT = -1.0f, fadeSeconds = 0.0f;	// -1 = no fade running
	LookParams			lookNow;					// the blended multipliers this frame
	bool				nextRequested = false;
	bool				pendingPick = false, pendingInstant = false; const char* pendingReason = "change";
	TESWeather*			lookWeather = nullptr;
	// The look is a pure function of (weather refID, drift slot): keyValid says the pair below is what is shown / on its way.
	bool				keyValid = false;
	UInt32				keyWeather = 0;
	long long			keySlot = 0;
	UInt32				nextSalt = 0;			// the menu's "next": reseeds the pick until the weather or the slot changes
	bool				resetHistory = false;
	std::string			lastForce;
	void				UpdateLooks(Sky* sky, float dt);
	const Look*			FindLook(const std::string& name) const;
	const Look*			PickLook(Sky* sky, UInt32 weatherId, long long slot, UInt32 salt, const Look* avoid);
	void				StartFade(const Look* to, float seconds, UInt32 weatherId, const char* reason, bool instant);
	void				BindSlots();
	std::unordered_map<TESWeather*, float>	weatherFill;
	std::unordered_map<std::string, float>	textureFill;	// per texture path (lower case): its mean alpha; -1 no alpha, -2 being measured
	TESWeather*	lastWeather = nullptr;
	int			learnTries = 0;
	void		LearnWeatherFill(Sky* sky);
	void		UpdateLightningGlow(float dt);
	float		glowOn = 0.0f;			// seconds the glow has been on without a break (a flash is short: see UpdateLightningGlow)
	std::unordered_map<std::string, std::vector<unsigned char>>	coverCache;	// per look map: the 64 x 64 coverage copy (empty = none found)
	const std::vector<unsigned char>&	CoverFor(const Look* look);
	float	CoverageFor(const Look* look, float fill);	// the coverage that gives this share of cloud around the player
	float	coverageFloor = -1.0f;		// MinSkyFill's coverage floor, eased (-1 = not set yet)
	float		engineFlashSeen = 0.0f;	// the engine flash last frame, for a new spot per flash
	D3DXVECTOR3	engineFlashSpot = D3DXVECTOR3(0, 0, 0);
	struct ProbeJob { std::string path; IDirect3DBaseTexture9* texture; float lod; UINT width, height; };
	std::vector<ProbeJob>	probeQueue;		// game cloud textures waiting to be measured (held with a reference)
	// A probe drawn and waiting to be read back (a few frames later, so the readback never waits on the GPU).
	ProbeJob	probePending = {};
	bool		probeBusy = false;
	bool		probeCopied = false;	// the readback copy was queued
	UINT		probeFrame = 0;
	IDirect3DSurface9*	probeReadback = nullptr;	// the probe's 1 x 1 copy in system memory
	void		ProbeLayer(IDirect3DDevice9* Device);
	void		DrawIntoReflection(IDirect3DDevice9* Device);
	void		WeatherLook(TESWeather* weather, float& coverage, float& rain, float& bias);
	D3DXVECTOR3	WeatherCloudColour(Sky* sky, float hour);
	D3DXVECTOR3	CloudColourOf(TESWeather* weather, const float weights[6]);
};
