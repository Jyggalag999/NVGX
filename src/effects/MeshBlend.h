#pragma once

/*
* Mesh edge blending: softens the seam where two meshes cut into each other, from depth and normals after lighting and
* before the fog. Off by default. Not under water, not with Compat.OriginalBehaviour. No hooks or engine writes.
*/
class MeshBlendEffect : public EffectRecord
{
public:
	MeshBlendEffect() : EffectRecord("MeshBlend") { needsPrefill = false; usesSourceBuffer = false; };

	struct ConstantsStruct {
		D3DXVECTOR4	Data;	// x radius, y strength, z cos(normal threshold), w max distance
		D3DXVECTOR4	Debug;	// x debug view
	};
	ConstantsStruct	Constants;

	void	UpdateConstants() {};
	void	RegisterConstants();
	void	RegisterTextures() {};
	void	UpdateSettings();
	bool	ShouldRender();
};
