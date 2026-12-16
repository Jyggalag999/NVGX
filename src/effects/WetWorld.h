#pragma once

#include <unordered_map>

class WetWorldEffect : public EffectRecord
{
public:
	WetWorldEffect() : EffectRecord("WetWorld") {
		Constants.Data.x = 0.0f;
		Constants.Data.y = 0.0f;
		Constants.Data.z = 0.0f;
		Constants.PuddlesAnimator.Initialize(0);
	};

	struct WetWorldStruct {
		Animator		PuddlesAnimator;
		D3DXVECTOR4		Coeffs;
		D3DXVECTOR4		Data;
		D3DXVECTOR4		Look;	// x: PuddleWater, y: PuddleTint, z: wave scale, w: wave strength (TESR_WetWorldLook)
		D3DXVECTOR4		Wet;	// x: WetLook, y: WetDarkening, z: WetSaturation, w: WetSheen (TESR_WetWorldWet)
		D3DXVECTOR4		Tint;	// rgb: puddle water tint, w: ReflectionMode (TESR_WetWorldTint)
		D3DXVECTOR4		Level;	// puddle water level: x: PuddleDepth, y: low ground reach, z: patch noise size, w: PuddleMaxRise (TESR_WetWorldLevel)
		D3DXVECTOR4		Ray;	// x: screen-space reflection ray length (TESR_WetWorldRay)
		D3DXVECTOR4		Lights;	// x: valid shadow-casting lights, y: valid plain lights (TESR_WetWorldLights)
		D3DXVECTOR4		Steps[16];	// footstep rings: x, y, feet z, age 0-1 (TESR_WetWorldSteps; size must match the shader)
		D3DXVECTOR4		StepData;	// x: rings in use, y: spread, z: strength (TESR_WetWorldStepData)
	};
	WetWorldStruct	Constants;

	bool keepComposite = true;
	bool hiZTrace = false;		// ReflectionTrace 1: march a min-depth pyramid instead of fixed steps
	bool litSetting = false;	// ReflectionLit: reflections show last frame's lit picture
	bool	LitReflections() { return litSetting && Constants.Tint.w > 0.5f; }

	// Min-depth pyramid for the Hi-Z trace: mip 0 half res. Each level is rendered into its own target and copied into the mip chain.
	static constexpr int	HiZLevels = 6;
	IDirect3DTexture9*	HiZTexture = nullptr;
	IDirect3DTexture9*	HiZLevelTexture[HiZLevels] = {};
	IDirect3DSurface9*	HiZLevelSurface[HiZLevels] = {};
	D3DXVECTOR2			hiZSize[HiZLevels] = {};
	UInt32				hiZWidth = 0, hiZHeight = 0;
	bool				EnsureHiZ(IDirect3DDevice9* Device);
	void				ReleaseHiZ();
	bool				BuildHiZ(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget);

	// constant blocks of SsrClassify.comp and SsrTrace.comp (std140)
	struct SsrClassifyConstants {
		D3DXMATRIX	Ortho;
		D3DXVECTOR4	Forward, Right, Up, Camera, Level;
		int			Size[4];
		D3DXVECTOR2	ViewScale;
		float		FarZ, Fill;
	};
	struct SsrTraceConstants {
		D3DXVECTOR4	Project, UpView;
		int			Size[4];
		D3DXVECTOR2	ViewScale;
		float		NearZ, FarZ, RayLength;
		int			Iterations;
	};

	// SsrCompute: the rays traced in compute before the shading (our DXVK build only, core/Compute/Ssr*.comp). Half res,
	// only the 8x8 tiles that hold a puddle texel (indirect dispatch).
	bool				ssrSetting = false;
	bool				ssrFailed = false;		// shader, target or dispatch failed once: the pixel shader traces from then on
	IUnknown*			SsrShader[3] = {};		// args, classify, trace
	IUnknown*			SsrTiles = nullptr;		// indirect arguments and tile list
	IDirect3DTexture9*	SsrRays = nullptr;
	UInt32				ssrWidth = 0, ssrHeight = 0;
	IDirect3DTexture9*	TraceTexture = nullptr;	// not owned: TESR_HiZBuffer, the pyramid or (technique 5) the rays
	bool				UseSsrCompute();
	bool				EnsureSsr(IDirect3DDevice9* Device);
	void				ReleaseSsr();
	bool				DispatchSsr(IDirect3DDevice9* Device);

	// HiZCompute: the same pyramid in one compute dispatch (our DXVK build only, core/Compute/HiZ.comp).
	bool				hiZComputeSetting = false;
	bool				hiZStorage = false;		// HiZTexture was made for compute (no level targets)
	bool				hiZComputeFailed = false;	// shader, texture or dispatch failed once: D3D9 passes from then on
	IUnknown*			HiZShader = nullptr;
	bool				UseHiZCompute();
	bool				DispatchHiZ();

	// Where a reflection hit reads its colour (TESR_ReflectionSource): the frame copy, or the reprojected lit picture.
	IDirect3DTexture9*	ReflectionTexture = nullptr;	// not owned: one of the two below
	IDirect3DTexture9*	LitTexture = nullptr;
	IDirect3DSurface9*	LitSurface = nullptr;
	D3DFORMAT			litFormat = D3DFMT_UNKNOWN;
	bool				BuildLitSource(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget);
	bool footstepRipples = true;

	// Footstep rings in puddles: actors are followed like the snow footprints; each stride puts a ring in a small ring buffer.
	static constexpr int	StepSlots = 16;
	static constexpr double	StepLife = 1.4;		// seconds a ring lasts
	struct StepTrack { float x, y; bool left; };
	struct StepRing { float x, y, z; double born; };
	std::unordered_map<UInt32, StepTrack>	stepTracks;
	StepRing	stepRings[StepSlots] = {};
	int			stepNext = 0;
	double		lastStepWalk = 0.0;
	bool		stepLogged = false;
	void		TrackStep(UInt32 id, float x, float y, float z, float heading, float size, double now);
	void		UpdateSteps();
	float increaseRate;
	float decreaseRate;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	void	RegisterTextures();
	bool	ShouldRender();
	void	Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) override;
	const char*	PassProfileName(UINT Pass) override { return "WetWorld.Wet"; }

	// Puddle mask, in ortho map UV space, ortho map size. Rebuilt only when the ortho map was redrawn or the puddle amount moved.
	IDirect3DTexture9*	MaskTexture = nullptr;
	IDirect3DSurface9*	MaskSurface = nullptr;
	IDirect3DTexture9*	TempTexture = nullptr;
	IDirect3DSurface9*	TempSurface = nullptr;
	int					maskResolution = 0;
	// The water levels of the hollows are filled texel by texel at half that size (x ground, y water), then put in the mask's red channel.
	static constexpr int	FloodSteps = 40;	// two texels each
	IDirect3DTexture9*	FloodTexture[2] = {};
	IDirect3DSurface9*	FloodSurface[2] = {};
	UInt32				lastOrthoRedraw = 0;
	float				lastPuddleAmount = -1.0f;
	bool				maskValid = false;

	bool	EnsureMask(IDirect3DDevice9* Device, int Resolution);
	void	ReleaseMask();
	void	UpdateMask(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget);
	void	FloodMask(IDirect3DDevice9* Device);
};
