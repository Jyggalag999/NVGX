#include "RenderPass.h"
#include "ShadowBoneUpload.h"
#include "OptCounters.h"
#include <algorithm>
#include <cfloat>
#include <unordered_map>
#include <vector>


void RenderPass::RenderAccum() {
	if (GeometryList.empty()) return;

	// Could add setup of device/renderstate/current shaders here
	NiDX9RenderState* RenderState = TheRenderManager->renderState;
	RenderState->SetPixelShader(PixelShader->ShaderHandle, false);
	RenderState->SetVertexShader(VertexShader->ShaderHandle, false);

	// Render normal geometry
	while (!GeometryList.empty()) {
		NiGeometry* Geo = GeometryList.top();
		if (!Geo) { GeometryList.pop(); continue; }

		const bool thin = ThinOutline && ThinTexel > 0.0f && IsThinCaster(Geo);
		if (ThinDebug == 1 && ThinOutline && ThinTexel > 0.0f && !thin) { GeometryList.pop(); continue; }	// debug: thin casters only

		UpdateConstants(Geo);
		{
			OPT_FROM(FromRenderPass);
			PixelShader->SetCT();
			VertexShader->SetCT();
		}

		RenderGeometry(Geo);
		if (thin && ThinDebug != 3) DrawThinOutline(Geo);
		GeometryList.pop();
	}
}


// Thin-caster measure, once per mesh: split the triangles into connected pieces; for each piece, thickness =
// area / (pi * box diagonal), which is the diameter for a tube. Elongated pieces (box diagonal at least 8x the
// thickness) are kept with their triangles in an index buffer of our own, thinnest first, so only those pieces are
// outlined. Outlining the whole mesh drew every triangle edge of roads, roofs and rocks that hold one small thin piece
// into the shadow map, as extra lines on the ground. Wires are one long tube per piece; a pole sharing the mesh keeps
// its normal shadow.
namespace {
	struct ThinPiece { UInt32 start; UInt32 count; float thick; float length; };	// start/count in triangles of Info.ib
	struct ThinInfo {
		UInt16 verts; UInt16 tris; float thick; float length;	// thick < 0: no thin piece
		std::vector<ThinPiece> pieces;
		std::vector<UInt16> indices;							// triangle list of the thin pieces, in piece order
		IDirect3DIndexBuffer9* ib = nullptr;
	};
	std::unordered_map<NiGeometryData*, ThinInfo> sThinCache;

	void ReleaseThin(ThinInfo& Info) { if (Info.ib) { Info.ib->Release(); Info.ib = nullptr; } }

	constexpr UInt32 kVtblTriShapeData = 0x109DAC4;
	constexpr UInt32 kVtblTriStripsData = 0x109D8AC;
	constexpr UInt32 kMaxThinTris = 20000;

	UInt32 FindRoot(std::vector<UInt16>& parent, UInt32 v) {
		while (parent[v] != v) { parent[v] = parent[parent[v]]; v = parent[v]; }
		return v;
	}

	void MeasureThin(NiGeometryData* Data, ThinInfo& Info) {
		Info.thick = -1.0f;
		Info.length = 0.0f;
		const UInt32 vtbl = *(UInt32*)Data;
		const bool isShape = vtbl == kVtblTriShapeData;
		const bool isStrips = vtbl == kVtblTriStripsData;
		const UInt32 verts = Data->m_usVertices;
		const NiPoint3* pos = Data->m_pkVertex;
		if ((!isShape && !isStrips) || !pos || verts < 3 || (Data->m_ucCompressFlags & NiGeometryData::COMPRESS_POSITION)) return;
		if (Info.tris == 0 || Info.tris > kMaxThinTris) return;

		// Triangle list (NiTriBasedGeomData: triangles at 0x40; shape: list at 0x48; strips: count 0x44, lengths 0x48, lists 0x4C).
		std::vector<UInt16> tri;
		tri.reserve(Info.tris * 3);
		UInt8* raw = (UInt8*)Data;
		if (isShape) {
			const UInt16* list = *(UInt16**)(raw + 0x48);
			if (!list) return;
			tri.assign(list, list + Info.tris * 3);
		}
		else {
			const UInt16 strips = *(UInt16*)(raw + 0x44);
			const UInt16* lengths = *(UInt16**)(raw + 0x48);
			const UInt16* lists = *(UInt16**)(raw + 0x4C);
			if (!strips || !lengths || !lists) return;
			for (UInt32 s = 0; s < strips; s++) {
				const UInt16 len = lengths[s];
				for (UInt32 i = 2; i < len; i++) {
					const UInt16 a = lists[i - 2], b = lists[i - 1], c = lists[i];
					if (a == b || b == c || a == c) continue;
					tri.push_back(a); tri.push_back(b); tri.push_back(c);
				}
				lists += len;
			}
		}

		std::vector<UInt16> parent(verts);
		for (UInt32 v = 0; v < verts; v++) parent[v] = (UInt16)v;
		for (size_t t = 0; t + 2 < tri.size(); t += 3) {
			if (tri[t] >= verts || tri[t + 1] >= verts || tri[t + 2] >= verts) return;	// bad data: leave as not thin
			UInt32 r0 = FindRoot(parent, tri[t]);
			for (int k = 1; k < 3; k++) {
				UInt32 rk = FindRoot(parent, tri[t + k]);
				if (rk != r0) parent[rk] = (UInt16)r0;
			}
		}

		struct Piece { float area = 0.0f; std::vector<UInt32> tris; NiPoint3 mn = { FLT_MAX, FLT_MAX, FLT_MAX }; NiPoint3 mx = { -FLT_MAX, -FLT_MAX, -FLT_MAX }; };
		std::unordered_map<UInt32, Piece> pieces;
		for (size_t t = 0; t + 2 < tri.size(); t += 3) {
			Piece& p = pieces[FindRoot(parent, tri[t])];
			p.tris.push_back((UInt32)t);
			const NiPoint3& a = pos[tri[t]];
			const NiPoint3& b = pos[tri[t + 1]];
			const NiPoint3& c = pos[tri[t + 2]];
			const D3DXVECTOR3 e1(b.x - a.x, b.y - a.y, b.z - a.z), e2(c.x - a.x, c.y - a.y, c.z - a.z);
			D3DXVECTOR3 n;
			D3DXVec3Cross(&n, &e1, &e2);
			p.area += 0.5f * D3DXVec3Length(&n);
			for (const NiPoint3* q : { &a, &b, &c }) {
				p.mn.x = min(p.mn.x, q->x); p.mn.y = min(p.mn.y, q->y); p.mn.z = min(p.mn.z, q->z);
				p.mx.x = max(p.mx.x, q->x); p.mx.y = max(p.mx.y, q->y); p.mx.z = max(p.mx.z, q->z);
			}
		}

		struct Found { const Piece* p; float thick; float length; };
		std::vector<Found> found;
		for (auto& it : pieces) {
			const Piece& p = it.second;
			// Box diagonal: a wire running diagonally in its mesh is longer than any one box side.
			const D3DXVECTOR3 size(p.mx.x - p.mn.x, p.mx.y - p.mn.y, p.mx.z - p.mn.z);
			const float length = D3DXVec3Length(&size);
			if (length <= 0.0f || p.area <= 0.0f) continue;
			const float thick = p.area / (D3DX_PI * length);
			if (length < 8.0f * thick) continue;
			found.push_back({ &p, thick, length });
		}
		if (found.empty()) return;
		std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.thick < b.thick; });
		for (const Found& f : found) {
			Info.pieces.push_back({ (UInt32)(Info.indices.size() / 3), (UInt32)f.p->tris.size(), f.thick, f.length });
			for (UInt32 t : f.p->tris) { Info.indices.push_back(tri[t]); Info.indices.push_back(tri[t + 1]); Info.indices.push_back(tri[t + 2]); }
		}
		Info.thick = found.front().thick;
		Info.length = found.front().length;
	}

	// Pieces of this mesh thin enough to outline in the cascade being drawn (thinner than ThinTexels texels, at least
	// 4 texels long), as merged triangle ranges.
	bool ThinRanges(const ThinInfo& Info, float Scale, float MaxThick, float MinLength, std::vector<std::pair<UInt32, UInt32>>& Out) {
		Out.clear();
		for (const ThinPiece& p : Info.pieces) {
			if (p.thick * Scale >= MaxThick) break;	// sorted thinnest first
			if (p.length * Scale < MinLength) continue;
			if (!Out.empty() && Out.back().first + Out.back().second == p.start) Out.back().second += p.count;
			else Out.push_back({ p.start, p.count });
		}
		return !Out.empty();
	}

	std::vector<std::pair<UInt32, UInt32>> sThinDraw;	// ranges for the geometry just tested by IsThinCaster
	const ThinInfo* sThinDrawInfo = nullptr;
}


bool RenderPass::IsThinCaster(NiGeometry* Geo) {
	NiGeometryData* Data = Geo->geomData;
	if (!Data) return false;
	const UInt16 tris = *(UInt16*)((UInt8*)Data + 0x40);
	auto it = sThinCache.find(Data);
	if (it == sThinCache.end() || it->second.verts != Data->m_usVertices || it->second.tris != tris) {
		if (sThinCache.size() > 100000) {
			for (auto& c : sThinCache) ReleaseThin(c.second);
			sThinCache.clear();
		}
		if (it != sThinCache.end()) ReleaseThin(it->second);
		ThinInfo info;
		info.verts = Data->m_usVertices; info.tris = tris; info.thick = -1.0f; info.length = 0.0f;
		MeasureThin(Data, info);
		if (!info.indices.empty()) {
			const UINT bytes = (UINT)(info.indices.size() * sizeof(UInt16));
			void* dst = nullptr;
			if (SUCCEEDED(TheRenderManager->device->CreateIndexBuffer(bytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &info.ib, nullptr))) {
				if (SUCCEEDED(info.ib->Lock(0, bytes, &dst, 0))) { memcpy(dst, info.indices.data(), bytes); info.ib->Unlock(); }
				else ReleaseThin(info);
			}
			if (!info.ib) { info.thick = -1.0f; info.pieces.clear(); }
			info.indices.clear(); info.indices.shrink_to_fit();
		}
		it = sThinCache.insert_or_assign(Data, std::move(info)).first;
		const ThinInfo& info2 = it->second;
		static UInt32 logged = 0;
		if (info2.thick >= 0.0f && logged < 200) {
			logged++;
			Logger::Log("[Shadows] thin caster: %s (parent %s) thickness %.2f length %.0f scale %.2f pieces %u",
				Geo->m_pcName ? Geo->m_pcName : "?", Geo->m_parent && Geo->m_parent->m_pcName ? Geo->m_parent->m_pcName : "?",
				info2.thick, info2.length, Geo->m_worldTransform.scale, (UInt32)info2.pieces.size());
		}
	}
	const ThinInfo& info = it->second;
	if (info.thick < 0.0f || !info.ib) return false;
	if (!ThinRanges(info, Geo->m_worldTransform.scale, ThinTexels * ThinTexel, 4.0f * ThinTexel, sThinDraw)) return false;
	sThinDrawInfo = &info;
	return true;
}


// Redraws only the thin pieces of the geometry just drawn (ranges from IsThinCaster) as wireframe, with the mesh's own
// vertex streams: once in place, then shifted ThinWidth texels right and up in light space.
void RenderPass::DrawThinOutline(NiGeometry* Geo) {
	NiGeometryBufferData* GeoData = Geo->geomData->m_pkBuffData;
	if (!GeoData || !GeoData->VertCount || !sThinDrawInfo || !sThinDrawInfo->ib || sThinDraw.empty()) return;
	IDirect3DDevice9* Device = TheRenderManager->device;
	for (UInt32 i = 0; i < GeoData->StreamCount; i++) Device->SetStreamSource(i, GeoData->VBChip[i]->VB, 0, GeoData->VertexStride[i]);
	Device->SetIndices(sThinDrawInfo->ib);

	NiDX9RenderState* RenderState = TheRenderManager->renderState;
	RenderState->SetRenderState(D3DRS_FILLMODE, D3DFILL_WIREFRAME, RenderStateArgs);

	D3DXMATRIXA16& World = TheShaderManager->ShaderConst.ShadowWorld;
	const D3DXVECTOR3 base(World._41, World._42, World._43);
	const float step = ThinWidth * ThinTexel;
	const D3DXVECTOR3 shifts[3] = { D3DXVECTOR3(0.0f, 0.0f, 0.0f), ThinRight * step, ThinUp * step };
	const int copies = (step > 0.0f && ThinDebug != 2) ? 3 : 1;
	for (int i = 0; i < copies; i++) {
		if (i > 0) {
			World._41 = base.x + shifts[i].x;
			World._42 = base.y + shifts[i].y;
			World._43 = base.z + shifts[i].z;
			VertexShader->SetCT();
		}
		for (const auto& r : sThinDraw)
			Device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, GeoData->BaseVertexIndex, 0, GeoData->VertCount, r.first * 3, r.second);
	}
	World._41 = base.x; World._42 = base.y; World._43 = base.z;

	RenderState->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID, RenderStateArgs);
	ThinDraws++;
}


void RenderPass::RenderGeometry(NiGeometry* Geo) {
	NiGeometryData* ModelData = Geo->geomData;
	NiGeometryBufferData* GeoData = ModelData->m_pkBuffData;
	NiD3DShaderDeclaration* ShaderDeclaration = Geo->shader->ShaderDeclaration;

	// Set proper cull based on stencil property.
	NiProperty* pProp = Geo->GetProperty(NiProperty::PropertyType::kType_Stencil);

	NiDX9RenderState* RenderState = TheRenderManager->renderState;
	if (pProp) {
		NiStencilProperty* pStencilProp = static_cast<NiStencilProperty*>(pProp);
		RenderState->SetCullMode(pStencilProp->GetDrawMode());
	}
	else {
		RenderState->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW, RenderStateArgs);
	}

	TheRenderManager->PackGeometryBuffer(GeoData, ModelData, NULL, ShaderDeclaration);
	if (GeoData && GeoData->VertCount) DrawGeometryBuffer(Geo, GeoData);
}


// draws the geo data from the Geometry buffer
void RenderPass::DrawGeometryBuffer(NiGeometry* Geo, NiGeometryBufferData* GeoData) {
	int StartIndex = 0;
	int PrimitiveCount = 0;

	for (UInt32 i = 0; i < GeoData->StreamCount; i++) {
		TheRenderManager->device->SetStreamSource(i, GeoData->VBChip[i]->VB, 0, GeoData->VertexStride[i]);
	}

	if (GeoData->IB)
		TheRenderManager->device->SetIndices(GeoData->IB);
	if (GeoData->FVF)
		TheRenderManager->renderState->SetFVF(GeoData->FVF, false);
	else
		TheRenderManager->renderState->SetVertexDeclaration(GeoData->VertexDeclaration, false);

	uint16_t dirtyFlags = Geo->geomData->m_usDirtyFlags;
	NiTriStrips* pStrips = Geo->IsTriStrips();
	if (pStrips) {
		ThisStdCall(0xE74840, NiDX9Renderer::GetSingleton(), Geo);  // RenderTriStripsAlt
	}
	else {
		ThisStdCall(0xE745A0, NiDX9Renderer::GetSingleton(), Geo);  // RenderTriShapeAlt
	}
	// Add back the dirty flag that are reset with vanilla render functions.
	Geo->geomData->m_usDirtyFlags = dirtyFlags;
}

void RenderPass::DrawSkinnedGeometryBuffer(NiGeometry* Geo, NiGeometryBufferData* GeoData, NiSkinPartition::Partition* Partition) {
	int StartIndex = 0;
	int PrimitiveCount = 0;

	for (UInt32 i = 0; i < GeoData->StreamCount; i++) {
		TheRenderManager->device->SetStreamSource(i, GeoData->VBChip[i]->VB, 0, GeoData->VertexStride[i]);
	}

	if (GeoData->IB)
		TheRenderManager->device->SetIndices(GeoData->IB);

	if (GeoData->FVF)
		TheRenderManager->renderState->SetFVF(GeoData->FVF, false);
	else
		TheRenderManager->renderState->SetVertexDeclaration(GeoData->VertexDeclaration, false);

	ThisStdCall(0xE6D310, NiDX9Renderer::GetSingleton(), GeoData, Partition, nullptr);  // DrawSkinnedGeometry
}


ShadowRenderPass::ShadowRenderPass() {
	PixelShader = TheShadowManager->ShadowMapPixel;
	VertexShader = TheShadowManager->ShadowMapVertex;
	ThinOutline = true;
	RegisterConstants();
}


bool ShadowRenderPass::AccumObject(NiGeometry* Geo) {
	if (!Geo->geomData || !Geo->geomData->m_pkBuffData) return false; // discard objects without buffer data

	BSShaderProperty* ShaderProperty = (BSShaderProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Shade);
	if (!ShaderProperty || !ShaderProperty->IsLightingProperty()) return false;

	GeometryList.push(Geo);
	return true;
}


void ShadowRenderPass::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_ShadowWorldTransform", (D3DXVECTOR4*)&TheShaderManager->ShaderConst.ShadowWorld);
	//TheTextureManager->RegisterTexture("TESR_DiffuseMap", &Constants.DiffuseMap);
}


void ShadowRenderPass::UpdateConstants(NiGeometry* Geo) {
	ShadowsExteriorEffect::ShadowStruct* ShadowConstants = &TheShaderManager->Effects.ShadowsExteriors->Constants;
	ShadowConstants->Data.x = 0.0f; // Type of geo (0 normal, 1 actors (skinned), 2 speedtree leaves)
	ShadowConstants->Data.y = 0.0f; // Alpha Control
	TheRenderManager->CreateD3DMatrix(&TheShaderManager->ShaderConst.ShadowWorld, &Geo->m_worldTransform);
	if (LandDrop > 0.0f && LandSet.count(Geo)) TheShaderManager->ShaderConst.ShadowWorld._43 -= LandDrop;
}



AlphaShadowRenderPass::AlphaShadowRenderPass() {
	PixelShader = TheShadowManager->ShadowMapPixel;
	VertexShader = TheShadowManager->ShadowMapVertex;
	ThinOutline = true;
	RegisterConstants();
}


bool AlphaShadowRenderPass::AccumObject(NiGeometry* Geo) {
	if (!Geo->geomData || !Geo->geomData->m_pkBuffData) return false; // discard objects without buffer data

	BSShaderProperty* ShaderProperty = (BSShaderProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Shade);
	NiAlphaProperty* AProp = (NiAlphaProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Alpha);

	if (!ShaderProperty || !ShaderProperty->IsLightingProperty()) return false;
	if (!AProp) return false;
	if (!(AProp->flags & NiAlphaProperty::AlphaFlags::ALPHA_BLEND_MASK) && !(AProp->flags & NiAlphaProperty::AlphaFlags::TEST_ENABLE_MASK)) return false;

	GeometryList.push(Geo);
	return true;
}


void AlphaShadowRenderPass::RegisterConstants() {
}


void AlphaShadowRenderPass::UpdateConstants(NiGeometry* Geo) {
	ShadowsExteriorEffect::ShadowStruct* ShadowConstants = &TheShaderManager->Effects.ShadowsExteriors->Constants;
	ShadowConstants->Data.x = 0.0f; // Type of geo (0 normal, 1 actors (skinned), 2 speedtree leaves)
	ShadowConstants->Data.y = 0.0f; // Alpha Control
	TheRenderManager->CreateD3DMatrix(&TheShaderManager->ShaderConst.ShadowWorld, &Geo->m_worldTransform);

	BSShaderProperty* ShaderProperty = (BSShaderProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Shade);
	NiTexture* Texture = *((BSShaderPPLightingProperty*)ShaderProperty)->ppTextures[0];

	if (Texture && Texture->rendererData->dTexture) {

		ShadowConstants->Data.y = 1.0f; // Alpha Control
//			Constants.DiffuseMap = Texture->rendererData->dTexture;

		//// Set diffuse texture at register 0
		NiDX9RenderState* RenderState = TheRenderManager->renderState;
		RenderState->SetTexture(0, Texture->rendererData->dTexture);
		RenderState->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP, false);
		RenderState->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP, false);
		RenderState->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT, false);
		RenderState->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT, false);
		RenderState->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT, false);
	}
}


static NiShadeProperty::ShaderPropType ShadowPropType(NiGeometry* Geo) {
	BSShaderProperty* shade = (BSShaderProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Shade);
	return shade ? (NiShadeProperty::ShaderPropType)shade->m_eShaderType : (NiShadeProperty::ShaderPropType)0;
}


// The diffuse texture of a lit mesh with see-through parts (alpha test or blend), null for a solid one.
static IDirect3DBaseTexture9* SeeThroughTexture(NiGeometry* Geo) {
#ifdef NVR_DEV
	if (TheSettingManager->GetSettingF("Main.Develop.Main", "DebugVar3") == 7.0f) return nullptr;	// before/after shots
#endif
	const NiAlphaProperty* alpha = (NiAlphaProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Alpha);
	if (!alpha || !(alpha->flags & (NiAlphaProperty::AlphaFlags::ALPHA_BLEND_MASK | NiAlphaProperty::AlphaFlags::TEST_ENABLE_MASK))) return nullptr;
	const auto type = ShadowPropType(Geo);
	if (type != NiShadeProperty::kProp_PPLighting && type != NiShadeProperty::kProp_Hair && type != NiShadeProperty::kProp_Lighting30) return nullptr;
	BSShaderPPLightingProperty* shade = (BSShaderPPLightingProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Shade);
	NiTexture* texture = shade->ppTextures[0] ? *shade->ppTextures[0] : nullptr;
	return texture && texture->rendererData ? texture->rendererData->dTexture : nullptr;
}


SkinnedGeoShadowRenderPass::SkinnedGeoShadowRenderPass() {
	PixelShader = TheShadowManager->ShadowMapPixel;
	VertexShader = TheShadowManager->ShadowMapVertex;
	RegisterConstants();
}


bool SkinnedGeoShadowRenderPass::AccumObject(NiGeometry* Geo) {
	// check data for rigged geometry
	if (!Geo->skinInstance)
		return false;

	NiSkinInstance* skinInstance = Geo->skinInstance;
	if (skinInstance->IsKindOf<BSDismemberSkinInstance>() && !((BSDismemberSkinInstance*)skinInstance)->IsRenderable)
		return true;

	if (Geo->skinInstance->SkinPartition && Geo->skinInstance->SkinPartition->Partitions) {

		// only accum if valid data preset
		//if (Geo->skinInstance->SkinPartition->Partitions[0].BuffData)
		// glow and other unlit effects on a body are light, not matter (the static passes skip them too)
		if (ShadowPropType(Geo) != NiShadeProperty::kProp_NoLighting) GeometryList.push(Geo);

		// we return true in any case because we still found skinned geo either way
		return true;
	}

	// Skinned without a skin partition (CPU-skinned meshes such as some swaying wires). Falling through to the static pass
	// drew it in its bind pose: a second, still shadow next to the moving one. Skip it.
	static std::unordered_set<NiGeometryData*> logged;
	if (logged.size() < 200 && logged.insert(Geo->geomData).second)
		Logger::Log("[Shadows] skinned mesh without skin partition, no sun shadow: %s (parent %s)",
			Geo->m_pcName ? Geo->m_pcName : "?", Geo->m_parent && Geo->m_parent->m_pcName ? Geo->m_parent->m_pcName : "?");
	return true;
}


void SkinnedGeoShadowRenderPass::RegisterConstants() {
	//TheShaderManager->RegisterConstant("TESR_Bones", NULL);
}


void SkinnedGeoShadowRenderPass::UpdateConstants(NiGeometry* Geo) {
	// Render skinned geometry
	ShadowsExteriorEffect::ShadowStruct* Constants = &TheShaderManager->Effects.ShadowsExteriors->Constants;
	Constants->Data.x = 1.0f; // Type of geo (0 normal, 1 actors (skinned), 2 speedtree leaves)
	Constants->Data.y = 0.0f; // Alpha control
	TheRenderManager->CreateD3DMatrix(&TheShaderManager->ShaderConst.ShadowWorld, &Geo->m_worldTransform);

	// Wings, fur, hair and torn skin: only the parts that are there cast a shadow, not the whole flat mesh.
	if (IDirect3DBaseTexture9* texture = SeeThroughTexture(Geo)) {
		Constants->Data.y = 1.0f;
		NiDX9RenderState* RenderState = TheRenderManager->renderState;
		RenderState->SetTexture(0, texture);
		RenderState->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP, false);
		RenderState->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP, false);
		RenderState->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT, false);
		RenderState->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT, false);
		RenderState->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT, false);
	}
}


void SkinnedGeoShadowRenderPass::RenderGeometry(NiGeometry* Geo) {
	NiGeometryData* ModelData = Geo->geomData;
	NiGeometryBufferData* GeoData = ModelData->m_pkBuffData;
	NiSkinInstance* SkinInstance = Geo->skinInstance;
	NiD3DShaderDeclaration* ShaderDeclaration = Geo->shader->ShaderDeclaration;

	// Set proper cull based on stencil property.
	NiProperty* pProp = Geo->GetProperty(NiProperty::PropertyType::kType_Stencil);

	NiDX9RenderState* RenderState = TheRenderManager->renderState;
	if (pProp) {
		NiStencilProperty* pStencilProp = static_cast<NiStencilProperty*>(pProp);
		RenderState->SetCullMode(pStencilProp->GetDrawMode());
	}
	else {
		RenderState->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW, RenderStateArgs);
	}

	NiSkinPartition* SkinPartition = SkinInstance->SkinPartition;
	TheRenderManager->CalculateBoneMatrixes(SkinInstance, &Geo->m_worldTransform);
	
	if (SkinInstance->SkinToWorldWorldToSkin) 
		memcpy(&TheShaderManager->Effects.ShadowsExteriors->Constants.ShadowWorld, SkinInstance->SkinToWorldWorldToSkin, 0x40);

	DismemberPartition* pDismemberPartition = NULL;
	if (SkinInstance->IsKindOf<BSDismemberSkinInstance>())
		pDismemberPartition = ((BSDismemberSkinInstance*)SkinInstance)->partitions;

	for (UInt32 p = 0; p < SkinPartition->PartitionsCount; p++) {
		if (pDismemberPartition && !pDismemberPartition[p].Enabled)
			continue;

		NiSkinPartition::Partition* Partition = &SkinPartition->Partitions[p];
		if (!Partition)
			continue;

		GeoData = Partition->BuffData;
		if (GeoData) {
			UploadShadowBones(TheRenderManager->device, (const float*)SkinInstance->BoneMatrixes,
			                  Partition->pBones, Partition->Bones);

			//TheRenderManager->PackSkinnedGeometryBuffer(GeoData, ModelData, SkinInstance, Partition, ShaderDeclaration);
			DrawSkinnedGeometryBuffer(Geo, GeoData, Partition);
		}

		if (!pDismemberPartition)
			continue;

		for (UInt32 d = p + 1; d < SkinPartition->PartitionsCount; d++) {
			if (pDismemberPartition[p + 1].StartCap)
				break;

			++p;
			++Partition;
			if (pDismemberPartition[p].Enabled) {
				GeoData = Partition->BuffData;
				if (GeoData) {
					UploadShadowBones(TheRenderManager->device, (const float*)SkinInstance->BoneMatrixes,
					                  Partition->pBones, Partition->Bones);


					DrawSkinnedGeometryBuffer(Geo, GeoData, Partition);
				}
			}

		}
	}
}


SpeedTreeShadowRenderPass::SpeedTreeShadowRenderPass() {
	PixelShader = TheShadowManager->ShadowMapPixel;
	VertexShader = TheShadowManager->ShadowMapVertex;
	RegisterConstants();
}


void SpeedTreeShadowRenderPass::RegisterConstants() {
	//TheShaderManager->RegisterConstant("TESR_BillboardRight", Constants.BillboardRight);
	//TheShaderManager->RegisterConstant("TESR_BillboardUp", Constants.BillboardUp);
	//TheShaderManager->RegisterConstant("TESR_RockParams", (D3DXVECTOR4*)Pointers::ShaderParams::RockParams);
	//TheShaderManager->RegisterConstant("TESR_RustleParams", (D3DXVECTOR4*)Pointers::ShaderParams::RustleParams);
	//TheShaderManager->RegisterConstant("TESR_WindMatrices", (D3DXVECTOR4*)Pointers::ShaderParams::WindMatrixes);
	//TheShaderManager->RegisterConstant("TESR_LeafBase", Constants.LeafBase);
	//TheTextureManager->RegisterTexture("TESR_LeafDiffuseMap", &Constants.DiffuseMap);
}


bool SpeedTreeShadowRenderPass::AccumObject(NiGeometry* Geo) {

	NiShadeProperty* shaderProp = static_cast<NiShadeProperty*>(Geo->GetProperty(NiProperty::kType_Shade));
	if (shaderProp->m_eShaderType != NiShadeProperty::kProp_SpeedTreeLeaf) return false;

	GeometryList.push(Geo);
	return true;
}


void SpeedTreeShadowRenderPass::UpdateConstants(NiGeometry* Geo) {

	ShadowsExteriorEffect::ShadowStruct* ShadowConstants = &TheShaderManager->Effects.ShadowsExteriors->Constants;
	IDirect3DDevice9* Device = TheRenderManager->device;
	NiDX9RenderState* RenderState = TheRenderManager->renderState;

	ShadowConstants->Data.x = 2.0f; // Type of geo (0 normal, 1 actors (skinned), 2 speedtree leaves)
	ShadowConstants->Data.y = 0.0f; // Alpha control
	TheRenderManager->CreateD3DMatrix(&TheShaderManager->ShaderConst.ShadowWorld, &Geo->m_worldTransform);

	// Bind constant values for leaf transformation
	Device->SetVertexShaderConstantF(63, (float*)&TheShadowManager->BillboardRight, 1);
	Device->SetVertexShaderConstantF(64, (float*)&TheShadowManager->BillboardUp, 1);
	Device->SetVertexShaderConstantF(65, Pointers::ShaderParams::RockParams, 1);
	Device->SetVertexShaderConstantF(66, Pointers::ShaderParams::RustleParams, 1);
	Device->SetVertexShaderConstantF(67, Pointers::ShaderParams::WindMatrixes, 16);

	SpeedTreeLeafShaderProperty* STProp = (SpeedTreeLeafShaderProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Shade);
	BSTreeNode* Node = (BSTreeNode*)Geo->m_parent->m_parent;
	NiDX9SourceTextureData* Texture = (NiDX9SourceTextureData*)Node->TreeModel->LeavesTexture->rendererData;

	if (Texture) ShadowConstants->Data.y = 1.0f;

	// Bind constant values for leaf transformation
	Device->SetVertexShaderConstantF(83, STProp->leafData->leafBase, 48);
	
	// Set diffuse texture at register 0
	RenderState->SetTexture(0, Texture->dTexture);
	RenderState->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP, false);
	RenderState->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP, false);
	RenderState->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT, false);
	RenderState->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT, false);
	RenderState->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT, false);
}


TerrainLODPass::TerrainLODPass() {
	PixelShader = TheShadowManager->ShadowMapPixel;
	VertexShader = TheShadowManager->ShadowMapVertex;
	RegisterConstants();
}


bool TerrainLODPass::AccumObject(NiGeometry* Geo) {
	if (!Geo->geomData || !Geo->geomData->m_pkBuffData) return false; // discard objects without buffer data

	BSShaderProperty* ShaderProperty = (BSShaderProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Shade);
	if (!ShaderProperty || !ShaderProperty->IsLightingProperty()) return false;

	GeometryList.push(Geo);
	return true;
}


void TerrainLODPass::UpdateConstants(NiGeometry* Geo) {
	ShadowsExteriorEffect::ShadowStruct* ShadowConstants = &TheShaderManager->Effects.ShadowsExteriors->Constants;
	ShadowConstants->Data.x = 3.0f; // Type of geo (0 normal, 1 actors (skinned), 2 speedtree leaves, 3 terrain LOD)
	ShadowConstants->Data.y = 0.0f; // Alpha Control
	TheRenderManager->CreateD3DMatrix(&TheShaderManager->ShaderConst.ShadowWorld, &Geo->m_worldTransform);
	D3DXMatrixTranspose(&Constants.WorldTranspose, &TheShaderManager->ShaderConst.ShadowWorld);

	BSShaderPPLightingProperty* prop = (BSShaderPPLightingProperty*)Geo->GetProperty(NiProperty::PropertyType::kType_Shade);

	Constants.LODLandParams.x = prop->fMorphDistance;
	Constants.LODLandParams.y = *BSShaderManager::fLODLandDrop;

	Constants.HighDetailRange.x = BSShaderManager::kLoadedRange->x - BSShaderManager::kCameraPos->x;
	Constants.HighDetailRange.y = BSShaderManager::kLoadedRange->y - BSShaderManager::kCameraPos->y;
	Constants.HighDetailRange.z = BSShaderManager::kLoadedRange->z - 15;
	Constants.HighDetailRange.w = BSShaderManager::kLoadedRange->w - 15;

	IDirect3DDevice9* Device = TheRenderManager->device;
	Device->SetVertexShaderConstantF(140, (float*)&Constants.WorldTranspose, 4);
	Device->SetVertexShaderConstantF(144, (float*)&Constants.HighDetailRange, 1);
	Device->SetVertexShaderConstantF(145, (float*)&Constants.LODLandParams, 1);
}
