// The night skies (aurora, fantasy sky) in the water: those are drawn after the water, so the engine's reflection map does
// not have them. They are also drawn onto a small dome (Effects/AuroraEffect::RenderDome), read here along the wave's
// reflected ray. Mapping: Effects/Includes/SkyNoise.hlsl SkyDomeDir.

float4 TESR_SkyDomeData : register(c80); // x: 1 = the dome holds tonight's sky, y: how far a bright reflection (clouds) hides it
sampler2D TESR_SkyDome : register(s7) = sampler_state { ADDRESSU = WRAP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };

float4 addSkyDome(float4 reflection, float3 normal, float3 eyeDirection) {
    [branch] if (TESR_SkyDomeData.x > 0.0f) {
        float3 r = normalize(2.0f * dot(normal, eyeDirection) * normal - eyeDirection);
        float2 uv = float2(atan2(r.y, r.x) * 0.15915494f + 0.5f, sqrt(saturate(r.z)));
        float4 sky = tex2Dlod(TESR_SkyDome, float4(uv, 0.0f, 0.0f));
        // low rays mostly meet the hills the engine reflects; the stock clouds and lamps (bright) stay in front
        float shown = smoothstep(0.02f, 0.16f, r.z)
            * (1.0f - TESR_SkyDomeData.y * smoothstep(0.02f, 0.12f, dot(reflection.rgb, float3(0.2126f, 0.7152f, 0.0722f))));
        reflection.rgb = reflection.rgb * (1.0f - sky.a * shown) + sky.rgb * shown;
    }
    return reflection;
}
