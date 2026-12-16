#pragma once

// Ambient light: half-resolution GTAO-style occlusion, ported from NVR Unofficial Optimized (p84), GPL.
// The light grid, interior balance, skylighting and p84's ComputeGI were not ported; with our DXVK build the bounced light
// can come from our own visibility bitmask shader (GICompute).
class AmbientLightEffect : public EffectRecord
{
public:
	AmbientLightEffect() : EffectRecord("AmbientLight") {};

	struct ConstantsStruct {
		D3DXVECTOR4	Data;	// x radius, y occlusion strength, z 0, w draw distance
		D3DXVECTOR4	Data2;	// x darkest occlusion, y brightness fade, z blur radius, w debug view
	};
	ConstantsStruct	Constants = {};

	IDirect3DTexture9*	prepTexture = nullptr;
	IDirect3DSurface9*	prepSurface = nullptr;
	IDirect3DTexture9*	bufferTexture[2] = {};
	IDirect3DSurface9*	bufferSurface[2] = {};
	IDirect3DTexture9*	historyTexture[2] = {};
	IDirect3DSurface9*	historySurface[2] = {};
	IDirect3DTexture9*	occlusionHistory[2] = {};
	IDirect3DSurface9*	occlusionHistorySurface[2] = {};
	bool				buffersTried = false;
	int					historyIndex = 0;
	bool				historyValid = false;
	bool				temporal = true;
	float				giStrength = 0.0f;	// bounced light from the last frame's picture, 0 = off
	bool				giCompute = false;	// bounced light by Compute/Ssgi.comp (our DXVK build)
	IUnknown*			giShader = nullptr;
	IDirect3DTexture9*	giTexture = nullptr;	// rgb bounced light, a the estimate's occlusion
	bool				giFailed = false;
	bool				noEdgeOutline = true;
	int					normalSmoothing = 36;
	float				normalSmoothingWorld = 0.0f;
	float				horizonBias = 0.0f;
	D3DXMATRIX			lastView, lastInvView, lastProj;
	double				lastTime = 0.0;
	unsigned			frameNumber = 0;
	bool				prepared = false;

	void	EnsureBuffers();
	bool	EnsureComputeGI(UINT Width, UINT Height);
	bool	DispatchComputeGI(UINT Width, UINT Height);
	bool	RenderPrepare(IDirect3DDevice9* Device);
	void	UpdateConstants() {};
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();
	void	Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget,
		IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget,
		IDirect3DSurface9* SourceBuffer) override;
};
