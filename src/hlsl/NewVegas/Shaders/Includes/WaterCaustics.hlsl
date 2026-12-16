// Caustics on shallow beds, seen from above the water. Included by the large water surface shaders after Water.hlsl.
// The pattern is the one Effects/Underwater.fx.hlsl draws under water (same texture, size and speed), so the two match.
// The surface pass has no scene depth, only the game's water depth map (0 at the shore, towards 1 in deep water) in
// units we don't know, so the bed is assumed to lie CausticDepthRange game units down at 1.

sampler2D TESR_CausticsSampler : register(s8) < string ResourceName = "Water\caust_001.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };

static const float CausticDepthRange = 160;

// How much of the caustic light (already dimmed by depth and murk like the rest of the bed) reaches the eye: none of
// the share the surface reflects (the same figure as getFresnel), less where that reflection is much brighter than the bed
// (clouds), so the lines never wash it out, and little at grazing angles.
float getCausticShare(float3 surfaceNormal, float3 eyeDirection, float3 reflection, float reflectivity, float3 bed, float depth01) {
    float brighter = saturate(luma(reflection) - luma(bed));
    float reflected = saturate((pow(saturate(1 - dot(eyeDirection, surfaceNormal)), 5) * 0.8 + 0.2 * brighter) * reflectivity);
    reflected *= smoothstep(0, 0.2, depth01);
    return (1 - reflected) * (1 - saturate((brighter - 0.15) * 2.5)) * smoothstep(0.08, 0.35, eyeDirection.z);
}

// world: surface point; dx, dy: its screen derivatives; eyeDirection: surface to eye; sun: how much sun there is (0..1)
// Returns the factor to multiply the light from the bed with.
float getSurfaceCaustics(float2 world, float2 dx, float2 dy, float3 eyeDirection, float depth01, float waveSpeed, float3 sunDirection, float sun) {
    float result = 1;
    float amount = TESR_WaterSwell.z * sun * smoothstep(0.05, 0.35, sunDirection.z)
        * smoothstep(0.0, 0.03, depth01) * (1 - smoothstep(0.2, 0.7, depth01));    // not on the waterline, not in deep water

    [branch] if (amount > 0) {
        float bed = depth01 * CausticDepthRange;
        float3 ray = refract(-eyeDirection, float3(0, 0, 1), 0.75);     // the view ray, bent into the water
        float2 pos = world + ray.xy / max(-ray.z, 0.3) * bed;          // where it meets the bed
        pos += sunDirection.xy / max(sunDirection.z, 0.25) * bed * 0.75;  // back up towards the sun

        float speed = TESR_GameTime.x * 0.01 * waveSpeed;
        float scale = 0.002;
        float layer1 = tex2Dgrad(TESR_CausticsSampler, pos * scale + speed * normalize(float2(-1.2, -2.5)), dx * scale, dy * scale).r;
        float layer2 = tex2Dgrad(TESR_CausticsSampler, pos * scale * 1.2 + speed * normalize(float2(0.5, 2)), dx * scale * 1.2, dy * scale * 1.2).r;
        result += pows(min(layer1, layer2), 1.3) * 4 * amount;
    }
    return result;
}
