#pragma once

/*
* Temporal anti-aliasing (ported from NVR Unofficial Optimized p84, GPL, trimmed to the native D3D9 path: no FSR, DLSS,
* upscaling or DXVK pass; credit in THIRD-PARTY-NOTICES). Each frame is blended with the last one, reprojected for camera
* motion. With Jitter the world is rendered with the projection shifted by a fraction of a pixel (8-frame Halton), so a
* still image gets several samples per pixel. The jitter is applied around the game's world scene render only and is taken
* off again before every NVR effect runs, so AmbientLight, clouds and the other temporal effects see the steady camera.
* Off by default (Status Enabled = false) and with Compat.OriginalBehaviour: no jitter, no pass.
*/
class TAAEffect : public EffectRecord
{
public:
	TAAEffect() : EffectRecord("TAA") { needsPrefill = false; ZeroMemory(&Constants, sizeof(Constants)); D3DXMatrixIdentity(&Constants.PrevViewTransform); };

	struct TAASettingsStruct {
		float	HistoryWeight = 0.9f;
		float	ClipGamma = 1.0f;
		bool	Jitter = true;
		float	WeaponTAA = 1.0f;
		float	Sharpness = 0.5f;
		float	MipBias = -0.5f;
	};
	TAASettingsStruct	Settings;

	struct TAAStruct {
		D3DXVECTOR4	Data;			// x = history weight, y = clip gamma, z = history valid
		D3DXVECTOR4	PrevProjection;	// x, y = previous projection scale
		D3DXVECTOR4	CameraDelta;	// camera move since last frame
		D3DXVECTOR4	Weapon;			// x = history scale on the first-person weapon
		D3DXVECTOR4	Sharpen;		// x = sharpness
		D3DXMATRIX	PrevViewTransform;
	};
	TAAStruct	Constants;

	IDirect3DTexture9*	HistoryTexture = nullptr;
	IDirect3DSurface9*	HistorySurface = nullptr;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();
	const char*	PassProfileName(UINT Pass) override { return Pass == 0 ? "TAA resolve" : "TAA output"; }
	void	Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) override;

	// Around the game's world scene render (Render.cpp hook).
	void	BeginJitter(bool firstWorld);
	void	EndJitter();
	bool	IsJitterActive() const { return jitterActive; }
	// the jitter the current world image was drawn with, in view units at depth 1 (right, up): stays after EndJitter
	float	DrawnShiftX() const { return drawnShiftX; }
	float	DrawnShiftY() const { return drawnShiftY; }
	int		FrameIndex() const { return Enabled && Settings.Jitter ? jitterIndex : 0; }	// hashed alpha moves its pattern with it

private:
	bool		historyValid = false;
	UINT		historyWidth = 0, historyHeight = 0;
	double		lastResolve = -1.0;
	int			jitterIndex = 0;
	bool		jitterActive = false;
	bool		mipBiasActive = false;
	NiCamera*	jitterCamera = nullptr;
	float		frustumShiftX = 0.0f;
	float		frustumShiftY = 0.0f;
	float		drawnShiftX = 0.0f;
	float		drawnShiftY = 0.0f;
	bool		texturesFailed = false;
	D3DXVECTOR4	prevCameraPosition = D3DXVECTOR4(0, 0, 0, 0);

	bool	EnsureTextures();
	void	RememberCamera();
	void	SetMipBias(float bias);
	bool	WillResolveThisFrame();
};
