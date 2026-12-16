#pragma once

class SpecularEffect : public EffectRecord
{
public:
	SpecularEffect() : EffectRecord("Specular") {};

	struct SpecularStruct {
		D3DXVECTOR4		EffectStrength;
		D3DXVECTOR4		Data;
	};
	SpecularStruct	Constants;

	struct SettingsSpecularStruct {
		struct ExteriorStruct {
			float SpecularStrength;
			float BlurMultiplier;
			float Glossiness;
			float DistanceFade;
			float FresnelStrength;
			float SkyTintStrength;
			float SpecLumaTreshold;
			float SkyTintSaturation;
		};

		struct RainStruct {
			float SpecularStrength;
			float BlurMultiplier;
			float Glossiness;
			float DistanceFade;
			float FresnelStrength;
			float SkyTintStrength;
			float SpecLumaTreshold;
			float SkyTintSaturation;
		};

		ExteriorStruct Exterior;
		RainStruct Rain;

	};
	SettingsSpecularStruct Settings;

	// The two blur passes in compute (DxvkExt::DepthBlur) on our DXVK build: true when this frame should use technique 1
	// (highlight, composite), with the blur dispatched between them.
	bool	PrepareBlur();
	bool	BlurSetting = false;	// [Shaders.Specular.Main] BlurCompute
	bool	ComputeBlur = false;	// this frame draws technique 1
	void	BeforePass(IDirect3DDevice9* Device, UINT Pass);
	void	RegisterTextures();

#ifdef NVR_DEV
	const char*	PassProfileName(UINT Pass) override {
		static const char* names[] = { "Specular highlight", "Specular blurH", "Specular blurV", "Specular composite" };
		if (ComputeBlur && Pass == 1) return names[3];
		return Pass < 4 ? names[Pass] : nullptr;
	}
#endif

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();

private:
	void	ReleaseBlur();
	IDirect3DTexture9*	BlurTemp = nullptr;	// A16B16G16R16F, after the horizontal blur
	IDirect3DTexture9*	Blurred = nullptr;	// A16B16G16R16F, after both; TESR_SpecularBlurred
	UInt32				blurWidth = 0, blurHeight = 0;
	bool				blurFailed = false;
};