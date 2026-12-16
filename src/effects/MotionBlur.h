#pragma once

class MotionBlurEffect : public EffectRecord
{
public:
	MotionBlurEffect() : EffectRecord("MotionBlur") { D3DXMatrixIdentity(&Constants.PrevViewTransform); D3DXMatrixIdentity(&lastView); };

	struct ValuesStruct {
		float BlurCutOff;
		float GaussianWeight;
		float BlurScale;
		float BlurOffsetMax;
	};

	struct MotionBlurSettings {
		ValuesStruct ThirdPerson;
		ValuesStruct FirstPerson;
		int		Mode = 1;				// 0 = the old one-direction screen smear, 1 = depth-aware reconstruction
		float	Shutter = 0.5f;
		float	CameraMove = 0.3f;
		int		MaxBlurPixels = 20;
		int		Samples = 15;
		int		DebugView = 0;
	};
	MotionBlurSettings Settings;

	struct MotionBlurStruct {
		D3DXVECTOR4		BlurParams;
		D3DXVECTOR4		Data;
		float			oldAngleX;
		float			oldAngleZ;
		float			oldAmountX;
		float			oldAmountY;
		float			oldoldAmountX;
		float			oldoldAmountY;
		// Mode 1 (reconstruction)
		D3DXVECTOR4		Velocity;		// x = motion to blur radius, y = camera move scale, z = longest radius in pixels, w = samples
		D3DXVECTOR4		Tiles;			// x, y = velocity buffer size, z = tile size in velocity texels, w = debug view
		D3DXVECTOR4		TileCount;		// x, y = tile buffer size
		D3DXVECTOR4		PrevProjection;
		D3DXVECTOR4		CameraDelta;
		D3DXMATRIX		PrevViewTransform;
	};
	MotionBlurStruct	Constants;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();
	const char*	PassProfileName(UINT Pass) override;
	void	Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) override;

	// Once per frame before the effect chain: this frame's camera motion for the reconstruction.
	void	PrepareFrame();

private:
	// velocity (half resolution), longest velocity per tile (two passes), longest of the 3x3 neighbouring tiles
	enum { VelocityBuffer, TileXBuffer, TileBuffer, NeighbourBuffer, BufferCount };
	IDirect3DTexture9*	Textures[BufferCount] = {};
	IDirect3DSurface9*	Surfaces[BufferCount] = {};
	int			tileSize = 0;				// velocity texels per tile the buffers were made for
	bool		texturesFailed = false;
	bool		cameraValid = false;
	double		lastLegacyUpdate = -1.0;
	bool		moving = false;
	LARGE_INTEGER	lastFrame = {};
	D3DXMATRIX	lastView;					// last frame's camera
	D3DXVECTOR2	lastProjection = D3DXVECTOR2(0, 0);
	D3DXVECTOR4	lastPosition = D3DXVECTOR4(0, 0, 0, 0);

	bool	UseReconstruction();
	bool	EnsureTextures(int tile);
	void	ReleaseTextures();
};