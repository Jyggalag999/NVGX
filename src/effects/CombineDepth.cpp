#include "CombineDepth.h"


void CombineDepthEffect::UpdateConstants() {
	NiCamera* Camera = WorldSceneGraph->camera;

	if (!johnnyguitar || !JG_GetClipDist) {
		Constants.viewNearZ = Camera->Frustum.Near;
	}
	else {
		float nearZ = JG_GetClipDist();

		// With a custom viewmodel near plane (B42 Optics sets 0.1 while aiming), use the one the first person camera really
		// rendered with. The 0.3 floor is only the fallback before that camera has been seen.
		if (!nearZ) Constants.viewNearZ = Camera->Frustum.Near;
		else Constants.viewNearZ = viewModelNear > 0.0f ? viewModelNear : max(nearZ, 0.3);
	}
}

void CombineDepthEffect::BeginFrame() {
	Constants.ScopeLens = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
}

// Animation mods stack many nodes into the first person skeleton: the lens sits about 40 levels down in the test load order.
static const int ScopeSearchDepth = 128;

// A render-to-texture scope lens (B42 Optics): a visible shape named PRJ whose no-lighting texture is a rendered texture
// (JIP's ProjectExtraCamera puts it there).
static NiGeometry* FindScopeLens(NiAVObject* object, int depth) {
	if (!object || depth > ScopeSearchDepth || (object->m_flags & 1)) return nullptr;	// 1: app culled

	if (object->IsGeometry()) {
		if (!object->m_pcName || _stricmp(object->m_pcName, "PRJ")) return nullptr;
		NiGeometry* geometry = static_cast<NiGeometry*>(object);
		const UInt8* property = (const UInt8*)geometry->GetProperty(NiProperty::PropertyType::kType_Shade);
		if (!property || property[0x1C] != 0x15) return nullptr;	// BSShaderNoLightingProperty
		const UInt32* texture = *(const UInt32* const*)(property + 0x60);
		return texture && *texture == 0x0109DF8C ? geometry : nullptr;	// NiRenderedTexture
	}

	NiNode* node = object->IsNiNode();
	if (!node) return nullptr;
	for (UInt32 i = 0; i < node->m_children.end; i++) {
		if (NiGeometry* lens = FindScopeLens(node->m_children.data[i], depth + 1)) return lens;
	}
	return nullptr;
}

#ifdef NVR_DEV
// Dev build: what every shape or node named PRJ looks like, to see why a lens is or is not picked up.
static int LogScopeCandidates(NiAVObject* object, int depth, bool culled) {
	if (!object || depth > ScopeSearchDepth) return 0;
	culled = culled || (object->m_flags & 1);
	int found = 0;
	if (object->m_pcName && !_stricmp(object->m_pcName, "PRJ")) {
		const UInt8* property = object->IsGeometry() ? (const UInt8*)static_cast<NiGeometry*>(object)->GetProperty(NiProperty::PropertyType::kType_Shade) : nullptr;
		const UInt32* texture = property && property[0x1C] == 0x15 ? *(const UInt32* const*)(property + 0x60) : nullptr;
		Logger::Log("[ScopeLens]   PRJ: geometry %d, culled %d, shader type 0x%02X, texture vtable 0x%08X",
			object->IsGeometry() ? 1 : 0, culled ? 1 : 0, property ? property[0x1C] : 0, texture ? *texture : 0);
		found = 1;
	}
	if (NiNode* node = object->IsNiNode()) {
		for (UInt32 i = 0; i < node->m_children.end; i++) found += LogScopeCandidates(node->m_children.data[i], depth + 1, culled);
	}
	return found;
}

// Dev build: once a second while a custom viewmodel near plane is set, and once when it goes back to 0.
static void LogScopeState(float jgNear, float cameraNear, const D3DXVECTOR4& lens) {
	static DWORD last = 0;
	static bool aiming = false;
	if (!jgNear) {
		if (aiming) Logger::Log("[ScopeLens] custom viewmodel near plane off");
		aiming = false;
		return;
	}
	const DWORD now = GetTickCount();
	if (aiming && now - last < 1000) return;
	aiming = true;
	last = now;
	Logger::Log("[ScopeLens] near: JohnnyGuitar %.3f, camera %.3f; third person %d; circle %.3f %.3f radius %.3f aspect %.3f",
		jgNear, cameraNear, Player->isThirdPerson ? 1 : 0, lens.x, lens.y, lens.z, lens.w);
	if (lens.z == 0.0f && !LogScopeCandidates(Player->firstPersonNiNode, 0, false)) Logger::Log("[ScopeLens]   nothing named PRJ in the first person node");
}
#endif

// After the first person pass: take its camera's near plane, and the scope lens' circle on screen so shadows and AO skip it.
// Both only while a custom viewmodel near plane is set (B42 Optics: while aiming); otherwise nothing changes.
void CombineDepthEffect::OnFirstPersonRendered(NiCamera* camera) {
	UpdateScope(camera);
#ifdef NVR_DEV
	if (camera && johnnyguitar && JG_GetClipDist) {
		LogScopeState(JG_GetClipDist(), camera->Frustum.Near, Constants.ScopeLens);
		// DebugVar4 = 1: tint the lens circle (a negative aspect; the circle itself is unchanged)
		if (Constants.ScopeLens.z > 0.0f && TheSettingManager->GetSettingF("Main.Develop.Main", "DebugVar4") > 0.5f) Constants.ScopeLens.w = -Constants.ScopeLens.w;
	}
#endif
}

void CombineDepthEffect::UpdateScope(NiCamera* camera) {
	if (!camera || !johnnyguitar || !JG_GetClipDist || !JG_GetClipDist()) {
		viewModelNear = 0.0f;
		return;
	}

	viewModelNear = camera->Frustum.Near;
	Constants.viewNearZ = viewModelNear;
	TheRenderManager->DepthConstants.x = viewModelNear;

	if (Player->isThirdPerson) return;
	NiGeometry* lens = FindScopeLens(Player->firstPersonNiNode, 0);
	if (!lens) return;
	NiBound* bound = lens->GetWorldBound();
	if (!bound) return;

	const NiMatrix33& rot = camera->m_worldTransform.rot;
	const NiPoint3& pos = camera->m_worldTransform.pos;
	const float x = bound->Center.x - pos.x, y = bound->Center.y - pos.y, z = bound->Center.z - pos.z;
	const float forward = x * rot.data[0][0] + y * rot.data[1][0] + z * rot.data[2][0];
	const float up = x * rot.data[0][1] + y * rot.data[1][1] + z * rot.data[2][1];
	const float right = x * rot.data[0][2] + y * rot.data[1][2] + z * rot.data[2][2];
	const NiFrustum& frustum = camera->Frustum;
	const float width = frustum.Right - frustum.Left, height = frustum.Top - frustum.Bottom;
	if (forward <= viewModelNear || width <= 0.0f || height <= 0.0f) return;

	Constants.ScopeLens = D3DXVECTOR4((right / forward - frustum.Left) / width, (frustum.Top - up / forward) / height,
		bound->Radius / forward / height, width / height);
}

void CombineDepthEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_ScopeLens", &Constants.ScopeLens);
}

void CombineDepthEffect::RegisterTextures() {
	const D3DFORMAT format = TheSettingManager->SettingsMain.Main.SlimDepthBuffer ? D3DFMT_R32F : D3DFMT_G32R32F;
	TheTextureManager->InitTexture("TESR_DepthBuffer", &Textures.CombinedDepthTexture, &Textures.CombinedDepthSurface, TheRenderManager->width, TheRenderManager->height, format);
	TheTextureManager->RegisterTexture("TESR_DepthBufferPoint", (IDirect3DBaseTexture9**)&Textures.CombinedDepthTexture);
	Logger::Log("Depth buffer: %s.", format == D3DFMT_R32F ? "R32F (single channel)" : "G32R32F");
}