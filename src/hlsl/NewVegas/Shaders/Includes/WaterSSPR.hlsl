// Screen-space water reflections (Shaders.Water.ScreenReflections, Mode 1; restart to apply). Compiled in only with SSPR_MODE.
// The game's second render of the world for the water is skipped (Render.cpp, WaterWorldSceneSkip). Each water pixel marches
// its reflected ray against the depth the frame already has and reads the colour where it lands; a ray that leaves the screen
// or meets the sky takes the sky's colour (as WetWorld's puddles do) with the clouds of the HorizonClouds sky map in front.
// Needs before the include: the water shader's helpers (linearize), TESR_SunDirection, TESR_SunAmount, TESR_HorizonColor, SunColor,
// and SSPR_SCENE(uv): the scene before the water, as a float4 sample at uv.
// Explicit registers c110-c124: unassigned ones land in c0/c6/c7, which the game fills with its own water constants (white water).
// TESR_WaterSSPR: x 1 = on this frame (0 = the game's reflection map is read as before), y steps, z thickness, w farthest hit.
// TESR_WaterSSPR2: x edge fade (share of the screen), y cloud strength.

#ifdef SSPR_MODE

float4x4 TESR_ProjectionTransform : register(c114);
float4x4 TESR_ViewTransform : register(c110);
float4 TESR_CameraData : register(c118);
float4 TESR_SkyColor : register(c119);
float4 TESR_SkyLowColor : register(c120);
float4 TESR_SkyData : register(c121);
float4 TESR_HZDState : register(c122);
float4 TESR_WaterSSPR : register(c123);
float4 TESR_WaterSSPR2 : register(c124);
sampler2D TESR_DepthBufferWorld : register(s10) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_HZDSkyMap : register(s12) = sampler_state { ADDRESSU = WRAP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };

// view-space depth of the world at uv (the INTZ depth is reversed: 0 = far plane, as in CombineDepth.fx)
float ssprViewZ(float2 uv) {
    float d = tex2Dlod(TESR_DepthBufferWorld, float4(uv, 0, 0)).x;
    return TESR_CameraData.x * TESR_CameraData.y / (TESR_CameraData.x + d * (TESR_CameraData.y - TESR_CameraData.x));
}

float2 ssprProject(float3 viewPos) {
    float4 p = mul(float4(viewPos, 1.0), TESR_ProjectionTransform);
    p.xy /= p.w;
    return float2(p.x * 0.5 + 0.5, 0.5 - 0.5 * p.y);
}

// the same map as HorizonClouds' SkyMapUV: what its SkyMap pass wrote is read here
float2 ssprSkyMapUV(float3 dir) {
    float e = saturate((dir.z + 0.05) / 1.05);
    return float2(atan2(dir.y, dir.x) * 0.15915494 + 0.5, sqrt(e));
}

// the sky along dir, linear: the weather's sky colours (WetWorld's recipe) with the clouds over them
float3 ssprSky(float3 dir) {
    float up = saturate(dir.z);
    float sunHeight = saturate(dot(TESR_SunDirection.xyz, float3(0, 0, 1)));
    float sunInfluence = pows(saturate(dot(dir, TESR_SunDirection.xyz) * 0.5 + 0.5), 1.0 / max(TESR_SkyData.y, 0.001));
    float dayTime = smoothstep(0, 0.5, TESR_SunAmount.x);
    float verticality = up, atmosphere = 1 - up;
    float3 color = lerp(linearize(TESR_SkyLowColor.rgb), linearize(TESR_SkyColor.rgb), verticality);
    color = lerp(color, linearize(TESR_HorizonColor.rgb), saturate(atmosphere * (0.5 + sunInfluence * 0.5)));
    color += lerp(0.0, SunColor.rgb * sunInfluence * (1.0 - sunHeight) * (((1.0 - verticality) + atmosphere) / 2) * TESR_SkyData.z, dayTime);
    float4 clouds = tex2Dlod(TESR_HZDSkyMap, float4(ssprSkyMapUV(dir), 0, 0));
    float transmittance = lerp(1.0, saturate(clouds.a), saturate(TESR_WaterSSPR2.y));
    return color * transmittance + clouds.rgb * TESR_HZDState.w * saturate(TESR_WaterSSPR2.y);
}

// Reflection of one water pixel, linear. toPixel: from the eye to the water pixel (the shader's -eyeVector); normal: the wave normal.
float4 getScreenReflection(float3 toPixel, float3 normal, float3 eyeDirection) {
    float3 dir = reflect(-eyeDirection, normal);
    dir.z = max(dir.z, 0.02);                       // a wave never throws the ray under the water
    dir = normalize(dir);
    float3 sky = ssprSky(dir);

    float3 viewPos = mul(float4(toPixel, 0.0), TESR_ViewTransform).xyz;
    float3 rayDir = mul(float4(dir, 0.0), TESR_ViewTransform).xyz;
    float nearZ = TESR_CameraData.x, farZ = TESR_CameraData.y;
    float rayLen = min(TESR_WaterSSPR.w, farZ * 0.5);
    int steps = (int)clamp(TESR_WaterSSPR.y, 4, 32);
    float thickness = TESR_WaterSSPR.z;

    // No break statements (the effects' old compiler gets them wrong): a flag stops the march.
    bool marching = viewPos.z > nearZ;
    float tPrev = 0, tHit = -1;
    [loop] for (int i = 1; i <= 32; i++) {
        [branch] if (marching && i <= steps) {
            float f = i / (float)steps;
            float t = rayLen * f * f;               // small steps near the water, long ones far away
            float3 sp = viewPos + rayDir * t;
            float2 suv = ssprProject(sp);
            if (sp.z < nearZ || suv.x < 0 || suv.x > 1 || suv.y < 0 || suv.y > 1) marching = false;
            else {
                float sceneZ = ssprViewZ(suv);
                float behind = sp.z - sceneZ;
                if (behind > 0 && behind < max(thickness, sceneZ * 0.05) + (t - tPrev) * 0.5) { tHit = t; marching = false; }
                else if (sceneZ >= farZ * 0.995 && behind > 0) marching = false;   // behind the sky: nothing to hit
                else tPrev = t;
            }
        }
    }
    float3 color = sky;
    [branch] if (tHit > 0) {
        float lo = tPrev, hi = tHit;
        [unroll] for (int r = 0; r < 4; r++) {      // refine the hit between the last two samples
            float mid = 0.5 * (lo + hi);
            float3 mp = viewPos + rayDir * mid;
            float2 muv = ssprProject(mp);
            if (mp.z - ssprViewZ(saturate(muv)) > 0) hi = mid; else lo = mid;
        }
        float2 huv = saturate(ssprProject(viewPos + rayDir * hi));
        float fadeW = max(TESR_WaterSSPR2.x, 0.001);
        float2 edge = saturate(min(huv, 1 - huv) / fadeW);
        float fade = edge.x * edge.y * (1 - smoothstep(0.6 * rayLen, rayLen, hi));
        float3 hit = linearize(SSPR_SCENE(huv)).rgb;
        color = lerp(sky, hit, fade);
    }
    return float4(color, 1);
}

#endif
