#pragma once

class RainEffect : public EffectRecord
{
public:
	RainEffect() : EffectRecord("Precipitations") {
		Constants.Data = D3DXVECTOR4(0, 0, 0, 0);
		Constants.RainAnimator.Initialize(0);
	};

	struct RainStruct {
		Animator		RainAnimator;
		D3DXVECTOR4		Data;
		D3DXVECTOR4		Aspect;
	};
	RainStruct	Constants;
	bool		hideDrops = false;
	float		mistLight = 1.0f;

	void	UpdateWeatherState();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();

	// The mist of the Honest Hearts / 3D Rain rain models follows the scene's light. Called every frame before the world is drawn,
	// also with the effect off.
	void	UpdateMistLight(bool enabled);

private:
	double lastWeatherUpdate = -1.0;
};