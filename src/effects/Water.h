#pragma once

class WaterShaders : public ShaderCollection
{
public:
	WaterShaders() : ShaderCollection("Water") {};

	struct WaterStruct {
		D3DXVECTOR4		waterCoefficients;
		D3DXVECTOR4		waveParams;
		D3DXVECTOR4		waterVolume;
		D3DXVECTOR4		waterSettings;
		D3DXVECTOR4		shorelineParams;
	};

	struct WaterConstants {
		WaterStruct		Default;
		WaterStruct		Placed;
		D3DXVECTOR4		Fog;
		D3DXVECTOR4		deepColor;
		D3DXVECTOR4		shallowColor;
		D3DXVECTOR4		LODColor;
		D3DXVECTOR4		Ice;		// x freeze level 0..1 (0 = no ice drawn), y strength, z snow dusting
		D3DXVECTOR4		Flow;		// xy river current (game units/s), zw where the wind blows to (swell direction)
		D3DXVECTOR4		Swell;		// x swell strength, y swell size, z caustics seen from above
		D3DXVECTOR4		Ocean;		// x FFT ocean strength (0 = off), y foam, zw how far the current has carried it (patches)
		D3DXVECTOR4		Sspr;		// screen-space reflections: x 1 = on this frame, y steps, z thickness, w farthest hit
		D3DXVECTOR4		Sspr2;		// x edge fade, y cloud strength
		D3DXVECTOR4		ShadowSink;	// x 1 = shadows sink into the water (SunShadows.fx), y share of a shadow that reaches the water's body, z depth it is seen at
	};
	WaterConstants		Constants;

	float	causticsStrength;

	// large outdoor water: river current, swells, caustics from above ([Shaders.Water.Default], so location presets set them)
	struct FlowSettingsStruct {
		float	DirX = 0.0f;
		float	DirY = 0.0f;
		float	Speed = 0.0f;
		float	SwellStrength = 0.0f;
		float	SwellScale = 1.0f;
		float	CausticsAbove = 0.0f;
	};
	FlowSettingsStruct	Flow;
	GameTimeJump		SwellTimeJump;
	TESWorldSpace*		SwellWorldSpace = nullptr;
	void	UpdateFlow(TESWaterForm* currentWater, TESWorldSpace* worldSpace);

	// FFT ocean in compute (our DXVK build): slopes and foam in TESR_OceanMap, one patch tiled over large outdoor water
	struct OceanSettingsStruct {
		bool	Enabled = false;
		float	Strength = 1.0f;
		float	Foam = 0.5f;
	};
	OceanSettingsStruct	Ocean;
	IDirect3DTexture9*	OceanMap = nullptr;		// bound by the water shaders: made once
	IDirect3DTexture9*	OceanStart = nullptr;	// the spectrum at time 0 (OceanSpectrum.h)
	IUnknown*			OceanShaders[3] = {};	// rows, columns, mips
	IUnknown*			OceanRowsBuffer = nullptr;
	IUnknown*			OceanFoamBuffer = nullptr;
	float				oceanWind[2] = {};		// of the spectrum in OceanStart
	float				oceanTime = -1.0f;
	D3DXVECTOR2			oceanDrift = D3DXVECTOR2(0.0f, 0.0f);
	bool				oceanComputed = false;	// OceanMap is a storage texture
	bool				oceanFailed = false;
	bool	UpdateOcean();

	// icy water: how far the water has frozen, built up over game hours of snow and thawed over game hours without it
	struct IceSettingsStruct {
		bool	Enabled = false;
		float	FreezeHours = 6.0f;
		float	ThawHours = 12.0f;
		float	Strength = 1.0f;
		float	Dusting = 0.5f;
	};
	IceSettingsStruct	Ice;

	// screen-space reflections ([Shaders.Water.ScreenReflections]): the game's world render for the water is skipped (Render.cpp)
	// and each water pixel marches the frame's depth instead. Mode is read at start (it adds a define to the water shaders).
	struct SsprSettingsStruct {
		int		Mode = 0;
		int		Steps = 16;
		float	Thickness = 24.0f;
		float	EdgeFade = 0.1f;
		float	MaxDistance = 20000.0f;
	};
	SsprSettingsStruct	Sspr;
	bool				SsprActive = false;		// set each frame by the reflection hook: the world render is being skipped
	float				iceLevel = 0.0f;
	GameTimeJump		IceTimeJump;

	void	UpdateIce(TESWaterForm* currentWater);

	// The water planes nearest the player (x, y, height, radius; radius 0 = unused), for the effects that must tell water
	// from flat ground (snow, puddles). The last entry's x: how far out the list is complete.
	static constexpr int	PlaneSlots = 16;	// must match Includes/WaterPlanes.hlsl
	D3DXVECTOR4	Planes[PlaneSlots + 1] = {};
	static constexpr int	PlaneMapWidth = 32;	// the same list as a texture (TESR_WaterPlaneMap), for shaders out of registers
	IDirect3DTexture9*	PlaneMap = nullptr;
	D3DXVECTOR4	PlanesInMap[PlaneSlots + 1] = {};
	bool	planeMapWritten = false;
	std::vector<D3DXVECTOR4>	PlanesSeen, PlanesMerged;	// as found last frame, and that list merged down to the slots
	void	UpdatePlanes();

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
};