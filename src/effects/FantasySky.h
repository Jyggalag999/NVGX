#pragma once

/*
* Fantasy night sky: replaces the night gradient and the stock stars on sky pixels with nebulae, a galaxy band, coloured
* twinkling stars, shooting stars and two moons (original procedural art). Nebulae and galaxy are drawn half size, stars
* and moons full size. Drawn before the aurora and the volumetric clouds, so both stay in front. The stock cloud layers
* are covered by it; the stock moon can be kept. Off by default; night, outdoors, not with Compat.OriginalBehaviour.
* No hooks or engine writes.
*/
class FantasySkyEffect : public EffectRecord
{
public:
	FantasySkyEffect() : EffectRecord("FantasySky") { needsPrefill = false; usesSourceBuffer = false; };

	struct SettingsStruct {
		float		Brightness = 1.0f;
		float		Nebula = 1.0f;
		float		Stars = 1.0f;
		float		Galaxy = 1.0f;
		float		HorizonBlend = 0.12f;
		float		Rotation = 1.0f;
		float		MoonSize = 1.0f;
		bool		Moons = true;
		bool		ShootingStars = true;
		bool		KeepMoon = true;
		bool		WaterReflection = true;
		int			Style = 0;			// 0 = nebulae in the Color keys, else a named style (FantasySky.cpp)
		float		Speed = 1.0f;
		D3DXVECTOR3	ColorA;
		D3DXVECTOR3	ColorB;
	};
	SettingsStruct	Settings;

	struct ConstantsStruct {
		D3DXVECTOR4	Data;		// x = night, y = time, z = nebula, w = star density
		D3DXVECTOR4	Shape;		// x = galaxy, y = horizon blend, z = pixel angle, w = keep the stock moon
		D3DXVECTOR4	Look;		// x = brightness, y = shooting stars, zw = half-size texel
		D3DXVECTOR4	Rot[3];
		D3DXVECTOR4	ColorA;
		D3DXVECTOR4	ColorB;
		D3DXVECTOR4	Masser;		// xyz = direction, w = angular radius
		D3DXVECTOR4	Secunda;
		D3DXVECTOR4	MoonLight;
		D3DXVECTOR4	StockMoon;	// the game's moon(s): xyz = direction, w = disc radius
		D3DXVECTOR4	StockMoonB;
		D3DXVECTOR4	StyleA;		// x = cover, y = gas gain, z = filament gain, w = warp
		D3DXVECTOR4	StyleB;		// x = dust, y = galaxy gain, z = galaxy tightness, w = animation angle
		D3DXVECTOR4	SkyLow;
		D3DXVECTOR4	SkyHigh;
	};
	ConstantsStruct	Constants;

	struct TexturesStruct {
		IDirect3DTexture9* BufferTexture = nullptr;
		IDirect3DSurface9* BufferSurface = nullptr;
	};
	TexturesStruct	Textures;

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender();
	void	RenderSky(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface);

private:
	double	phase = 0.0;
	double	flow = 0.0;			// animation angle of the drifting gas, radians
	double	turn = 0.0;			// how far the sky has turned, radians
	float	lastHour = -1.0f;
};
