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
	};
	WaterConstants		Constants;

	float	causticsStrength;

	// icy water: how far the water has frozen, built up over game hours of snow and thawed over game hours without it
	struct IceSettingsStruct {
		bool	Enabled = false;
		float	FreezeHours = 6.0f;
		float	ThawHours = 12.0f;
		float	Strength = 1.0f;
		float	Dusting = 0.5f;
	};
	IceSettingsStruct	Ice;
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
	void	UpdatePlanes();

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
};