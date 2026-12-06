#include "LampShadowSplit.h"
#include "ShadowFaceCull.h"
#include "GpuProfiler.h"
#include <unordered_map>

namespace LampShadowSplit {
namespace {

	constexpr int kMaxLayers = ShadowCubeMapsMax;
	constexpr uint16_t kConsistencyMask = 0xF000;	// NiGeometryData::m_usDirtyFlags, upper bits
	constexpr uint16_t kConsistencyStatic = 0x4000;
	constexpr int kMaxDemotions = 2;				// a caster that keeps stopping and starting stays "moving"

	struct Caster {
		NiGeometry*		geo;
		NiGeometryData*	data;
		NiTransform		last;
		UInt32			flags;
		UInt32			lastChange;		// frame of the last transform / flag / data change, 0 = never seen changing
		UInt8			demotions;
		UInt8			faceMask;		// cube faces it can reach
		UInt8			inStatic;		// faces of the static layer it is drawn into
		bool			dynamic;
		bool			lighting;
	};

	struct Layer {
		IDirect3DTexture9*	tex[6] = {};
		IDirect3DSurface9*	surf[6] = {};
		NiPointLight*		light = nullptr;
		TESObjectCELL*		cell = nullptr;
		NiPoint3			lampPos = {};
		UInt32				signature = 0;
		float				radius = 0.0f;		// radius the layer was drawn with
		float				lastLiveRadius = 0.0f;
		bool				radiusVaries = false;
		bool				valid[6] = {};
		UInt32				version[6] = {};	// bumped on every change of a static face
		UInt32				lastUsed = 0;
		UInt32				refreshFace = 0;
		std::vector<Caster>	casters;
	};

	struct Slot {				// what a lamp slot's live cube map holds
		Layer*	owner = nullptr;
		bool	matches[6] = {};	// the face is exactly the owner's static face
		UInt32	version[6] = {};
		float	radius[6] = {};
	};

	Layer*				Layers[kMaxLayers] = {};
	Slot				Slots[ShadowCubeMapsMax];
	UInt32				LayerSize = 0;
	UInt32				Frame = 1;
	int					RebuildBudget = 0;
	bool				Broken = false;
	bool				CapsChecked = false;
	ShaderRecordVertex*	CopyVertex = nullptr;
	ShaderRecordPixel*	CopyPixel = nullptr;

	// per frame counters (dev profiler)
	int CountSkipped, CountCopied, CountFull, CountRebuilt, CountPromoted, CountDemoted, CountDynamicDraws, CountStaticAvoided;

	const D3DXVECTOR3 FaceDirection[6] = {
		{ 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f, 1.0f } };
	const D3DXVECTOR3 FaceUp[6] = {
		{ 0.0f, 1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } };

	void Fail(const char* why) {
		Broken = true;
		Logger::Log("[LampShadowSplit] off for this session: %s", why);
	}

	void ReleaseLayer(Layer* layer) {
		if (!layer) return;
		for (int f = 0; f < 6; f++) {
			if (layer->surf[f]) layer->surf[f]->Release();
			if (layer->tex[f]) layer->tex[f]->Release();
		}
		for (Slot& s : Slots)
			if (s.owner == layer) s = Slot();
		delete layer;
	}

	bool CheckCaps() {
		if (CapsChecked) return !Broken;
		CapsChecked = true;
		IDirect3DDevice9* device = TheRenderManager->device;
		IDirect3D9* d3d = nullptr;
		D3DDEVICE_CREATION_PARAMETERS creation = {};
		D3DDISPLAYMODE mode = {};
		HRESULT ok = E_FAIL;
		if (SUCCEEDED(device->GetDirect3D(&d3d)) && d3d) {
			if (SUCCEEDED(device->GetCreationParameters(&creation)) && SUCCEEDED(d3d->GetAdapterDisplayMode(creation.AdapterOrdinal, &mode)))
				ok = d3d->CheckDeviceFormat(creation.AdapterOrdinal, creation.DeviceType, mode.Format,
					D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING, D3DRTYPE_TEXTURE, D3DFMT_R32F);
			d3d->Release();
		}
		if (FAILED(ok)) { Fail("the GPU cannot blend into R32F render targets"); return false; }

		CopyVertex = (ShaderRecordVertex*)ShaderRecord::LoadShader("ShadowCubeCopy.vso", "Shadows\\");
		CopyPixel = (ShaderRecordPixel*)ShaderRecord::LoadShader("ShadowCubeCopy.pso", "Shadows\\");
		if (CopyVertex) CopyVertex->ClearSamplers = false;
		if (CopyPixel) CopyPixel->ClearSamplers = false;
		return true;
	}

	Layer* CreateLayer() {
		Layer* layer = new Layer();
		for (int f = 0; f < 6; f++) {
			if (FAILED(TheRenderManager->device->CreateTexture(LayerSize, LayerSize, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, &layer->tex[f], NULL))
				|| FAILED(layer->tex[f]->GetSurfaceLevel(0, &layer->surf[f]))) {
				ReleaseLayer(layer);
				Fail("could not create the static shadow textures");
				return nullptr;
			}
		}
		return layer;
	}

	// The layer of this lamp: its own, a free one, or the least recently used.
	Layer* Acquire(NiPointLight* light, TESObjectCELL* cell, int poolSize) {
		int freeIndex = -1;
		Layer* oldest = nullptr;
		for (int i = 0; i < poolSize; i++) {
			Layer* layer = Layers[i];
			if (!layer) { if (freeIndex < 0) freeIndex = i; continue; }
			if (layer->light == light && layer->cell == cell) return layer;
			if (layer->lastUsed != Frame && (!oldest || layer->lastUsed < oldest->lastUsed)) oldest = layer;
		}
		Layer* layer = nullptr;
		if (freeIndex >= 0) {
			layer = CreateLayer();
			Layers[freeIndex] = layer;
		}
		else
			layer = oldest;
		if (!layer) return nullptr;
		layer->light = light;
		layer->cell = cell;
		layer->casters.clear();
		layer->radius = 0.0f;
		layer->lastLiveRadius = 0.0f;
		layer->radiusVaries = false;
		for (int f = 0; f < 6; f++) { layer->valid[f] = false; layer->version[f]++; }
		return layer;
	}

	void Invalidate(Layer* layer) {
		for (int f = 0; f < 6; f++) { layer->valid[f] = false; layer->version[f]++; }
		for (Caster& c : layer->casters) c.inStatic = 0;
	}

	UInt8 FaceMaskOf(NiGeometry* geo, bool lighting, const NiPoint3* lightPos) {
		if (!TheSettingManager->SettingsMain.Main.CubeMapFaceCulling || !lighting || geo->skinInstance) return 0x3F;
		NiBound* bound = geo->m_kWorldBound;
		if (!bound) return 0x3F;
		UInt8 mask = 0;
		for (int f = 0; f < 6; f++)
			if (ShadowSphereTouchesFace(bound->Center.x - lightPos->x, bound->Center.y - lightPos->y, bound->Center.z - lightPos->z, bound->Radius,
				FaceDirection[f].x, FaceDirection[f].y, FaceDirection[f].z))
				mask |= 1 << f;
		return mask;
	}

	// Walks the engine's caster list (same filters as the plain path), keeps each caster's history and decides whether it
	// is static or moving. Faces of the static layer that hold a caster which left or started moving are invalidated.
	void Classify(Layer* layer, ShadowSceneLight* light, const NiPoint3* lightPos, ShadowsExteriorEffect::InteriorsStruct* Settings, UInt32 stableFrames) {
		static std::vector<Caster> next;
		static std::vector<UInt8> taken;
		static std::unordered_map<NiGeometry*, UInt32> lookup;
		next.clear();
		std::vector<Caster>& prev = layer->casters;
		taken.assign(prev.size(), 0);
		lookup.clear();
		bool mapped = false;
		size_t cursor = 0;

		for (auto iter = light->kGeometryList.start; iter;) {
			NiGeometry* geo = iter->data;
			iter = iter->next;
			if (!geo || geo->m_flags & NiAVObject::APP_CULLED) continue;

			BSShaderProperty* shaderProp = static_cast<BSShaderProperty*>(geo->GetProperty(NiProperty::kType_Shade));
			NiMaterialProperty* matProp = static_cast<NiMaterialProperty*>(geo->GetProperty(NiProperty::kType_Material));
			if (!shaderProp) continue;
			if (shaderProp->GetFlag(BSSP_REFRACTION) || shaderProp->GetFlag(BSSP_FIRE_REFRACTION) || shaderProp->GetFlag(BSSP_DECAL) || shaderProp->GetFlag(BSSP_DYNAMIC_DECAL)) continue;
			bool isFirstPerson = shaderProp->m_usFlags.GetBit(NiShadeProperty::kFirstPerson);
			bool isThirdPerson = shaderProp->m_usFlags.GetBit(NiShadeProperty::kThirdPerson);
			if (matProp && matProp->fAlpha < 0.05f) continue;
			if (isFirstPerson) continue;
			if (!Player->isThirdPerson && !Settings->PlayerShadowFirstPerson && isThirdPerson) continue;
			if (Player->isThirdPerson && !Settings->PlayerShadowThirdPerson && isThirdPerson) continue;

			// previous record: same position in the list, else by pointer
			int old = -1;
			if (cursor < prev.size() && prev[cursor].geo == geo && !taken[cursor])
				old = (int)cursor;
			else {
				if (!mapped) {
					mapped = true;
					for (UInt32 i = 0; i < prev.size(); i++) lookup.emplace(prev[i].geo, i);
				}
				auto found = lookup.find(geo);
				if (found != lookup.end() && !taken[found->second]) old = (int)found->second;
			}

			NiGeometryData* data = geo->geomData;
			const bool skinned = geo->skinInstance != nullptr;
			// these never go into a static layer: bones, particles, speed tree leaves (turned to a direction) and
			// vertex data the engine marks as changeable
			const bool forced = skinned || geo->IsParticlesGeom() || !data || (data->m_usDirtyFlags & kConsistencyMask) != kConsistencyStatic;

			Caster c;
			if (old >= 0) {
				taken[old] = 1;
				cursor = old + 1;
				c = prev[old];
				const bool changed = c.data != data || c.flags != geo->m_flags || memcmp(&c.last, &geo->m_worldTransform, sizeof(NiTransform)) != 0;
				if (changed) {
					c.lastChange = Frame;
					c.last = geo->m_worldTransform;
					c.flags = geo->m_flags;
					c.data = data;
				}
				const bool moving = forced || c.demotions >= kMaxDemotions || (c.lastChange && Frame - c.lastChange < stableFrames);
				if (moving && !c.dynamic && !forced) { CountDemoted++; if (c.demotions < 0xFF) c.demotions++; }
				if (!moving && c.dynamic) CountPromoted++;
				if (changed || moving) c.faceMask = FaceMaskOf(geo, c.lighting, lightPos);
				c.dynamic = moving;
				// drawn into static faces it no longer belongs to: those faces are drawn again
				const UInt8 wanted = moving ? 0 : c.faceMask;
				const UInt8 stale = c.inStatic & ~wanted;
				if (stale || (changed && c.inStatic)) {
					const UInt8 dirty = changed ? c.inStatic : stale;
					for (int f = 0; f < 6; f++)
						if (dirty & (1 << f)) layer->valid[f] = false;
					c.inStatic &= ~dirty;
				}
			}
			else {
				c.geo = geo;
				c.data = data;
				c.last = geo->m_worldTransform;
				c.flags = geo->m_flags;
				c.lastChange = 0;
				c.demotions = 0;
				c.inStatic = 0;
				c.dynamic = forced;
				c.lighting = shaderProp->IsLightingProperty();
				c.faceMask = FaceMaskOf(geo, c.lighting, lightPos);
			}
			next.push_back(c);
		}

		// casters that left the list but are still in the static layer
		for (UInt32 i = 0; i < prev.size(); i++) {
			if (taken[i] || !prev[i].inStatic) continue;
			for (int f = 0; f < 6; f++)
				if (prev[i].inStatic & (1 << f)) layer->valid[f] = false;
		}
		prev.swap(next);
	}

	void Accumulate(ShadowManager* Manager, NiGeometry* geo, bool alphaEnabled) {
		if (Manager->skinnedGeoPass->AccumObject(geo)) {}
		else if (Manager->speedTreePass->AccumObject(geo)) {}
		else if (alphaEnabled && Manager->alphaPass->AccumObject(geo)) {}
		else Manager->geometryPass->AccumObject(geo);
	}

	// Draw with MIN blending and no depth test: order independent, keeps the nearest distance already in the target.
	void SetMinBlend(bool on) {
		NiDX9RenderState* RenderState = TheRenderManager->renderState;
		RenderState->SetRenderState(D3DRS_ZENABLE, on ? D3DZB_FALSE : D3DZB_TRUE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ZWRITEENABLE, on ? D3DZB_FALSE : D3DZB_TRUE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ALPHABLENDENABLE, on ? TRUE : FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_DESTBLEND, on ? D3DBLEND_ONE : D3DBLEND_ZERO, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_BLENDOP, on ? D3DBLENDOP_MIN : D3DBLENDOP_ADD, RenderStateArgs);
	}

	// static face -> live cube face, rescaled when the lamp radius is smaller than the one the layer was drawn with
	bool CopyFace(Layer* layer, int face, IDirect3DSurface9* target, float scale) {
		IDirect3DDevice9* Device = TheRenderManager->device;
		NiDX9RenderState* RenderState = TheRenderManager->renderState;
		if (scale == 1.0f)
			return SUCCEEDED(Device->StretchRect(layer->surf[face], NULL, target, NULL, D3DTEXF_POINT));

		Device->SetRenderTarget(0, target);
		RenderState->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ZWRITEENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE, RenderStateArgs);
		RenderState->SetVertexShader(CopyVertex->ShaderHandle, false);
		RenderState->SetPixelShader(CopyPixel->ShaderHandle, false);
		const float constant[4] = { scale, 0.0f, 0.0f, 0.0f };
		Device->SetPixelShaderConstantF(0, constant, 1);
		RenderState->SetTexture(0, layer->tex[face]);
		RenderState->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP, false);
		RenderState->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP, false);
		RenderState->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT, false);
		RenderState->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT, false);
		RenderState->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE, false);

		const float half = 0.5f / (float)LayerSize;
		struct Vertex { float x, y, z, u, v; };
		const Vertex quad[4] = {
			{ -1.0f,  1.0f, 0.5f, 0.0f + half, 0.0f + half },
			{  1.0f,  1.0f, 0.5f, 1.0f + half, 0.0f + half },
			{ -1.0f, -1.0f, 0.5f, 0.0f + half, 1.0f + half },
			{  1.0f, -1.0f, 0.5f, 1.0f + half, 1.0f + half } };
		RenderState->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1, false);
		Device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
		RenderState->SetTexture(0, NULL);
		RenderState->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ZWRITEENABLE, D3DZB_TRUE, RenderStateArgs);
		return true;
	}

	void SetRadius(ShadowsExteriorEffect* Shadows, const D3DXVECTOR3& eye, int face, float radius) {
		D3DXMATRIX view, proj;
		D3DXVECTOR3 at = eye + FaceDirection[face];
		D3DXMatrixPerspectiveFovRH(&proj, D3DXToRadian(90.0f), 1.0f, 0.1f, radius);
		D3DXMatrixLookAtRH(&view, &eye, &at, &FaceUp[face]);
		Shadows->Constants.ShadowViewProj = view * proj;
		Shadows->Constants.Data.z = radius;
		Shadows->Constants.ShadowCubeMapLightPosition.w = radius;
	}

}	// namespace

void BeginFrame() {
	Frame++;
	if (Frame == 0) Frame = 1;
	RebuildBudget = max(0, TheSettingManager->SettingsMain.Main.LampShadowSplitRebuildFaces);
#if defined(NVR_DEV)
	if (TheSettingManager->SettingsMain.Main.LampShadowSplit) {
		GpuProfiler::AddCount("Lamp split: faces skipped (live = static)", CountSkipped);
		GpuProfiler::AddCount("Lamp split: faces copied", CountCopied);
		GpuProfiler::AddCount("Lamp split: faces full (budget)", CountFull);
		GpuProfiler::AddCount("Lamp split: static faces rebuilt", CountRebuilt);
		GpuProfiler::AddCount("Lamp split: casters promoted", CountPromoted);
		GpuProfiler::AddCount("Lamp split: casters demoted", CountDemoted);
		GpuProfiler::AddCount("Lamp split: moving caster draws", CountDynamicDraws);
		GpuProfiler::AddCount("Lamp split: static caster draws avoided", CountStaticAvoided);
	}
#endif
	CountSkipped = CountCopied = CountFull = CountRebuilt = CountPromoted = CountDemoted = CountDynamicDraws = CountStaticAvoided = 0;
}

void SlotWritten(UInt32 LightIndex) {
	if (LightIndex < ShadowCubeMapsMax) Slots[LightIndex] = Slot();
}

void Release() {
	for (Layer*& layer : Layers) {
		ReleaseLayer(layer);
		layer = nullptr;
	}
	for (Slot& s : Slots) s = Slot();
	LayerSize = 0;
}

bool RenderLamp(ShadowManager* Manager, ShadowSceneLight** Lights, UInt32 LightIndex) {
	if (Broken || !TheSettingManager->SettingsMain.Main.LampShadowSplit) return false;
	ShadowSceneLight* light = Lights[LightIndex];
	if (!light || !light->kGeometryList.start || !CheckCaps()) return false;

	ShadowsExteriorEffect* Shadows = TheShaderManager->Effects.ShadowsExteriors;
	ShadowsExteriorEffect::InteriorsStruct* Settings = &Shadows->Settings.Interiors;
	IDirect3DDevice9* Device = TheRenderManager->device;
	NiDX9RenderState* RenderState = TheRenderManager->renderState;

	if (LayerSize != (UInt32)Settings->ShadowCubeMapSize) {
		Release();
		LayerSize = Settings->ShadowCubeMapSize;
	}
	int pool = TheSettingManager->SettingsMain.Main.LampShadowSplitPool;
	if (pool <= 0) pool = Settings->LightPoints;
	pool = min(max(pool, 1), kMaxLayers);

	NiPointLight* pNiLight = light->sourceLight;
	NiPoint3* LightPos = &pNiLight->m_worldTransform.pos;
	float Radius = pNiLight->Spec.r * Settings->LightRadiusMult;
	if (pNiLight->CanCarry) Radius = 256.0f;
	if (!(Radius > 0.0f)) return false;
	const D3DXVECTOR3 Eye(LightPos->x - TheRenderManager->CameraPosition.x, LightPos->y - TheRenderManager->CameraPosition.y, LightPos->z - TheRenderManager->CameraPosition.z);

	Layer* layer = Acquire(pNiLight, Player->parentCell, pool);
	if (!layer) return false;
	layer->lastUsed = Frame;

	// anything that changes what the static layer should hold
	UInt32 signature = (TheSettingManager->SettingsMain.Main.CubeMapFaceCulling ? 1 : 0) | (Settings->Forms.AlphaEnabled ? 2 : 0)
		| (Settings->PlayerShadowFirstPerson ? 4 : 0) | (Settings->PlayerShadowThirdPerson ? 8 : 0) | (Player->isThirdPerson ? 16 : 0)
		| ((UInt32)(Settings->LightRadiusMult * 1000.0f) << 8);
	if (signature != layer->signature || memcmp(&layer->lampPos, LightPos, sizeof(NiPoint3)) != 0) {
		Invalidate(layer);
		layer->casters.clear();
		layer->signature = signature;
		layer->lampPos = *LightPos;
		layer->radius = 0.0f;
	}
	if (layer->lastLiveRadius != 0.0f && layer->lastLiveRadius != Radius) layer->radiusVaries = true;
	layer->lastLiveRadius = Radius;
	const bool canRescale = CopyVertex && CopyPixel;
	if (Radius > layer->radius || (!canRescale && Radius != layer->radius)) {
		Invalidate(layer);
		// flickering lamps get some headroom so the next bigger radius does not redraw the layer
		layer->radius = (layer->radiusVaries && canRescale) ? Radius * 1.25f : Radius;
	}

	Classify(layer, light, LightPos, Settings, (UInt32)max(1, TheSettingManager->SettingsMain.Main.LampShadowSplitStableFrames));

	// safety net for changes the test cannot see: redraw one static face now and then
	const int refresh = TheSettingManager->SettingsMain.Main.LampShadowSplitRefreshFrames;
	if (refresh > 0 && (Frame + LightIndex * 7) % (UInt32)max(1, refresh / 6) == 0) {
		const int face = layer->refreshFace++ % 6;
		layer->valid[face] = false;
		for (Caster& c : layer->casters) c.inStatic &= ~(1 << face);
	}

	Shadows->Constants.ShadowCubeMapLightPosition.x = Eye.x;
	Shadows->Constants.ShadowCubeMapLightPosition.y = Eye.y;
	Shadows->Constants.ShadowCubeMapLightPosition.z = Eye.z;
	const float readRadius = max(Radius, Shadows->Constants.ShadowLightPosition[LightIndex].w);

	RenderState->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE, RenderStateArgs);
	RenderState->SetRenderState(D3DRS_ZWRITEENABLE, D3DZB_TRUE, RenderStateArgs);
	RenderState->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE, RenderStateArgs);
	RenderState->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE, RenderStateArgs);
	RenderState->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE, RenderStateArgs);
	RenderState->SetRenderState(D3DRS_ALPHAREF, 0, RenderStateArgs);
	RenderState->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS, RenderStateArgs);

	Slot& slot = Slots[LightIndex];
	if (slot.owner != layer) {
		slot = Slot();
		slot.owner = layer;
	}
	DWORD srcBlend = D3DBLEND_ONE, destBlend = D3DBLEND_ZERO, blendOp = D3DBLENDOP_ADD;
	Device->GetRenderState(D3DRS_SRCBLEND, &srcBlend);
	Device->GetRenderState(D3DRS_DESTBLEND, &destBlend);
	Device->GetRenderState(D3DRS_BLENDOP, &blendOp);
	const bool alphaEnabled = Settings->Forms.AlphaEnabled;
	const D3DXCOLOR white(1.0f, 1.0f, 1.0f, 1.0f);

	for (int Face = 0; Face < 6; Face++) {
		const D3DXVECTOR3& direction = FaceDirection[Face];
		// a face no on-screen pixel can read is left alone; the static layer does not depend on the camera
		if (Manager->CubeFaceWedge.Valid && !ShadowCubeFaceMayBeRead(Manager->CubeFaceWedge, LightPos->x, LightPos->y, LightPos->z, readRadius,
			direction.x, direction.y, direction.z, 2.0f + readRadius * 0.001f)) {
			Manager->CubeFacesSkipped++;
			continue;
		}
		const UInt8 bit = 1 << Face;
		IDirect3DSurface9* live = Shadows->Textures.ShadowCubeMapSurface[LightIndex][Face];

		if (!layer->valid[Face]) {
			for (Caster& c : layer->casters) c.inStatic &= ~bit;
			if (RebuildBudget <= 0) {
				// over this frame's budget: the usual path, everything straight into the live face
				for (Caster& c : layer->casters)
					if (c.faceMask & bit) Accumulate(Manager, c.geo, alphaEnabled);
				SetRadius(Shadows, Eye, Face, Radius);
				Device->SetRenderTarget(0, live);
				Device->SetDepthStencilSurface(Shadows->Textures.ShadowCubeMapDepthSurface);
				Device->SetViewport(&Manager->ShadowCubeMapViewPort);
				Device->Clear(0L, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, white, 1.0f, 0L);
				Manager->RenderAccums();
				slot.matches[Face] = false;
				CountFull++;
				continue;
			}
			RebuildBudget--;
			for (Caster& c : layer->casters)
				if (!c.dynamic && (c.faceMask & bit)) { Accumulate(Manager, c.geo, alphaEnabled); c.inStatic |= bit; }
			SetRadius(Shadows, Eye, Face, layer->radius);
			Device->SetRenderTarget(0, layer->surf[Face]);
			Device->SetDepthStencilSurface(Shadows->Textures.ShadowCubeMapDepthSurface);
			Device->SetViewport(&Manager->ShadowCubeMapViewPort);
			Device->Clear(0L, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, white, 1.0f, 0L);
			Manager->RenderAccums();
			layer->valid[Face] = true;
			layer->version[Face]++;
			CountRebuilt++;
		}
		else {
			// casters that became static since the face was drawn are added on top
			int added = 0;
			for (Caster& c : layer->casters)
				if (!c.dynamic && (c.faceMask & bit) && !(c.inStatic & bit)) { Accumulate(Manager, c.geo, alphaEnabled); c.inStatic |= bit; added++; }
				else if (!c.dynamic && (c.faceMask & bit)) CountStaticAvoided++;
			if (added) {
				SetRadius(Shadows, Eye, Face, layer->radius);
				Device->SetRenderTarget(0, layer->surf[Face]);
				Device->SetDepthStencilSurface(Shadows->Textures.ShadowCubeMapDepthSurface);
				Device->SetViewport(&Manager->ShadowCubeMapViewPort);
				SetMinBlend(true);
				Manager->RenderAccums();
				SetMinBlend(false);
				layer->version[Face]++;
			}
		}

		int moving = 0;
		for (Caster& c : layer->casters)
			if (c.dynamic && (c.faceMask & bit)) moving++;

		if (!moving && slot.matches[Face] && slot.version[Face] == layer->version[Face] && slot.radius[Face] == Radius) {
			CountSkipped++;
			continue;
		}

		CopyFace(layer, Face, live, layer->radius == Radius ? 1.0f : layer->radius / Radius);
		CountCopied++;
		if (moving) {
			for (Caster& c : layer->casters)
				if (c.dynamic && (c.faceMask & bit)) Accumulate(Manager, c.geo, alphaEnabled);
			SetRadius(Shadows, Eye, Face, Radius);
			Device->SetRenderTarget(0, live);
			Device->SetDepthStencilSurface(Shadows->Textures.ShadowCubeMapDepthSurface);
			Device->SetViewport(&Manager->ShadowCubeMapViewPort);
			SetMinBlend(true);
			Manager->RenderAccums();
			SetMinBlend(false);
			CountDynamicDraws += moving;
		}
		slot.matches[Face] = !moving;
		slot.version[Face] = layer->version[Face];
		slot.radius[Face] = Radius;
	}

	RenderState->SetRenderState(D3DRS_SRCBLEND, srcBlend, RenderStateArgs);
	RenderState->SetRenderState(D3DRS_DESTBLEND, destBlend, RenderStateArgs);
	RenderState->SetRenderState(D3DRS_BLENDOP, blendOp, RenderStateArgs);
	// leave the lamp's constants as the plain path does
	Shadows->Constants.Data.z = Radius;
	Shadows->Constants.ShadowCubeMapLightPosition.w = Radius;
	return true;
}

}	// namespace LampShadowSplit
