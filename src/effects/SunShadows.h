#pragma once

class SunShadowsEffect : public EffectRecord
{
public:

	SunShadowsEffect() : EffectRecord("SunShadows") {};

	struct SunShadowStruct {
	};
	SunShadowStruct	Constants;

	void	SetCT();

	// Contact shadows marched in compute on our DXVK build (Core/Compute/Contact.comp), before the effect draws:
	// true when the light mask is ready and the effect should use techniques 2/3, which only copy it in.
	bool	DispatchContact(IDirect3DDevice9* Device);
	bool	ContactSetting = false;	// [Shaders.ShadowsExteriors.ScreenSpace] ContactCompute

	bool	NoBlur = false;	// this frame draws the technique without the two blur passes

	// The two blur passes in compute (DxvkExt::DepthBlur) on our DXVK build: true when this frame should use technique
	// 4/5 (march, composite), with the blur dispatched between them.
	bool	PrepareBlur();
	bool	BlurSetting = false;	// [Shaders.ShadowsExteriors.ScreenSpace] BlurCompute
	bool	ComputeBlur = false;	// this frame draws technique 4/5
	void	BeforePass(IDirect3DDevice9* Device, UINT Pass);

#ifdef NVR_DEV
	// GPU profiler: time each pass of the technique on its own (march, blur H, blur V, composite)
	const char*	PassProfileName(UINT Pass) override {
		static const char* names[] = { "SunShadows march", "SunShadows blurH", "SunShadows blurV", "SunShadows composite" };
		if ((NoBlur || ComputeBlur) && Pass == 1) return names[3];
		return Pass < 4 ? names[Pass] : nullptr;
	}
#endif

	void	UpdateConstants() {};
	void	RegisterConstants() {};
	void	UpdateSettings();
	void	RegisterTextures();

private:
	void	ReleaseContact();

	IUnknown*			ContactShader = nullptr;
	IDirect3DTexture9*	ContactLight = nullptr;	// R32F, light left (1 = lit); TESR_ContactLight
	void	ReleaseBlur();
	IDirect3DTexture9*	BlurTemp = nullptr;	// G16R16, after the horizontal blur
	IDirect3DTexture9*	Blurred = nullptr;	// G16R16, after both; TESR_SunBlurred
	UInt32				blurWidth = 0, blurHeight = 0;
	bool				blurFailed = false;
	UInt32				contactWidth = 0, contactHeight = 0;
	bool				contactFailed = false;

};
