#pragma once

/*
* Fantasy night sky: replaces the night gradient and the stock stars on sky pixels with nebulae, a galaxy band, coloured
* twinkling stars, shooting stars and two moons (original procedural art). Nebulae and galaxy are baked into an equirect
* texture (over a few frames, only when the style, colours, amounts or size change) and looked up each frame. Drawn before the aurora and the volumetric clouds, so both stay in front. The stock cloud layers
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
		int			BakeSize = 2;		// 1 = 1024x512, 2 = 2048x1024
		float		FadeSeconds = 60.0f;
		float		Latitude = 36.0f;	// style 6
		bool		RealDate = true;	// style 6: the sky of the game's date, else mid July
		float		CityGlow = 0.0f;	// style 6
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
		D3DXVECTOR4	BakeData;	// x = cross-fade to the next bake, y = bake width
		D3DXVECTOR4	NextRot[3];
		D3DXVECTOR4	StarMix;	// styles 6+: x = crowding base, y = per gas brightness, z = their share, w = brightness
		D3DXVECTOR4	Local;		// x = style 6 share, y = zodiacal light, z = city glow, w = drift of the lookup
		D3DXVECTOR4	Sun;
		D3DXVECTOR4	Ecliptic;
	};
	ConstantsStruct	Constants;

	struct TexturesStruct {
		IDirect3DTexture9* BakeTexture = nullptr;		// the baked sky that shows
		IDirect3DSurface9* BakeSurface = nullptr;
		IDirect3DTexture9* NextTexture = nullptr;		// the one being baked or faded in
		IDirect3DSurface9* NextSurface = nullptr;
		IDirect3DTexture9* PhotoTexture = nullptr;		// traced outlines and palettes of styles 7-9
	};
	TexturesStruct	Textures;

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender();
	void	RenderSky(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface);
	bool	HasSky() const { return haveBake; }	// there is a baked sky to show

private:
	// what a bake holds; a change in any of it needs a new one
	struct BakeKey {
		int				style;
		int				width;
		D3DXVECTOR3		colorA, colorB;		// 0-1, as chosen (only style 0 uses the settings' colours)
		float			nebula, galaxy;
		ID3DXEffect*	effect;				// a reloaded shader bakes again
	};
	BakeKey	WantedKey() const;
	bool	CreateBakeTextures(int width);
	void	ReleaseBakeTextures();
	void	BakeTiles(IDirect3DDevice9* Device, IDirect3DSurface9* Surface, const BakeKey& key, int first, int count);
	void	UpdateBake(IDirect3DDevice9* Device);
	void	UpdateSkyConstants();
	void	FrameRows(int style, D3DXVECTOR4* rows) const;	// local -> the frame the style is baked in
	void	UpdateRealSky(float hour);

	BakeKey	shownKey = {}, nextKey = {};
	bool	haveBake = false;
	int		failedWidth = 0;		// the textures could not be made at this size: not tried again
	bool	baking = false;			// tiles of nextKey are being drawn into NextTexture
	bool	fading = false;			// NextTexture is complete and fading in
	int		tile = 0;
	float	fade = 0.0f;
	ULONGLONG	lastDrawn = 0;		// when the sky was last drawn: after a gap (load screen, day, indoors) a change shows at once

	double	phase = 0.0;
	double	flow = 0.0;			// animation angle of the drifting gas, radians
	double	turn = 0.0;			// how far the sky has turned, radians
	float	lastHour = -1.0f;
	D3DXVECTOR4	turnRows[3];		// the pole rotation (styles 0-5 and every style's stars)
	D3DXVECTOR4	galacticRows[3];	// the real sky (style 6)
};
