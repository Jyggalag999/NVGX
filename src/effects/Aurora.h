#pragma once

/*
* Aurora: curtains of light in the night sky, with fine rays that meet overhead, a pink lower fringe, green body and
* red-violet tops, plus faint light on the ground. Marched into a half-size HDR buffer, then added in the frame chain
* just before the volumetric clouds' composite, so the clouds cover it and the stars still show through.
* Off by default. Only at night (fades with the game's day/night transition), outdoors, and not with
* Compat.OriginalBehaviour. Per weather: force the weather in the menu, switch Aurora on, save a preset.
* No hooks or engine writes: it only reads constants NVR already fills.
* Also owns the noise texture FantasySky uses, so it must be registered first.
*/
class AuroraEffect : public EffectRecord
{
public:
	AuroraEffect() : EffectRecord("Aurora") { needsPrefill = false; usesSourceBuffer = false; };

	struct SettingsStruct {
		float		Intensity = 1.0f;
		float		Speed = 1.0f;
		float		Activity = 0.6f;
		float		Substorm = 0.5f;
		float		Height = 0.35f;
		float		Thickness = 1.2f;
		float		BandScale = 1.0f;
		float		HorizonFade = 0.06f;
		float		CloudFade = 1.0f;
		float		GroundLight = 0.25f;
		int			Steps = 32;
		int			Colors = 0;			// 0 = the Color keys, else a named set (UpdateConstants)
		bool		WaterReflection = true;
		D3DXVECTOR3	ColorLow;
		D3DXVECTOR3	ColorHigh;
		D3DXVECTOR3	ColorFringe;
	};
	SettingsStruct	Settings;

	struct ConstantsStruct {
		D3DXVECTOR4	Data;		// x = intensity * night, y = animation time, z = steps, w = band scale
		D3DXVECTOR4	Shape;		// x = height, y = thickness, z = horizon fade, w = cloud fade
		D3DXVECTOR4	Activity;	// x = activity, y = ground light, zw = half-size texel
		D3DXVECTOR4	ColorLow;	// rgb (linear)
		D3DXVECTOR4	ColorHigh;
		D3DXVECTOR4	ColorFringe;
		D3DXVECTOR4	Dome;		// TESR_SkyDomeData, read by the water: x = the dome holds the sky, y = cloud fade
	};
	ConstantsStruct	Constants;

	struct TexturesStruct {
		IDirect3DTexture9* NoiseTexture = nullptr;
		IDirect3DTexture9* BufferTexture = nullptr;
		IDirect3DSurface9* BufferSurface = nullptr;
		IDirect3DTexture9* DomeTexture = nullptr;	// the night skies for the water's reflection
		IDirect3DSurface9* DomeSurface = nullptr;
	};
	TexturesStruct	Textures;

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender();
	static float	NightSky();	// 0 day .. 1 night; also used by FantasySky
	void	RenderDome(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget);	// both night skies, after their RenderSky
	void	RenderSky(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface);

private:
	double	phase = 0.0;
};
