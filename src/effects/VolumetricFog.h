#pragma once

class VolumetricFogEffect : public EffectRecord
{
public:
	VolumetricFogEffect() : EffectRecord("VolumetricFog") {};

	struct VolumetricFogStruct {
		D3DXVECTOR4		LowFog;
		D3DXVECTOR4		HighFog;
		D3DXVECTOR4		SimpleFog;
		D3DXVECTOR4		Blend;
		D3DXVECTOR4		Height;
		D3DXVECTOR4		Data;
		D3DXVECTOR4		Scatter;	// scatter height fog: x amount (0 = off), y density, z height falloff, w base height
		D3DXVECTOR4		Scatter2;	// x sun scatter, y anisotropy, z start distance
		D3DXVECTOR4		Modern[6];	// p84 fog model (Modern = true), see the shader
		D3DXVECTOR4		Mist;		// mist pockets: x strength (0 = off), y layer depth, w pull towards water height
		D3DXVECTOR4		Mist2;		// x range, game units
		D3DXVECTOR4		Tint;		// fog colour: rgb (linear), w strength (0 = the weather's fog colour)
		D3DXVECTOR4		Dense;		// dense fog bank: x amount (0 = off), y extinction per metre, z top (world Z), w fade above the top (m)
		D3DXVECTOR4		Dense2;		// x sky share, y noise, z sun glow, w longest distance counted for the sky (m)
	};
	VolumetricFogStruct	Constants;

	float	Amount;
	float	AmountInteriors;

	// mist pockets (exteriors)
	float	mistStrength = 0.0f;
	float	mistHours = 0.0f;	// 0 = all day, 1 = only around dawn, dusk and the night
	float	mistDamp = 0.0f;	// 1 while it rains, dries over some game hours
	float	mistLastHour = -1.0f;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();

	void	Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface,
		UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) override;
	bool	CanComposite();
	void	RenderDenseFog(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget);
	bool	compositeShadow = false;
	bool	compositeAO = false;
	bool	compositeApplied = false;
	bool	compositeFailed = false;
	IDirect3DTexture9* compositeAOTexture = nullptr;
};
