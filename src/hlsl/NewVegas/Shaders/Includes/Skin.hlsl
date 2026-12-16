// Skin lighting for the game's SKIN pixel shaders (SkinTemplate.hlsl). Profile ps_2_a: the vertex shaders stay the
// game's (or LOD Flicker Fix's) vs_2_0, so only c0-c31 and no dynamic branching.
//
// Dual lobe GGX specular and the gaussian transmittance profile are ported from Community Shaders
// (features/Skin/Shaders/Skin/Skin.hlsli @ 5a75356, GPL-3.0 with exceptions); the profile itself is from
// J. Jimenez, D. Gutierrez, "Separable Subsurface Scattering". The point light response is the game's own.
//
// Vanilla light units: diffuse = lightColor * N.L (no divide by pi), so the specular is multiplied by pi to match,
// which removes the pi from the GGX distribution.

float4 TESR_SkinData : register(c28);		// x back light strength, y specular strength, z roughness scale, w rim strength
float4 TESR_SkinColor : register(c29);		// rgb how far light wraps past the shadow line, per channel
float4 TESR_SkinTransmit : register(c30);	// rgb colour of light coming through (profile at the set thickness, from the CPU)

static const float SKIN_F0 = 0.028;
#ifdef ACTOR_WET
static float skinWetDrop = 0.0;		// 1 inside a rain drop (set by the template before the lights)
static float3 skinWetTilt = 0.0;	// the drop's tilt, for the highlight only
#endif

float3 SkinExpand(float3 v) {
	return 2.0 * (v - 0.5);
}

// One roughness lobe: distribution only, the two share the visibility term.
float SkinLobe(float roughness, float NdotH) {
	float a = roughness * roughness;
	float a2 = max(a * a, 0.002);
	float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
	return a2 / (d * d);
}

// Specular reflection of one light, to be multiplied by the light's colour. gloss = normal map alpha.
float SkinSpecular(float3 N, float3 E, float3 L, float gloss) {
	float3 H = normalize(L + E);
#ifdef ACTOR_WET
	N = normalize(N + skinWetTilt);
#endif
	float NdotL = saturate(dot(N, L));
	float NdotV = saturate(dot(N, E)) + 1e-4;
	float NdotH = saturate(dot(N, H));
	float VdotH = saturate(dot(E, H));

	float rough = clamp(lerp(0.65, 0.4, gloss) * TESR_SkinData.z, 0.08, 1.0);
#ifdef ACTOR_WET
	rough = ActorWetRoughness(ActorWetSkinRoughness(rough), skinWetDrop);
#endif
	float D = lerp(SkinLobe(rough, NdotH), SkinLobe(rough * 0.6, NdotH), 0.35);

	float a = rough * rough * 0.74;	// the two lobes' average
	float vis = 0.5 / (NdotL * (NdotV * (1.0 - a) + a) + NdotV * (NdotL * (1.0 - a) + a) + 1e-4);

	float f = 1.0 - VdotH;
	float f2 = f * f;
	float F = SKIN_F0 + (1.0 - SKIN_F0) * f2 * f2 * f;

	float strength = gloss * TESR_SkinData.y;
#ifdef ACTOR_WET
	strength = max(strength, ActorWetDraw.x * 2.5);	// water shines whatever the skin's own settings are
#endif
	return min(D * vis * F * NdotL * strength, 1.0);
}

// The directional light: wrapped diffuse, rim and light coming through thin edges when looking toward the light.
float3 SkinSun(float3 N, float3 E, float3 L, float3 color) {
	float NdotL = dot(N, L);
	float edge = 1.0 - saturate(dot(N, E));
	float toward = saturate(dot(E, -L));

	float3 diffuse = saturate((NdotL + TESR_SkinColor.rgb) / (1.0 + TESR_SkinColor.rgb));
	float rim = edge * edge * toward * TESR_SkinData.w;
	float3 through = TESR_SkinTransmit.rgb * (saturate((0.3 - NdotL) / 1.3) * toward * edge * TESR_SkinData.x);

	return color * (diffuse + rim + through);
}

// A point light, as the game lights skin: wrapped red/tint scatter at the shadow line plus a rim from behind.
float3 SkinPoint(float3 N, float3 E, float3 L, float3 color, float3 tint) {
	float d = dot(N, L);
	float a = saturate(d);
	float b = saturate((d + 0.3) * 0.769230783);
	float sss = saturate(b * b * (3.0 - 2.0 * b) - a * a * (3.0 - 2.0 * a));

	float edge = 1.0 - saturate(dot(N, E));
	float rim = edge * edge * saturate(dot(E, -L));

	return color * a + lerp(color, tint, 0.5) * rim + sss * tint;
}
