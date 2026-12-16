#pragma once

// Sun shadows for a picture-in-picture scope (core/ScopeCamera.h). The main view's shadows are a screen pass, so the scope's
// own picture never got them. Drawn by ScopeScene::Draw right after the scope's scene, over its picture, with the cascades
// and the cloud shadow map of the last frame. Switch: [_Main.Main.Scope] Shadows.
class ScopeShadowsEffect : public EffectRecord
{
public:

	ScopeShadowsEffect() : EffectRecord("ScopeShadows") {};

	struct ScopeShadowsStruct {
		D3DXVECTOR4		Offset;		// xyz: scope camera - the camera the cascades are relative to, w: 1 = reversed depth
		D3DXVECTOR4		MainCamera;	// xyz: the main camera of the last frame (centre of the cloud shadow map)
		D3DXVECTOR4		Projection;	// xy: projection scale, zw: projection offset
		D3DXVECTOR4		Size;		// xy: picture size / depth buffer size, zw: one pixel of the picture in uv
	};
	ScopeShadowsStruct	Constants;

	// The scope's picture is RT0 and its depth buffer is bound. MainCamera: the main camera's position before
	// BeginExtraCamera. Every device state is put back.
	void	Draw(IDirect3DDevice9* Device, NiCamera* Camera, const D3DXVECTOR4& MainCamera);

	void	UpdateConstants() {};
	void	UpdateSettings() {};
	void	RegisterConstants();
	void	RegisterTextures();

private:
	bool	Prepare(IDirect3DDevice9* Device, const D3DSURFACE_DESC& Picture, const D3DSURFACE_DESC& Depth);
	bool	ResolveDepth(IDirect3DSurface9* Depth);

	IDirect3DTexture9*		PictureTexture = nullptr;	// copy of the scope's picture
	IDirect3DSurface9*		PictureSurface = nullptr;
	IDirect3DTexture9*		DepthTexture = nullptr;		// INTZ, the scope's depth
	IDirect3DStateBlock9*	State = nullptr;
	IDirect3DSurface9*		Registered = nullptr;		// NVAPI only: the depth surface registered last (not referenced)
	D3DSURFACE_DESC			pictureDesc = {}, depthDesc = {};
	bool					failed = false;
	bool					logged = false;
};
