#pragma once

// Sunlight through grass ([Shaders.GrassLighting]): replacements for the game's grass pixel shaders (GrassTemplate.hlsl).
// No grass vertex shader is replaced (LOD Flicker Fix ships its own). Off loads no replacement.
class GrassLightingShaders : public ShaderCollection
{
public:
	GrassLightingShaders() : ShaderCollection("GrassLighting") {};

	std::map<std::string_view, ShaderTemplate> Templates() {
		return std::map<std::string_view, ShaderTemplate>{
			{ "GRASS2000.pso", ShaderTemplate{ "GrassTemplate", {} } },
			{ "GRASS2000TMS.pso", ShaderTemplate{ "GrassTemplate", {{"TMS", ""}} } },
			{ "GRASS2001.pso", ShaderTemplate{ "GrassTemplate", {{"POINTLIGHT", ""}} } },
			{ "GRASS2001TMS.pso", ShaderTemplate{ "GrassTemplate", {{"POINTLIGHT", ""}, {"TMS", ""}} } },
			{ "GRASS2002.pso", ShaderTemplate{ "GrassTemplate", {{"SHADOW", ""}} } },
			{ "GRASS2002TMS.pso", ShaderTemplate{ "GrassTemplate", {{"SHADOW", ""}, {"TMS", ""}} } },
			{ "GRASS2003.pso", ShaderTemplate{ "GrassTemplate", {{"SHADOW", ""}, {"POINTLIGHT", ""}} } },
			{ "GRASS2003TMS.pso", ShaderTemplate{ "GrassTemplate", {{"SHADOW", ""}, {"POINTLIGHT", ""}, {"TMS", ""}} } },
			{ "GRASS23x000.pso", ShaderTemplate{ "GrassTemplate", {{"SM3", ""}} } },
			{ "GRASS23x000TMS.pso", ShaderTemplate{ "GrassTemplate", {{"SM3", ""}, {"TMS", ""}} } },
			{ "GRASS23x001.pso", ShaderTemplate{ "GrassTemplate", {{"SM3", ""}, {"POINTLIGHT", ""}} } },
			{ "GRASS23x001TMS.pso", ShaderTemplate{ "GrassTemplate", {{"SM3", ""}, {"POINTLIGHT", ""}, {"TMS", ""}} } },
			{ "GRASS23x002.pso", ShaderTemplate{ "GrassTemplate", {{"SM3", ""}, {"SHADOW", ""}} } },
			{ "GRASS23x002TMS.pso", ShaderTemplate{ "GrassTemplate", {{"SM3", ""}, {"SHADOW", ""}, {"TMS", ""}} } },
			{ "GRASS23x003.pso", ShaderTemplate{ "GrassTemplate", {{"SM3", ""}, {"SHADOW", ""}, {"POINTLIGHT", ""}} } },
			{ "GRASS23x003TMS.pso", ShaderTemplate{ "GrassTemplate", {{"SM3", ""}, {"SHADOW", ""}, {"POINTLIGHT", ""}, {"TMS", ""}} } },
		};
	};

	D3DXVECTOR4	Light;	// x translucency, y balance, z canopy occlusion (TESR_GrassLight)

	D3DXVECTOR4	Foliage;	// TESR_GrassFoliage (Includes/Foliage.hlsl)

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
};
