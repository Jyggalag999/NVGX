#pragma once
#include <unordered_set>

class RenderPass {
public:
	RenderPass() {};
	virtual ~RenderPass() {
		VertexShader = NULL;
		PixelShader = NULL;
	};

	ShaderRecordVertex* VertexShader;
	ShaderRecordPixel* PixelShader;

	std::stack<NiGeometry*>	GeometryList;
	virtual bool AccumObject(NiGeometry* Geo) { return true; };
	virtual void UpdateConstants(NiGeometry* Geo) {};
	virtual void RenderGeometry(NiGeometry* Geo);
	virtual void RegisterConstants() {};

	// Terrain Blending ShadowDrop: while a sun shadow map is built, land geometry is drawn LandDrop units lower (UpdateShadowWorld)
	static inline float LandDrop = 0.0f;
	static inline std::unordered_set<NiGeometry*> LandSet;

	// Thin casters (power-line wires): thinner than a texel they rasterize as dots. Passes with ThinOutline redraw them as
	// wireframe (lines never break up), plus copies shifted ThinWidth texels along the light-space axes, so the shadow
	// stays at least ~1-2 texels wide. ThinTexel is set only while a sun cascade is drawn (0 = off).
	bool ThinOutline = false;
	static inline float ThinTexel = 0.0f;	// world units per texel of the cascade being drawn
	static inline float ThinTexels = 0.0f;	// thin = thinner than this many texels
	static inline float ThinWidth = 0.0f;	// shift of the extra copies, in texels
	static inline D3DXVECTOR3 ThinRight = { 1.0f, 0.0f, 0.0f };
	static inline D3DXVECTOR3 ThinUp = { 0.0f, 1.0f, 0.0f };
	static inline int ThinDebug = 0;		// ShadowMaps.ThinCasterDebug: 1 thin casters only, 2 no shifted copies, 3 no outline
	static inline UInt32 ThinDraws = 0;		// thin casters outlined since last reset (profiler count)
	static bool IsThinCaster(NiGeometry* Geo);
	void DrawThinOutline(NiGeometry* Geo);

	void DrawGeometryBuffer(NiGeometry* Geo, NiGeometryBufferData* GeoData);
	void DrawSkinnedGeometryBuffer(NiGeometry* Geo, NiGeometryBufferData* GeoData, NiSkinPartition::Partition* Partition);
	void RenderAccum();
};


class ShadowRenderPass : public RenderPass {
public:
	ShadowRenderPass();

	struct ConstantsStruct {
	};
	ConstantsStruct Constants;

	bool AccumObject(NiGeometry* Geo);
	void RegisterConstants();
	void UpdateConstants(NiGeometry* Geo);
};

class AlphaShadowRenderPass : public RenderPass {
public:
	AlphaShadowRenderPass();

	struct ConstantsStruct {
		IDirect3DBaseTexture9* DiffuseMap;
	};
	ConstantsStruct Constants;

	bool AccumObject(NiGeometry* Geo);
	void RegisterConstants();
	void UpdateConstants(NiGeometry* Geo);
};


class SkinnedGeoShadowRenderPass : public RenderPass {
public:
	SkinnedGeoShadowRenderPass();

	struct ConstantsStruct {
		D3DXVECTOR4* BoneMatrices;
	};
	ConstantsStruct Constants;

	bool AccumObject(NiGeometry* Geo);
	void RegisterConstants();
	void UpdateConstants(NiGeometry* Geo);
	void RenderGeometry(NiGeometry* Geo);
};


class SpeedTreeShadowRenderPass : public RenderPass {
public:
	SpeedTreeShadowRenderPass();

	struct ConstantsStruct {
		D3DXVECTOR4* BillboardRight;
		D3DXVECTOR4* BillboardUp;
		D3DXVECTOR4* LeafBase;
		IDirect3DBaseTexture9* DiffuseMap;
	};
	ConstantsStruct Constants;

	bool AccumObject(NiGeometry* Geo);
	void RegisterConstants(); 
	void UpdateConstants(NiGeometry* Geo);
};


class TerrainLODPass : public RenderPass {
public:
	TerrainLODPass();

	struct ConstantsStruct {
		D3DXMATRIX	WorldTranspose;
		D3DXVECTOR4 LODLandParams;
		D3DXVECTOR4 HighDetailRange;
	};
	ConstantsStruct Constants;

	bool AccumObject(NiGeometry* Geo);
	void UpdateConstants(NiGeometry* Geo);
};