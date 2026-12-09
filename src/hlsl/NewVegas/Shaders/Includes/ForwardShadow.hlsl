// Forward sun shadows ("sun share"). NVGX's own object, land and parallax shaders don't sample the shadow maps.
// The passes that start a pixel (FORWARD_MARK) write COLOR1 = (camera distance, share of the pixel's light that is
// sunlight). The screen pass (Effects/SunShadows.fx.hlsl) does its own lookup and, where the distance matches the
// depth buffer, dims only that share: lamps, fires and glow keep their light. Elsewhere (trees, grass, vanilla
// shaders) it shadows the whole pixel as before. The distance only picks the pixels: a small error costs a missed
// match (normal screen shadow), never a wrong shadow.
// The vertex shader hands over its clip position (x, y, w; no constants: the game writes per-draw vertex constants
// in the high range for some materials). The pixel shader turns it into the view distance.
#if defined(VS)

// clip x, y, w of the vertex; w = 1 marks it as written (the clip position interpolates linearly with the view position)
float4 ForwardShadowPosition(float4 clip) {
    return float4(clip.x, clip.y, clip.w, 1.0f);
}

#else

float4 TESR_ShadowForwardData : register(c163);  // x: 1 = this draw marks; z: dev view (fwdview)
float4 TESR_ForwardShadowMark : register(c164);  // x: 1
float4 TESR_ForwardCamera : register(c165);  // x, y: main camera projection [0][0], [1][1]

// share of the lighting that comes from the sun (both in the same colour space, before fog)
float ForwardSunShare(float3 sunLighting, float3 totalLighting) {
    return saturate(luma(max(sunLighting, 0.0f)) / max(luma(max(totalLighting, 0.0f)), 1e-4f));
}

// distance from the camera to the view position rebuilt from the clip x, y, w
float ForwardDistance(float4 clip) {
    return length(float3(clip.x / TESR_ForwardCamera.x, clip.y / TESR_ForwardCamera.y, clip.z));
}

// dev view (fwdview 1): red = sun share, green = 280-unit distance bands; fwdview 2: the raw clip position
// (red/green = screen x/y, a smooth gradient when right; blue = 280-unit bands)
float4 ForwardDebugColor(float4 clip, float share, float4 color) {
    if (TESR_ShadowForwardData.z > 1.5f) return float4(clip.x / clip.z * 0.5f + 0.5f, clip.y / clip.z * 0.5f + 0.5f, frac(clip.z / 280.0f), 1.0f);
    return TESR_ShadowForwardData.z > 0.5f ? float4(share, frac(ForwardDistance(clip) / 280.0f), 0.0f, 1.0f) : color;
}

// COLOR1 of the shaders that define FORWARD_MARK: r = distance from the camera (0 = not marked), g = sun share
float4 ForwardMark(float4 clip, float share) {
    // c163.x is 0 when this draw may not mark (NVGX finds mark writers by their use of c163 and c164)
    return float4(ForwardDistance(clip) * TESR_ForwardShadowMark.x * TESR_ShadowForwardData.x * clip.w, share, 0.0f, 1.0f);
}
#endif
