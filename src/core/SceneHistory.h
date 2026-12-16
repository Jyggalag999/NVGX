#pragma once

// Last frame's lit picture (shadows, occlusion and fog applied; half resolution) and the matrix that finds a point of this
// frame in it. Read by WetWorld's lit reflections and AmbientLight's bounced light. Captured only while one of them asks.

// Moves a current view-space position into the last frame's clip space (history lookup).
void ViewReprojection(const D3DXMATRIX& viewNow, const D3DXMATRIX& invViewNow,
	const D3DXMATRIX& viewLast, const D3DXMATRIX& invViewLast, const D3DXMATRIX& projLast, D3DXMATRIX* result);

class SceneHistory {
public:
	IDirect3DTexture9*	Texture = nullptr;
	IDirect3DSurface9*	Surface = nullptr;
	IDirect3DTexture9*	DepthTexture = nullptr;
	float				DepthFar = 0.0f;
	D3DXMATRIX			Reproject;	// current view space -> the captured frame's clip space, set by Usable

	void	Capture(IDirect3DDevice9* Device, IDirect3DSurface9* Source, IDirect3DSurface9* DepthSource = nullptr);
	bool	Usable();	// true when the capture is the previous frame's (no cell change or pause in between)

private:
	D3DXMATRIX	view, invView, proj;
	IDirect3DSurface9* depthSurface = nullptr;
	D3DSURFACE_DESC depthDesc = {};
	D3DFORMAT	format = D3DFMT_UNKNOWN;
	UINT		width = 0, height = 0;
	double		time = -1.0;
};
