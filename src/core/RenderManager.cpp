#include "DxvkKind.h"
#include "DxvkExt.h"

#define RESZ_CODE 0x7FA05000

void RenderManager::CreateD3DMatrix(D3DMATRIX* Matrix, NiTransform* Transform) {

	NiMatrix33* Rot = &Transform->rot;
	NiPoint3* Pos = &Transform->pos;
	float Scale = Transform->scale;

	Matrix->_11 = Rot->data[0][0] * Scale;
	Matrix->_12 = Rot->data[1][0] * Scale;
	Matrix->_13 = Rot->data[2][0] * Scale;
	Matrix->_14 = 0.0f;
	Matrix->_21 = Rot->data[0][1] * Scale;
	Matrix->_22 = Rot->data[1][1] * Scale;
	Matrix->_23 = Rot->data[2][1] * Scale;
	Matrix->_24 = 0.0f;
	Matrix->_31 = Rot->data[0][2] * Scale;
	Matrix->_32 = Rot->data[1][2] * Scale;
	Matrix->_33 = Rot->data[2][2] * Scale;
	Matrix->_34 = 0.0f;
	Matrix->_41 = Pos->x - CameraPosition.x;
	Matrix->_42 = Pos->y - CameraPosition.y;
	Matrix->_43 = Pos->z - CameraPosition.z;
	Matrix->_44 = 1.0f;

}

void RenderManager::GetScreenSpaceBoundSize(NiPoint2* BoundSize, NiBound* Bound, float ZeroTolerance) {
		
	NiCamera* Camera = WorldSceneGraph->camera;
	NiMatrix33* WorldRotate = &Camera->m_worldTransform.rot;
	NiPoint3 BoundPos = { Bound->Center.x - Camera->m_worldTransform.pos.x, Bound->Center.y - Camera->m_worldTransform.pos.y, Bound->Center.z - Camera->m_worldTransform.pos.z};
	float BoundViewDist = BoundPos * BoundPos;
	float Ratio = Bound->Radius;

	if (BoundViewDist < ZeroTolerance) {
		if (BoundViewDist > -ZeroTolerance) {
			BoundSize->x = FLT_MAX;
			BoundSize->y = FLT_MAX;
			return;
		}
		BoundViewDist = -BoundViewDist;
	}

	if (!Camera->Frustum.Ortho) Ratio /= BoundViewDist;
	BoundSize->x = Ratio * 2.0f / (Camera->Frustum.Right - Camera->Frustum.Left);
	BoundSize->y = Ratio * 2.0f / (Camera->Frustum.Top - Camera->Frustum.Bottom);

}

float RenderManager::GetObjectDistance(NiBound* Bound){
	NiCamera* Camera = WorldSceneGraph->camera;
	NiMatrix33* WorldRotate = &Camera->m_worldTransform.rot;
	NiPoint3 BoundPos = { Bound->Center.x - Camera->m_worldTransform.pos.x, Bound->Center.y - Camera->m_worldTransform.pos.y, Bound->Center.z - Camera->m_worldTransform.pos.z };
    return sqrt(BoundPos * BoundPos);
}

bool RenderManager::IsReversedDepth() {
	return NiDX9Renderer::GetSingleton()->m_fZClear < 1.0f;
}

void RenderManager::UpdateSceneCameraData() {

	NiCamera* Camera = WorldSceneGraph->camera;

	if (Camera) {
		NiMatrix33* WorldRotate = &Camera->m_worldTransform.rot;
		NiPoint3* WorldTranslate = &Camera->m_worldTransform.pos;
		
		CameraForward.x = WorldRotate->data[0][0];
		CameraForward.y = WorldRotate->data[1][0];
		CameraForward.z = WorldRotate->data[2][0];
		CameraPosition = WorldTranslate->toD3DXVEC4();
	}

}

void RenderManager::SetupSceneCamera() {

	NiCamera* Camera = WorldSceneGraph->camera;

	if (Camera) {
		NiPoint3 Loc = *Pointers::Generic::CameraLocation;
		NiPoint3 Forward = { 0.0f, 0.0f, 0.0f };
		NiPoint3 Up = { 0.0f, 0.0f, 0.0f };
		NiPoint3 Right = { 0.0f, 0.0f, 0.0f };
		NiMatrix33* WorldRotate = &Camera->m_worldTransform.rot;
		NiPoint3* WorldTranslate = &Camera->m_worldTransform.pos;
		NiFrustum* Frustum = &Camera->Frustum;
		float FrustumWidth = Frustum->Right - Frustum->Left;
		float FrustumHeight = Frustum->Top - Frustum->Bottom;
		
		// projection transform built according to this:
		// https://learn.microsoft.com/en-us/windows/win32/direct3d9/projection-transform
		float aspectRatio = FrustumWidth / FrustumHeight;
		float nearZ = Frustum->Near;
		float farZ = Frustum->Far;
		float fInvFmN = 1.0f / (farZ - nearZ);

		float RpL = Frustum->Right + Frustum->Left; // always 0 for a viewport centered on 0 ?
		float TpB = Frustum->Top + Frustum->Bottom; // always 0 for a viewport centered on 0 ?

		// FOVData will contain x/y fov in degrees (x and y) and in radians (z and w);
		FOVData.y = (WorldSceneGraph->cameraFOV); // cameraFOV seems to be the vertical FOV?
		FOVData.w = D3DXToRadian(WorldSceneGraph->cameraFOV);
		FOVData.z = 2 * atan(tan(FOVData.w * 0.5) * aspectRatio);
		FOVData.x = D3DXToDegree(FOVData.z);

		memcpy(Pointers::Generic::CameraWorldTranslate, WorldTranslate, 0x0C);

		Forward.x = WorldRotate->data[0][0];
		Forward.y = WorldRotate->data[1][0];
		Forward.z = WorldRotate->data[2][0];
		Up.x = WorldRotate->data[0][1];
		Up.y = WorldRotate->data[1][1];
		Up.z = WorldRotate->data[2][1];
		Right.x = WorldRotate->data[0][2];
		Right.y = WorldRotate->data[1][2];
		Right.z = WorldRotate->data[2][2];

		// world translation
		worldMatrix._11 = 1.0f;
		worldMatrix._12 = 0.0f;
		worldMatrix._13 = 0.0f;
		worldMatrix._14 = 0.0f;
		worldMatrix._21 = 0.0f;
		worldMatrix._22 = 1.0f;
		worldMatrix._23 = 0.0f;
		worldMatrix._24 = 0.0f;
		worldMatrix._31 = 0.0f;
		worldMatrix._32 = 0.0f;
		worldMatrix._33 = 1.0f;
		worldMatrix._34 = 0.0f;
		worldMatrix._41 = -WorldTranslate->x;
		worldMatrix._42 = -WorldTranslate->y;
		worldMatrix._43 = -WorldTranslate->z;
		worldMatrix._44 = 1.0f;

		viewMatrix._11 = Right.x;
		viewMatrix._12 = Up.x;
		viewMatrix._13 = Forward.x;
		viewMatrix._14 = 0.0f;
		viewMatrix._21 = Right.y;
		viewMatrix._22 = Up.y;
		viewMatrix._23 = Forward.y;
		viewMatrix._24 = 0.0f;
		viewMatrix._31 = Right.z;
		viewMatrix._32 = Up.z;
		viewMatrix._33 = Forward.z;
		viewMatrix._34 = 0.0f;
		viewMatrix._41 = -(Right * Loc);
		viewMatrix._42 = -(Up * Loc);
		viewMatrix._43 = -(Forward * Loc);
		viewMatrix._44 = 1.0f;

		invViewMatrix._11 = Right.x;
		invViewMatrix._12 = Right.y;
		invViewMatrix._13 = Right.z;
		invViewMatrix._14 = 0.0f;
		invViewMatrix._21 = Up.x;
		invViewMatrix._22 = Up.y;
		invViewMatrix._23 = Up.z;
		invViewMatrix._24 = 0.0f;
		invViewMatrix._31 = Forward.x;
		invViewMatrix._32 = Forward.y;
		invViewMatrix._33 = Forward.z;
		invViewMatrix._34 = 0.0f;
		invViewMatrix._41 = Loc.x;
		invViewMatrix._42 = Loc.y;
		invViewMatrix._43 = Loc.z;
		invViewMatrix._44 = 1.0f;

		InvViewMatrix = invViewMatrix;
		ViewMatrix = viewMatrix;

		projMatrix._11 = 2.0f / FrustumWidth;
		projMatrix._12 = 0.0f;
		projMatrix._13 = 0.0f;
		projMatrix._14 = 0.0f;
		projMatrix._21 = 0.0f;
		projMatrix._22 = 2.0f / FrustumHeight;
		projMatrix._23 = 0.0f;
		projMatrix._24 = 0.0f;
		projMatrix._31 = -RpL / FrustumWidth;
		projMatrix._32 = -TpB / FrustumHeight;
		projMatrix._34 = 1.0f;
		projMatrix._41 = 0.0f;
		projMatrix._42 = 0.0f;
		projMatrix._44 = 0.0f;
		if (IsReversedDepth()) {
			projMatrix._33 = -(nearZ * fInvFmN);
			projMatrix._43 = nearZ * farZ * fInvFmN;
		}
		else {
			projMatrix._33 = farZ * fInvFmN;
			projMatrix._43 = -(nearZ * farZ * fInvFmN);
		}

		WorldViewProjMatrix = worldMatrix * viewMatrix * projMatrix;
		ViewProjMatrix = viewMatrix * projMatrix;
		D3DXMatrixInverse(&InvProjMatrix, NULL, &projMatrix);
		InvViewProjMatrix = InvProjMatrix * invViewMatrix;

		CameraForward = Forward.toD3DXVEC4();
		CameraPosition = WorldTranslate->toD3DXVEC4();

		// depth reconstruction constants
		//DepthConstants.x = - nearZ; //NearZ: TESR_ProjectionTransform._43 / TESR_ProjectionTransform._33
		DepthConstants.x = TheShaderManager->Effects.CombineDepth->Constants.viewNearZ; //NearZ: TESR_ProjectionTransform._43 / TESR_ProjectionTransform._33
		DepthConstants.y = 0.0f; // FarZ: (TESR_ProjectionTransform._33 * nearZ) / (TESR_ProjectionTransform._33 - 1.0f);
		DepthConstants.z = IsReversedDepth() ? 1.0f : 0.0f; // detect inverted depth buffer
		DepthConstants.w = 1.0f;

		CameraData.x = nearZ;
		CameraData.y = farZ;
		CameraData.z = FrustumWidth / FrustumHeight;
		CameraData.w = FOVData.x;
	}

}

// Adapted from Vegas Shaders (core/RenderManager.cpp). The main camera's values of this object's own members, kept while
// another camera's scene is drawn and put back after it.
void RenderManager::SaveCameraState(CameraState* state) {
	state->WorldViewProj = WorldViewProjMatrix;
	state->ViewProj = ViewProjMatrix;
	state->InvViewProj = InvViewProjMatrix;
	state->InvProj = InvProjMatrix;
	state->InvView = InvViewMatrix;
	state->View = ViewMatrix;
	state->CameraData = CameraData;
	state->FOVData = FOVData;
	state->CameraForward = CameraForward;
	state->CameraPosition = CameraPosition;
}

void RenderManager::RestoreCameraState(const CameraState* state) {
	WorldViewProjMatrix = state->WorldViewProj;
	ViewProjMatrix = state->ViewProj;
	InvViewProjMatrix = state->InvViewProj;
	InvProjMatrix = state->InvProj;
	InvViewMatrix = state->InvView;
	ViewMatrix = state->View;
	CameraData = state->CameraData;
	FOVData = state->FOVData;
	CameraForward = state->CameraForward;
	CameraPosition = state->CameraPosition;
}

// SetupSceneCamera's values for another camera, with the same formulas, into this object's own members only. Not written:
// the renderer's worldMatrix / viewMatrix / projMatrix / invViewMatrix (the game fills those when it makes the camera current,
// in BSShaderUtil::RenderScene), the game's camera globals, and DepthConstants (it describes the frame's depth texture). The
// field of view comes from the frustum: WorldSceneGraph->cameraFOV is the main camera's.
bool RenderManager::SetupExtraCamera(NiCamera* camera) {
	if (!camera) return false;
	const NiFrustum& frustum = camera->Frustum;
	const float width = frustum.Right - frustum.Left;
	const float height = frustum.Top - frustum.Bottom;
	const float nearZ = frustum.Near;
	const float farZ = frustum.Far;
	if (frustum.Ortho || !(width > 1.0e-6f) || !(height > 1.0e-6f) || !(nearZ > 0.0f) || !(farZ > nearZ)) return false;
	const float fInvFmN = 1.0f / (farZ - nearZ);

	const NiMatrix33& rot = camera->m_worldTransform.rot;
	NiPoint3 place = camera->m_worldTransform.pos;
	NiPoint3 loc = *Pointers::Generic::CameraLocation;
	NiPoint3 forward = { rot.data[0][0], rot.data[1][0], rot.data[2][0] };
	NiPoint3 up = { rot.data[0][1], rot.data[1][1], rot.data[2][1] };
	NiPoint3 right = { rot.data[0][2], rot.data[1][2], rot.data[2][2] };

	const D3DXMATRIX world(
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		-place.x, -place.y, -place.z, 1.0f);
	const D3DXMATRIX view(
		right.x, up.x, forward.x, 0.0f,
		right.y, up.y, forward.y, 0.0f,
		right.z, up.z, forward.z, 0.0f,
		-(right * loc), -(up * loc), -(forward * loc), 1.0f);
	const D3DXMATRIX invView(
		right.x, right.y, right.z, 0.0f,
		up.x, up.y, up.z, 0.0f,
		forward.x, forward.y, forward.z, 0.0f,
		loc.x, loc.y, loc.z, 1.0f);
	const bool reversed = IsReversedDepth();
	const D3DXMATRIX projection(
		2.0f / width, 0.0f, 0.0f, 0.0f,
		0.0f, 2.0f / height, 0.0f, 0.0f,
		-(frustum.Right + frustum.Left) / width, -(frustum.Top + frustum.Bottom) / height, reversed ? -(nearZ * fInvFmN) : farZ * fInvFmN, 1.0f,
		0.0f, 0.0f, reversed ? nearZ * farZ * fInvFmN : -(nearZ * farZ * fInvFmN), 0.0f);

	InvViewMatrix = invView;
	ViewMatrix = view;
	WorldViewProjMatrix = world * view * projection;
	ViewProjMatrix = view * projection;
	D3DXMatrixInverse(&InvProjMatrix, NULL, &projection);
	InvViewProjMatrix = InvProjMatrix * invView;

	CameraForward = forward.toD3DXVEC4();
	CameraPosition = place.toD3DXVEC4();

	// x, y: horizontal and vertical field of view in degrees; z, w: the same in radians
	const float horizontal = 2.0f * atanf(0.5f * width);
	const float vertical = 2.0f * atanf(0.5f * height);
	FOVData = D3DXVECTOR4(D3DXToDegree(horizontal), D3DXToDegree(vertical), horizontal, vertical);
	CameraData = D3DXVECTOR4(nearZ, farZ, width / height, FOVData.x);
	return true;
}

// detect if dxvk is present
bool getDXVKPresent() {
	DWORD  verHandle = 0;
	LPBYTE lpBuffer = NULL;

	DWORD  verSize = GetFileVersionInfoSizeA("d3d9.dll", &verHandle);
	if (verSize == NULL) return false;

	LPSTR verData = new char[verSize];
	if (!GetFileVersionInfoA("d3d9.dll", verHandle, verSize, verData)) {
		Logger::Log("couldn't find file version info");
		delete[] verData;
		return false;
	}

	struct LANGANDCODEPAGE {
		WORD wLanguage;
		WORD wCodePage;
	} *lpTranslate;

	UINT size = 0;
	if (!VerQueryValueA(verData, "\\VarFileInfo\\Translation", (LPVOID*)&lpTranslate, &size)) {
		delete[] verData;
		return false;
	}

	if (!size) {
		delete[] verData;
		return false;
	}

	for (UINT i = 0; i < (size / sizeof(struct LANGANDCODEPAGE)); i++)
	{
		char subblock[256];
		StringCchPrintfA(subblock, 256, "\\StringFileInfo\\%04x%04x\\ProductName", lpTranslate[i].wLanguage, lpTranslate[i].wCodePage);

		char* description = NULL;
		UINT dwBytes;
		VerQueryValueA(verData, subblock, (LPVOID*)&description, &dwBytes);

		if (!memcmp(description, "DXVK", 4)) {
			delete[] verData;
			return true;
		}
	}

	delete[] verData;
	return false;
}

struct DxvkRuntime {
	DxvkKind	Kind = DxvkKind::None;
	uint32_t	Caps = 0;		// bit 0: sharpenAlphaToCoverage
	char		Name[48] = "none";
};

static const DxvkRuntime& GetDxvkRuntime() {
	static const DxvkRuntime runtime = [] {
		DxvkRuntime r;
		typedef void (__stdcall* GetInfoFunc)(uint32_t*, uint32_t*);
		HMODULE module = GetModuleHandleA("d3d9.dll");
		GetInfoFunc getInfo = module ? (GetInfoFunc)GetProcAddress(module, "NVGX_GetDxvkInfo") : NULL;
		if (getInfo) {
			uint32_t version = 0;
			getInfo(&version, &r.Caps);
			r.Kind = DxvkKind::Nvgx;
			_snprintf_s(r.Name, sizeof(r.Name), _TRUNCATE, "NVGX DXVK %u.%u.%u", (version >> 16) & 0xFF, (version >> 8) & 0xFF, version & 0xFF);
		}
		else if (getDXVKPresent()) {
			r.Kind = DxvkKind::Stock;
			strcpy_s(r.Name, "stock DXVK");
		}
		return r;
	}();
	return runtime;
}

DxvkKind GetDxvkKind() { return GetDxvkRuntime().Kind; }
const char* DxvkKindName() { return GetDxvkRuntime().Name; }
bool DxvkSharpensCoverage() { return GetDxvkKind() == DxvkKind::Nvgx && (GetDxvkRuntime().Caps & 1); }

// Our DXVK with the sharpened alpha-to-coverage keeps transparency multisampling: it does not dither.
bool DxvkTMSAAOverridden() {
	static const bool overridden = TheSettingManager->SettingsMain.Main.DisableTMSAAWithDXVK && GetDxvkKind() != DxvkKind::None && !DxvkSharpensCoverage();
	return overridden;
}

std::string DxvkStatusText() {
	std::string text = std::string("DXVK: ") + DxvkKindName();
	if (DxvkTMSAAOverridden()) return text + ". Applied: transparency multisampling is off.";
	if (DxvkSharpensCoverage()) return text + ". Not applied: this build keeps the edges smooth.";
	return text + ". Not applied.";
}

const char* RenderManager::D3D9RuntimeDescription() {
	static char text[MAX_PATH + 64] = {};
	if (!text[0]) {
		char path[MAX_PATH] = {};
		HMODULE module = GetModuleHandleA("d3d9.dll");
		if (module) GetModuleFileNameA(module, path, MAX_PATH);
		_snprintf_s(text, sizeof(text), _TRUNCATE, "%s (%s)", getDXVKPresent() ? "DXVK" : "system Direct3D 9 or another wrapper", path[0] ? path : "path unknown");
	}
	return text;
}

void RenderManager::Initialize() {

	IDirect3D9* D3D = NULL;
	D3DDISPLAYMODE currentDisplayMode;

	Logger::Log("Extending the render manager...");
	CameraForward = { 0.0f, 0.0f, 0.0f, 0.0f };
	CameraPosition = { 0.0f, 0.0f, 0.0f, 0.0f };
	BackBuffer = NULL;
	SaveGameScreenShotRECT = { 0, 0, 256, 144 };
	IsSaveGameScreenShot = false;
	device->GetDirect3D(&D3D);
	D3D->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &currentDisplayMode);
	RESZ = D3D->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, currentDisplayMode.Format, D3DUSAGE_RENDERTARGET, D3DRTYPE_SURFACE, (D3DFORMAT)MAKEFOURCC('R','E','S','Z')) == D3D_OK;
	D3DADAPTER_IDENTIFIER9 adapter = {};
	if (SUCCEEDED(D3D->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &adapter)))
		Logger::Log("Graphics adapter: %s (vendor %04lX, device %04lX)", adapter.Description, adapter.VendorId, adapter.DeviceId);
	D3D->Release();
	DXVK = false;

	if (RESZ) {
		DXVK = getDXVKPresent();
		Logger::Log("Depth resolve: RESZ (%s).", DXVK ? "DXVK, any GPU brand" : "AMD/Intel driver");
		if (DXVK) Logger::Log("DXVK found");
	}
	else if (NvAPI_Initialize() == NVAPI_OK)
		Logger::Log("Depth resolve: NVAPI (NVIDIA driver).");
	else
		Logger::Log("ERROR: Cannot initialize the render manager. Graphics device not supported.");
	Logger::Log("D3D9 runtime: %s", D3D9RuntimeDescription());
	Logger::Log("DXVK: %s%s", DxvkKindName(), DxvkSharpensCoverage() ? " (sharpened alpha-to-coverage on)" : "");
	DxvkExt::Initialize(device);
	if (TheSettingManager->SettingsMain.Main.AnisotropicFilter >= 2) device->SetSamplerState(0, D3DSAMP_MAXANISOTROPY, TheSettingManager->SettingsMain.Main.AnisotropicFilter);
	BackBuffer = CreateHDRRenderTarget();
}

void RenderManager::ResolveDepthBuffer(IDirect3DTexture9* Buffer) {

	if (RESZ) {
		IDirect3DBaseTexture9 *pCurrTX = NULL;
		IDirect3DVertexShader9 *pCurrVS = NULL;
		IDirect3DPixelShader9 *pCurrPS = NULL;
		IDirect3DVertexBuffer9 *pCurrVX = NULL;
		UINT32 dCurrVO;
		UINT32 dCurrVS;
		DWORD dCurrZE;
		DWORD dCurrZW;
		DWORD dCurrCW;
		DWORD dCurrFVF;
		IDirect3DVertexDeclaration9* pCurrDecl = nullptr;

		D3DXVECTOR3 vDummyPoint(0.0f, 0.0f, 0.0f);
		device->GetFVF(&dCurrFVF);
		device->GetVertexDeclaration(&pCurrDecl);
		device->GetTexture(0, &pCurrTX);
		device->GetVertexShader(&pCurrVS);
		device->GetPixelShader(&pCurrPS);
		device->GetStreamSource(0, &pCurrVX, &dCurrVO, &dCurrVS);

		device->GetRenderState(D3DRS_ZENABLE, &dCurrZE);
		device->GetRenderState(D3DRS_ZWRITEENABLE, &dCurrZW);
		device->GetRenderState(D3DRS_COLORWRITEENABLE, &dCurrCW);
		device->SetVertexShader(NULL);
		device->SetPixelShader(NULL);
		device->SetFVF(D3DFVF_XYZ);
		device->SetTexture(0, Buffer);
		device->SetRenderState(D3DRS_ZENABLE, FALSE);
		device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
		device->SetRenderState(D3DRS_COLORWRITEENABLE, NULL);
		device->DrawPrimitiveUP(D3DPT_POINTLIST, 1, vDummyPoint, sizeof(D3DXVECTOR3));
		device->SetRenderState(D3DRS_ZENABLE, dCurrZE);
		device->SetRenderState(D3DRS_ZWRITEENABLE, dCurrZW);
		device->SetRenderState(D3DRS_COLORWRITEENABLE, dCurrCW);
		device->SetRenderState(D3DRS_POINTSIZE, RESZ_CODE);
		device->SetRenderState(D3DRS_POINTSIZE, NULL);

		device->SetFVF(dCurrFVF);
		device->SetVertexDeclaration(pCurrDecl);
		device->SetTexture(0, pCurrTX);
		device->SetVertexShader(pCurrVS);
		device->SetPixelShader(pCurrPS);
		device->SetStreamSource(0, pCurrVX, dCurrVO, dCurrVS);
		
		if (pCurrTX) pCurrTX->Release();
		if (pCurrVX) pCurrVX->Release();
		if (pCurrVS) pCurrVS->Release();
		if (pCurrPS) pCurrPS->Release();
		if (pCurrDecl) pCurrDecl->Release();
	}
	else {
		if (!TheTextureManager->DepthSurface) {
			device->GetDepthStencilSurface(&TheTextureManager->DepthSurface);
            D3DSURFACE_DESC desc;
            TheTextureManager->DepthSurface->GetDesc(&desc);
			if (desc.Format == (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z')) {
				void* Container = NULL;
				TheTextureManager->DepthSurface->GetContainer(IID_IDirect3DTexture9, &Container);
				TheTextureManager->DepthTextureINTZ = (IDirect3DTexture9*)Container;
				NvAPI_D3D9_RegisterResource(TheTextureManager->DepthTextureINTZ);
			}
			else {
				NvAPI_D3D9_RegisterResource(TheTextureManager->DepthSurface);
			}
		}

		if (TheTextureManager->DepthTextureINTZ)
			NvAPI_D3D9_StretchRectEx(device, TheTextureManager->DepthTextureINTZ, NULL, Buffer, NULL, D3DTEXF_NONE);
        else 
			NvAPI_D3D9_StretchRectEx(device, TheTextureManager->DepthSurface, NULL, Buffer, NULL, D3DTEXF_NONE);
	}
}

 

void RenderManager::CheckAndTakeScreenShot(IDirect3DSurface9* RenderTarget, bool HDR){
	if (Global->OnKeyDown(TheSettingManager->SettingsMain.Main.ScreenshotKey)) {
		char Filename[MAX_PATH];
		char Name[80];
		time_t CurrentTime = time(NULL);

		GetCurrentDirectoryA(MAX_PATH, Filename);
		strcat(Filename, "\\Screenshots");
		if (GetFileAttributesA(Filename) == INVALID_FILE_ATTRIBUTES) CreateDirectoryA(Filename, NULL);
		strftime(Name, 80, "\\%Y%m%d %H.%M.%S", localtime(&CurrentTime));
		strcat(Filename, Name);
		strcat(Filename, HDR?".hdr":".png");
		if (HDR)
			D3DXSaveSurfaceToFileA(Filename, D3DXIFF_HDR, RenderTarget, NULL, NULL);
		else
			D3DXSaveSurfaceToFileA(Filename, D3DXIFF_PNG, RenderTarget, NULL, NULL);

		InterfaceManager->ShowMessage("Screenshot taken!");
	}
/*	if (Global->OnKeyDown(0x17)) {
		char Filename[MAX_PATH];
		char Filename2[MAX_PATH];

		char Name[80];
		time_t CurrentTime = time(NULL);

		GetCurrentDirectoryA(MAX_PATH, Filename);
        strcat(Filename, "\\Test");
		if (GetFileAttributesA(Filename) == INVALID_FILE_ATTRIBUTES) CreateDirectoryA(Filename, NULL);
		strftime(Name, 80, "\\%Y%m%d %H.%M.%S", localtime(&CurrentTime));
		strcat(Filename, Name);
        strcpy(Filename2, Filename);
		strcat(Filename,  "D.jpg");
		strcat(Filename2, "R.jpg");
        Logger::Log("%s   %s", Filename, Filename2);
		D3DXSaveTextureToFileA(Filename, D3DXIFF_JPG, TheTextureManager->BaseHeightMapB, NULL);
		D3DXSaveTextureToFileA(Filename2, D3DXIFF_JPG, TheTextureManager->WaterReflectionMapB, NULL);
		InterfaceManager->ShowMessage("Textures taken!");
	} */

}


void DWNode::Create() { 
	
	DWNode* Node = (DWNode*)Pointers::Functions::MemoryAlloc(sizeof(DWNode)); Node->New(2048);

	Node->SetName("Passes...");
	*Pointers::Generic::DetectorWindowNode = Node;

}

DWNode* DWNode::Get() {
	
	return *(DWNode**)Pointers::Generic::DetectorWindowNode;

}

void DWNode::AddNode(const char* Name, NiAVObject* Child0, NiAVObject* Child1) {

	NiNode* Node = (NiNode*)Pointers::Functions::MemoryAlloc(sizeof(NiNode)); Node->New(2);

	Node->SetName(Name);
	Node->m_children.Add(&Child0); // We do not use the AddObject to avoid to alter the original object
	Node->m_children.Add(&Child1); // Same as above
	(*Pointers::Generic::DetectorWindowNode)->AddObject(Node, 1);

}
