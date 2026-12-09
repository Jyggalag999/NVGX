#pragma once

class BloodLensEffect : public EffectRecord
{
public:
	BloodLensEffect() : EffectRecord("BloodLens") {
		Constants.Percent = 0.0f;
	};

	struct BloodLensStruct {
		D3DXVECTOR4		Params;
		D3DXVECTOR4		BloodColor;
		float			Percent;
	};
	BloodLensStruct	Constants;

	float	duration = 8.0f;	// seconds
	int		minDamage = 2;		// health lost in one frame that counts as a hit
	float	intensity = 0.0f;
	float	elapsed = 0.0f;
	float	lastHours = 0.0f;
	double	lastTime = -1.0;
	int		lastHealth = 0;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();
};