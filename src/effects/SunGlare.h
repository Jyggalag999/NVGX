#pragma once

/*
* Sun glare: veiling glow, diffraction spikes, a faint ring and lens ghosts when the sun shows, hidden by hills, buildings
* and volumetric clouds (a 1x1 visibility target that eases in and out). Added after bloom and the lens dirt.
* Off by default. Outdoors by day, not under water, not with Compat.OriginalBehaviour. No hooks or engine writes.
*/
class SunGlareEffect : public EffectRecord
{
public:
	SunGlareEffect() : EffectRecord("SunGlare") { needsPrefill = false; usesSourceBuffer = false; };

	struct SettingsStruct {
		float		Intensity = 1.0f;
		float		Glow = 1.0f;
		float		Starburst = 1.0f;
		int			Spikes = 6;
		float		Ghosts = 0.5f;
		float		Ring = 0.3f;
		float		Streak = 0.0f;
		bool		WeatherGlare = true;
	};
	SettingsStruct	Settings;

	struct ConstantsStruct {
		D3DXVECTOR4	Data;	// x = strength, y = glow, z = spikes, w = spike count
		D3DXVECTOR4	Lens;	// x = ghosts, y = ring, z = streak, w = ease
		D3DXVECTOR4	Color;	// rgb = sun colour (linear), w = cloud buffer current
	};
	ConstantsStruct	Constants;

	struct TexturesStruct {
		IDirect3DTexture9* VisibilityTexture = nullptr;
		IDirect3DSurface9* VisibilitySurface = nullptr;
	};
	TexturesStruct	Textures;

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender();
	void	RenderGlare(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface);

private:
	bool	fresh = true;	// the visibility target holds nothing yet: clear it first
};
