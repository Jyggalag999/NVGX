#pragma once

class FlashlightEffect : public EffectRecord
{
public:
	FlashlightEffect() : EffectRecord("Flashlight") {
		spotLightActive = false;
		SpotLight = nullptr;
	};

	struct FlashlightSettingsStruct {
		NiColor		Color;
		float		Dimmer;
		float		ConeAngle;
		float		Distance;
		bool		renderShadows;
		bool		projectedBeam;
		NiPoint3	Offset;
		bool		attachToWeapon;
	};
	FlashlightSettingsStruct	Settings;

	struct FlashlightStruct {
		D3DXMATRIX	FlashlightViewProj;
		D3DXVECTOR4	Position;
		D3DXVECTOR4	Direction;
		D3DXVECTOR4	Color;
	};
	FlashlightStruct	Constants;

	NiSpotLight* SpotLight;
	bool	spotLightActive;
	int		selectedPass;
	D3DXVECTOR4 ProjectedParams = {}; // gain, diffuse floor, shadow texel size, 1 map valid + 2 outdoors
	double shadowMapTime = -1.0;
	int		CurrentTechnique();
	bool	WantsProjectedShadow() const;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();

	void	GetFlashlightViewProj();
};