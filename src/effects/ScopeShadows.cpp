#include "ScopeShadows.h"
#include "../core/GpuProfiler.h"

void ScopeShadowsEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_ScopeShadowOffset", &Constants.Offset);
	TheShaderManager->RegisterConstant("TESR_ScopeShadowMainCamera", &Constants.MainCamera);
	TheShaderManager->RegisterConstant("TESR_ScopeShadowProjection", &Constants.Projection);
	TheShaderManager->RegisterConstant("TESR_ScopeShadowSize", &Constants.Size);
}

void ScopeShadowsEffect::RegisterTextures() {
	TheTextureManager->RegisterTexture("TESR_ScopePicture", (IDirect3DBaseTexture9**)&PictureTexture);
	TheTextureManager->RegisterTexture("TESR_ScopeDepth", (IDirect3DBaseTexture9**)&DepthTexture);
}

// Textures the size of the scope's picture and depth buffer, made again when another scope uses other sizes.
bool ScopeShadowsEffect::Prepare(IDirect3DDevice9* Device, const D3DSURFACE_DESC& Picture, const D3DSURFACE_DESC& Depth) {
	if (failed) return false;
	if (!PictureTexture || pictureDesc.Width != Picture.Width || pictureDesc.Height != Picture.Height || pictureDesc.Format != Picture.Format) {
		if (PictureSurface) { PictureSurface->Release(); PictureSurface = nullptr; }
		if (PictureTexture) { PictureTexture->Release(); PictureTexture = nullptr; }
		if (FAILED(Device->CreateTexture(Picture.Width, Picture.Height, 1, D3DUSAGE_RENDERTARGET, Picture.Format, D3DPOOL_DEFAULT, &PictureTexture, NULL)) ||
			FAILED(PictureTexture->GetSurfaceLevel(0, &PictureSurface))) failed = true;
		pictureDesc = Picture;
	}
	if (!failed && (!DepthTexture || depthDesc.Width != Depth.Width || depthDesc.Height != Depth.Height)) {
		if (DepthTexture) { DepthTexture->Release(); DepthTexture = nullptr; }
		if (FAILED(Device->CreateTexture(Depth.Width, Depth.Height, 1, D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'), D3DPOOL_DEFAULT, &DepthTexture, NULL))) failed = true;
		else if (!TheRenderManager->RESZ) NvAPI_D3D9_RegisterResource(DepthTexture);
		depthDesc = Depth;
	}
	if (!failed && !State && FAILED(Device->CreateStateBlock(D3DSBT_ALL, &State))) failed = true;
	if (failed) Logger::Log("[ERROR] [Scope] Shadows: could not create the textures for the scope's shadows, they stay off.");
	return !failed;
}

// RenderManager::ResolveDepthBuffer for the bound depth buffer; its NVAPI path only knows the frame's own depth surface.
bool ScopeShadowsEffect::ResolveDepth(IDirect3DSurface9* Depth) {
	if (TheRenderManager->RESZ) {
		TheRenderManager->ResolveDepthBuffer(DepthTexture);
		return true;
	}
	if (Registered != Depth) {
		NvAPI_D3D9_RegisterResource(Depth);
		Registered = Depth;
	}
	return NvAPI_D3D9_StretchRectEx(TheRenderManager->device, Depth, NULL, DepthTexture, NULL, D3DTEXF_NONE) == NVAPI_OK;
}

void ScopeShadowsEffect::Draw(IDirect3DDevice9* Device, NiCamera* Camera, const D3DXVECTOR4& MainCamera) {
	ShadowsExteriorEffect* shadows = TheShaderManager->Effects.ShadowsExteriors;
	if (!Enabled || !Effect || !Camera || !TheSettingManager->SettingsMain.Main.RenderEffects) return;
	if (!shadows || !shadows->Enabled || !shadows->ShouldRender() || !TheShaderManager->GameState.isExterior || !shadows->ShadowAtlasTexture) return;

	const NiFrustum& frustum = Camera->Frustum;
	const float width = frustum.Right - frustum.Left, height = frustum.Top - frustum.Bottom;
	if (frustum.Ortho || !(width > 1.0e-6f) || !(height > 1.0e-6f)) return;

	IDirect3DSurface9* target = nullptr;
	IDirect3DSurface9* depth = nullptr;
	D3DSURFACE_DESC picture = {}, depthInfo = {};
	if (SUCCEEDED(Device->GetRenderTarget(0, &target)) && target && SUCCEEDED(Device->GetDepthStencilSurface(&depth)) && depth &&
		SUCCEEDED(target->GetDesc(&picture)) && SUCCEEDED(depth->GetDesc(&depthInfo)) && Prepare(Device, picture, depthInfo)) {
		GpuScope gpuScope(Device, "Scope shadows");
		State->Capture();

		const bool resolved = ResolveDepth(depth);
		const bool copied = resolved && SUCCEEDED(Device->StretchRect(target, NULL, PictureSurface, NULL, D3DTEXF_NONE));
		if (!logged) {
			logged = true;
			Logger::Log("[Scope] Shadows: picture %ux%u (format %u), depth %ux%u (format %u, multisample %u): %s.", picture.Width, picture.Height, (unsigned)picture.Format,
				depthInfo.Width, depthInfo.Height, (unsigned)depthInfo.Format, (unsigned)depthInfo.MultiSampleType,
				copied ? "sun shadows are drawn into the scope" : resolved ? "FAILED to copy the picture" : "FAILED to read the depth");
		}
		if (copied) {
			const NiPoint3& at = Camera->m_worldTransform.pos;
			const D3DXVECTOR3& from = shadows->ShadowMaps[ShadowsExteriorEffect::MapNear].CameraTranslation;
			Constants.Offset = D3DXVECTOR4(at.x - from.x, at.y - from.y, at.z - from.z, TheRenderManager->IsReversedDepth() ? 1.0f : 0.0f);
			Constants.MainCamera = MainCamera;
			Constants.Projection = D3DXVECTOR4(2.0f / width, 2.0f / height, -(frustum.Right + frustum.Left) / width, -(frustum.Top + frustum.Bottom) / height);
			Constants.Size = D3DXVECTOR4((float)picture.Width / (float)depthInfo.Width, (float)picture.Height / (float)depthInfo.Height,
				1.0f / (float)picture.Width, 1.0f / (float)picture.Height);

			Device->SetDepthStencilSurface(NULL);
			D3DVIEWPORT9 viewport = { 0, 0, picture.Width, picture.Height, 0.0f, 1.0f };
			Device->SetViewport(&viewport);
			Device->SetStreamSource(0, TheShaderManager->FrameVertex, 0, 5 * sizeof(float));
			Device->SetFVF(FrameFVF);
			Effect->SetTechnique(Effect->GetTechnique(0));
			SetCT();
			UINT passes = 0;
			if (SUCCEEDED(BeginEffect(&passes))) {
				Effect->BeginPass(0);
				Device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
				Device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
				Device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
				Device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				Device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
				Device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
				Device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
				Device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
				Device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
				Device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
				Device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
				Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
				Effect->EndPass();
				EndEffect();
			}
			Device->SetDepthStencilSurface(depth);
		}

		State->Apply();
		// SetCT wrote through the game's render-state cache and the state block put the device back behind its back: tell the
		// cache what the device holds (same as VolumetricCloudsEffect::DrawIntoReflection).
		if (copied) for (UInt32 c = 0; c < TextureShaderValuesCount; c++) {
			const UInt32 stage = TextureShaderValues[c].RegisterIndex;
			if (stage >= 16) continue;
			IDirect3DBaseTexture9* texture = nullptr;
			Device->GetTexture(stage, &texture);
			TheRenderManager->renderState->SetTexture(stage, texture);
			if (texture) texture->Release();
			for (int i = 1; i < SamplerStatesMax; i++) {
				DWORD value = 0;
				if (SUCCEEDED(Device->GetSamplerState(stage, (D3DSAMPLERSTATETYPE)i, &value)))
					TheRenderManager->SetSamplerState(stage, (D3DSAMPLERSTATETYPE)i, value);
			}
		}
	}
	if (depth) depth->Release();
	if (target) target->Release();
}
