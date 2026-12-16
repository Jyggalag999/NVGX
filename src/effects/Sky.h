#pragma once

class SkyShaders : public ShaderCollection
{
public:
	SkyShaders() : ShaderCollection("Sky") {};

	struct SettingsStruct{
		float SkyMultiplierDay;
		float SkyMultiplierNight;
		D3DXVECTOR3 TintDay = D3DXVECTOR3(1, 1, 1), TintNight = D3DXVECTOR3(1, 1, 1);	// p84 Sky.Main Tint*: colour the sky is multiplied by
		bool TintKeepsBrightness = true;
	};
	SettingsStruct Settings;

	struct SkyStruct {
		D3DXVECTOR4		SkyData;
		D3DXVECTOR4		SunsetColor;
		D3DXVECTOR4		CloudData;
		D3DXVECTOR4		SunDiskForce;	// xyz: SunDiskForceR/G/B (0-1), w: 1 = SunDiskForce on (god rays read it too)
		D3DXVECTOR4		SunDiskTint;	// xyz: the weather's Sun Color, w: 1 = the disk is tinted with this colour (SunDiskWeatherColor or SunDiskForce)
		D3DXVECTOR4		PhysSky = D3DXVECTOR4(0.0f, 1.0f, 0.0f, 1.0f);	// x share of the physical sky (0 = game sky only), y brightness match, z weather tint, w haze
		D3DXVECTOR4		SkyTint = D3DXVECTOR4(1, 1, 1, 1);	// xyz: sky colour tint now (day/night blend), 1 = none
		D3DXVECTOR4		PhysSkySun = D3DXVECTOR4(0.0f, 0.0f, 1.0f, 0.0f);	// xyz: the direction of the light in the sky (sun, or the moon flipped)
	};
	SkyStruct Constants;

	// Physical sky (ported from NVR Unofficial Optimized p84, GPL): SKY.pso reads a table of atmosphere radiance (effects/SkyView).
	struct PhysicalSettingsStruct { bool Enabled = false; float Brightness = 1.0f, WeatherTint = 0.35f, Haze = 1.0f; };
	PhysicalSettingsStruct PhysicalSettings;
	struct PhysicalInputs { D3DXVECTOR4 sunPos, skyColor, skyLowColor, horizonColor, skyData, sunDiskColor, sunsetColor, physical; float sunAmount; };
	PhysicalInputs lastPhysical = {};
	bool lastPhysicalValid = false;
	void	UpdatePhysical();
	// The physical sky's light straight up and round the horizon (linear, tinted and scaled as SKY.pso draws it), for the
	// clouds' ambient. top.w: the share of the physical sky now. False when it is not on screen (off, interior, night).
	bool	PhysicalLight(D3DXVECTOR4& top, D3DXVECTOR4& horizon);
	bool useSunDiskColor;
	bool sunDiskForce = false;
	D3DXVECTOR3 sunDiskForceColor = D3DXVECTOR3(1, 1, 1);	// 0-1

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
};