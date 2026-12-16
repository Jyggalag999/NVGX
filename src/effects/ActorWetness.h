#pragma once

#include <unordered_map>

// Rain wetness on people and creatures ([Shaders.ActorWetness]). Each actor near the player keeps a wetness value
// (rises in rain outdoors, falls over DryTime); every draw of that actor gets it as a pixel constant, everything else
// gets zero. The object shaders read c220, the skin shader (ps_2_a) c31. Drawn by Includes/ActorWet.hlsl, compiled in
// only when switched on at start (ShaderRecord.cpp, ACTOR_WET). No engine write; the per-object upload runs from the
// RenderPassImmediately detours the renderer hooks already install for culling and material rules.
class ActorWetnessShaders : public ShaderCollection
{
public:
	ActorWetnessShaders() : ShaderCollection("ActorWetness") {};

	struct ActorWetnessSettingsStruct {
		float	Amount = 1.0f;
		float	DryTime = 120.0f;
		float	Darkening = 0.0f;
		bool	Droplets = true;
		float	DropletSize = 0.008f;
	};
	ActorWetnessSettingsStruct	Settings;

	void	UpdateConstants();
	void	UpdateSettings();

	static bool	CompiledIn();	// [Shaders.ActorWetness.Status] Enabled at start: the shaders carry the code

	// before a draw (per object) and after a shader/pass change: the actor of this geometry decides the constant
	void	ForObject(IDirect3DDevice9* Device, NiGeometry* Geometry);
	void	OnBind(IDirect3DDevice9* Device, const char* PixelShader, NiGeometry* Geometry);

private:
	struct ActorState { float wet; UInt32 walk; };

	std::unordered_map<UInt32, ActorState>	actors;		// by reference id
	std::unordered_map<const NiAVObject*, float>	roots;	// scene nodes of the wet actors, rebuilt each walk
	float	look[4] = {};		// y darkening, z droplet cells per texture unit, w wet roughness
	float	sent[4] = {};		// last value written to c220
	float	sinceWalk = 0.0f;
	UInt32	walk = 0;
	bool	skinBound = false;
	bool	sentValid = false;
	double	lastFrameTime = -1.0;
	float	lastHour = -1.0f;
	GameTimeJump	timeJump;

	void	Walk(float dt);
	void	Watch(TESObjectREFR* ref, float dt);
	float	WetnessOf(const NiAVObject* object) const;
};
