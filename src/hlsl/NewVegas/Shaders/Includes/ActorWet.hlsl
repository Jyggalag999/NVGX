// Rain wetness on actors ([Shaders.ActorWetness]; src/effects/ActorWetness.{h,cpp}). Compiled in only when it was on
// at start (ACTOR_WET). The wet material response (darker, smoother) follows Community Shaders' wetness; the drops
// are our own cell pattern in texture space, so they stay put on a moving body.
#ifndef ACTORWET_INCLUDED
#define ACTORWET_INCLUDED

#ifdef ACTOR_WET

#ifndef ACTOR_WET_REGISTER
	#define ACTOR_WET_REGISTER c220		// the skin shader (ps_2_a) sets c31
#endif

// x wetness 0-1 (0 for every draw that is not a wet actor), y how much it darkens, z drop cells per texture unit
// (0 no drops), w roughness of a wet surface.
float4 ActorWetDraw : register(ACTOR_WET_REGISTER);

float ActorWetHash(float2 p) {
	float3 p3 = frac(float3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return frac((p3.x + p3.y) * p3.z);
}

// xy: the surface's tilt from a drop here (texture space), z: 1 inside a drop. The tilt is for highlights only: water is
// clear, and diffuse light on a tilted drop made it a solid bump, so wet faces looked diseased.
float3 ActorWetDrop(float2 uv) {
	float2 g = uv * ActorWetDraw.z;
	float2 cell = floor(g);
	float h = ActorWetHash(cell);
	float2 offset = (frac(h * float2(57.3, 91.7)) - 0.5) * 0.4;
	float2 d = (frac(g) - 0.5 - offset) / (0.16 + 0.14 * h);
	float shown = step(ActorWetHash(cell + 29.3), ActorWetDraw.x * 0.45) * saturate(ActorWetDraw.z);	// z 0: no drops
	shown *= saturate(2.0 - 3.0 * fwidth(g.x + g.y));	// gone before a drop is smaller than a few pixels: no sparkle in the distance
	float cover = saturate(1.0 - dot(d, d)) * shown;
	return float3(d * cover, cover);
}

float ActorWetRoughness(float roughness, float drop) {
	float target = lerp(min(roughness, ActorWetDraw.w), min(roughness, 0.15), saturate(drop * 2.0));
	return lerp(roughness, target, ActorWetDraw.x);
}

// Bare skin: a thin film of water, smoother than wet cloth.
float ActorWetSkinRoughness(float roughness) {
	return lerp(roughness, min(roughness, 0.3), ActorWetDraw.x);
}

// The film of water mirrors the light around it: a little everywhere, a lot where the surface turns away from the eye.
// Rain mostly falls without sun, so without this there was nothing to make wet skin shine.
float3 ActorWetSheen(float3 ambient, float NdotV, float drop, float strength) {
	float edge = 1.0 - 0.5 * saturate(NdotV);
	edge *= edge;	// the fourth power in all: 0.04 facing the eye, 0.65 at the rim
	return ambient * (ActorWetDraw.x * strength * (0.65 * edge * edge + 0.15 * drop));
}

float3 ActorWetAlbedo(float3 albedo) {
	return albedo * (1.0 - ActorWetDraw.x * ActorWetDraw.y);
}

#endif
#endif
