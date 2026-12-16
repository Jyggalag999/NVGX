#pragma once
#include <unordered_map>

class SnowAccumulationEffect : public EffectRecord
{
public:
	SnowAccumulationEffect() : EffectRecord("SnowAccumulation") {
		Constants.SnowAccumulationAnimator.Initialize(0);
		Constants.Data.w = 0.0f;
	};

	struct SnowAccumulationStruct {
		Animator		SnowAccumulationAnimator;
		D3DXVECTOR4		Data;
		D3DXVECTOR4		Color;
	};
	SnowAccumulationStruct	Constants;
	GameTimeJump	TimeJump;

	float increaseRate;
	float decreaseRate;

	// Tier B: the snow depth map, a world-space map around the player that scrolls by wrapping (texel = world position modulo
	// Range). Each texel holds its own snow depth (R) and which tile of the world it holds now (G): a texel that the player's
	// movement hands to a new place is refilled from the global amount. 32-bit floats (a frame of melt is about 2e-5, too small
	// for halves).
	struct DepthSettingsStruct {
		bool	Enabled = false;
		float	Rate = 1.0f;		// how fast snow piles up compared with the global amount (1 = same speed on open ground)
		float	MaxDepth = 1.6f;	// the deepest a drift can get (1 = the plain cover)
		float	Drift = 0.8f;		// how strongly wind piles snow behind walls and scours exposed spots (0 = even cover)
		float	SunMelt = 1.0f;		// extra melt in the sun, not in shadow (0 = none)
		float	LightMelt = 1.0f;	// melt near lamps and fires (0 = none)
		float	Parallax = 0.5f;	// edge shading and bump of the snow layer (0 = flat)
		float	MeltToWet = 0.6f;	// how wet the ground gets as snow melts (0 = no puddles from melt)
		bool	Footprints = false;	// the player and nearby actors leave prints (needs Enabled)
		float	PrintSize = 1.0f;	// print size (1 = about a boot)
		float	PrintDepth = 1.0f;	// how strongly a print shows
		float	PrintStride = 45.0f;	// world units walked between prints
		float	PrintFillHours = 2.0f;	// game hours of snowfall that fill a fresh print
		float	TrailDepth = 0.0f;	// deep trails: depth of a print in world units (0 = flat prints as before)
		float	TrailDistance = 1100.0f;	// trails are marched this close to the camera
		int		TrailSteps = 10;
		float	TrailRim = 0.3f;	// pushed up snow beside a print, share of the depth
		bool	TrailDebug = false;
		int		Debug = 0;		// test only: the overlay shows the map (r depth, g inside the map, b global amount) and the log gets a line every 5 s
	};
	DepthSettingsStruct Depth;

	struct DepthConstantsStruct {
		D3DXVECTOR4	Params = {};	// x 1 / Range, y Range / 2, z parallax, w 1 = the overlay reads the map
		D3DXVECTOR4	Rate = {};		// x piling this frame, y plain melt this frame, z max depth, w drift
		D3DXVECTOR4	Flags = {};		// x 1 = refill from the global amount, y sun melt, z light melt, w world units per ortho depth unit
		D3DXVECTOR4	Wind = {};		// x, y where the wind blows to, z speed 0..1
	};
	DepthConstantsStruct DepthConst;

	// Ground snow textures (Textures\Effects\SnowGround): off, or missing files, keeps the flat procedural snow.
	D3DXVECTOR4	NightParams = D3DXVECTOR4(1.0f, 0.0f, 0.0f, 0.0f);	// x snow brightness at night
	D3DXVECTOR4	GroundParams = {};	// x 1 = textured, y crack fill, z grain strength, w sparkle

	IDirect3DTexture9*	DepthTexture[2] = {};
	IDirect3DSurface9*	DepthSurface[2] = {};
	IDirect3DTexture9*	DepthReadTexture = nullptr;
	int		depthRead = 0;
	float	cpuMax = 0.0f;			// upper bound of the deepest texel (keeps the effect drawing while drifts outlast the global cover)
	float	lastHours = -1.0f;
	float	pendingHours = 0.0f;	// game hours not yet applied to the depth map (constants are updated twice a frame)
	double	lastFrameTime = -1.0;
	double	lastMapTime = -1e9;		// real time of the last map update (a gap means it is stale: refill)
	bool	refillNext = true;
	float	meltWet = 0.0f;			// 0..1, read by WetWorld: puddles from melting snow

	static constexpr UINT	DepthRes = 512;			// texels across
	static constexpr float	DepthRange = 6144.0f;	// world units across (12 per texel, about 85 m); the overlay fades to the global amount at the edge

	// Footprints: their own finer map (3 units a texel; the depth map's 12 cannot hold a boot), same wrap-around scheme.
	static constexpr UINT	PrintRes = 1024;
	static constexpr float	PrintRange = 3072.0f;
	static constexpr int	PrintBatch = 16;	// stamps one update can take (must match the shader)
	struct PrintTrack { float x, y; bool left; };
	D3DXVECTOR4	PrintParams = {};	// x 1 = the overlay reads prints, y 1 / range, z depth, w 1 = clear
	D3DXVECTOR4	TrailParams = {};	// x depth (0 = off), y distance, z steps, w rim
	D3DXVECTOR4	TrailDebugParams = {};
	D3DXVECTOR4	PrintUpdate = {};	// x fill, y half length, z half width, w stamp count
	D3DXVECTOR4	PrintStamps[PrintBatch] = {};
	std::vector<D3DXVECTOR4>	pendingPrints;
	std::unordered_map<UInt32, PrintTrack>	printTracks;
	IDirect3DTexture9*	PrintTexture[2] = {};
	IDirect3DSurface9*	PrintSurface[2] = {};
	IDirect3DTexture9*	PrintReadTexture = nullptr;
	int		printRead = 0;
	float	printFill = 0.0f;		// fill collected since the last update
	bool	printClear = true;
	bool	printValid = false;		// the map has been written since the last clear
	double	lastPrintWalk = 0.0;
	void*	printWorld = nullptr;

	// Snow on object tops, and the actors it must keep off.
	static constexpr int	ActorSlots = 16;	// must match the shader
	D3DXVECTOR4	ObjectParams = {};		// x strength (0 = off), y actor count
	D3DXVECTOR4	ActorShapes[ActorSlots] = {};	// x, y, feet z, radius
	float	objectSnow = 0.0f;
	void	UpdateObjectSnow();

	// Sand piling up in sandstorms ([Shaders.SandAccumulation.Main]): the same overlay, depth map, footprint map and object
	// tops with a sand material, plus a coat on walls facing the wind. Whichever of snow and sand covers more is drawn.
	struct SandSettingsStruct {
		bool	Enabled = false;
		float	Increase = 0.5f;	// game hours of full sandstorm until the ground is covered
		float	Decrease = 24.0f;	// game hours until the cover is gone again
		float	RainWash = 24.0f;	// goes this many times faster in rain
		float	Color[3] = { 1.0f, 1.0f, 1.0f };	// tint over the sand textures' colour (linear), Darken applied
		float	Drift = 0.8f;
		float	Coverage = 0.5f;	// share of open ground with sand at the full amount
		float	DuneScale = 600.0f;	// length of the low dunes across the wind, units
		float	Walls = 1.0f;
		float	WallHeight = 120.0f;
		float	WallLee = 0.0f;
		float	WallNoise = 1.0f;
		float	ObjectSand = 0.5f;
		bool	Textures = true;
		bool	Footprints = true;
		float	ForceAmount = -1.0f;	// testing: 0..1 holds the cover
	};
	SandSettingsStruct Sand;
	float	sandAmount = 0.0f;
	bool	sandMode = false;		// the sand is what is drawn now
	float	Cover() const { return sandMode ? sandAmount : Constants.Data.w; }
	// what the shader reads: the snow's values, or the sand's while sandMode (Constants stays snow only: step sounds, melt)
	D3DXVECTOR4	CoverData = {};
	D3DXVECTOR4	CoverColor = {};
	D3DXVECTOR4	CoverGround = {};
	D3DXVECTOR4	SandPileParams = {};	// x 1 = sand, y wall coat strength, z wall height, w share on walls facing away
	D3DXVECTOR4	SandPileNoise = {};		// x how patchy the wall coat is, y coverage, z dune length, w 1 = debug view of the cover

	bool	PrintsActive();
	void	UpdatePrints(float dHours, bool snowing, double frameTime);
	void	TrackActor(UInt32 id, float x, float y, float heading, float size);

	// The two blur passes in compute (DxvkExt::DepthBlur) on our DXVK build: technique 3, with the blur dispatched before its
	// last pass.
	bool	PrepareBlur();
	bool	BlurSetting = false;	// [Shaders.SnowAccumulation.Main] BlurCompute
	bool	ComputeBlur = false;	// this frame draws technique 3
	void	BeforePass(IDirect3DDevice9* Device, UINT Pass);

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender();
	bool	DepthActive();
	void	Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) override;

private:
	void	ReleaseBlur();
	IDirect3DTexture9*	BlurTemp = nullptr;	// G16R16F (the last pass reads red and green only), after the horizontal blur
	IDirect3DTexture9*	Blurred = nullptr;	// G16R16F, after both; TESR_SnowBlurred
	UInt32				blurWidth = 0, blurHeight = 0;
	bool				blurFailed = false;
};