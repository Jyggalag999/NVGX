float4 TESR_MaterialPrintParams;
float4 TESR_MaterialPrintStamps[32];
float4 TESR_MaterialPrintMarks[32];
float4 TESR_SunDirection;

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBufferViewModel : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_NormalsBuffer : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

#include "Includes/Depth.hlsl"
#include "Includes/Normals.hlsl"

struct VertexOutput {
    float4 position : POSITION;
    float2 uv : TEXCOORD0;
};

VertexOutput FrameVS(float4 position : POSITION0, float2 uv : TEXCOORD0) {
    VertexOutput output;
    output.position = position;
    output.uv = uv;
    return output;
}

// Height of a shoe print at (side, forward): the sole and heel pressed in (down to -1), a soft rim pushed up around them.
float PrintHeight(float2 p) {
    float2 toe = float2(p.x / 5.5, (p.y - 4.0) / 10.0);
    float2 heel = float2(p.x / 4.4, (p.y + 7.0) / 5.0);
    float outline = sqrt(min(dot(toe, toe), dot(heel, heel)));
    float pressed = 1.0 - smoothstep(0.72, 1.0, outline);
    float rim = smoothstep(0.85, 1.1, outline) * (1.0 - smoothstep(1.1, 1.5, outline));
    float tread = lerp(0.7, 1.0, smoothstep(0.15, 0.35, frac(p.y * 0.47)));
    return rim * 0.4 - pressed * tread;
}

float4 MaterialFootprints(VertexOutput input) : COLOR0 {
    float4 scene = tex2D(TESR_RenderedBuffer, input.uv);
    float depth = readDepth(input.uv);
    if (!(depth > 0 && depth < 1500)) return scene;
    float viewmodel = tex2D(TESR_DepthBufferViewModel, input.uv).r;
    if ((invertedDepth > 0 && viewmodel > 0.01) || (invertedDepth == 0 && viewmodel < 0.9)) return scene;
    float up = GetWorldNormal(input.uv).z;
    if (up < 0.55) return scene;
    float3 world = TESR_CameraPosition.xyz + toWorld(input.uv) * depth;
    float mark = 0.0, relief = 0.0;
    float2 light = TESR_SunDirection.xy / max(length(TESR_SunDirection.xy), 0.001) * 1.3;
    [loop]
    for (int i = 0; i < (int)TESR_MaterialPrintParams.x; ++i) {
        float4 stamp = TESR_MaterialPrintStamps[i];
        float4 shape = TESR_MaterialPrintMarks[i];
        float3 local = world - stamp.xyz;
        if (abs(local.z) > 12.0 || any(abs(local.xy) > 19.0)) continue;
        float forward = dot(local.xy, shape.xy);
        float side = dot(local.xy, float2(shape.y, -shape.x));
        float2 toward = float2(dot(light, float2(shape.y, -shape.x)), dot(light, shape.xy));
        float strength = saturate(stamp.w * 2.5) * shape.z;	// full for most of its life, then fades out
        float height = PrintHeight(float2(side, forward));
        mark = max(mark, saturate(-height) * strength);
        // walls that face the light are brighter, the ones behind the edge darker
        relief += (PrintHeight(float2(side, forward) - toward) - PrintHeight(float2(side, forward) + toward)) * strength;
    }
    float amount = TESR_MaterialPrintParams.y * saturate((up - 0.55) * 4.0) * (1.0 - smoothstep(1000.0, 1500.0, depth));
    scene.rgb *= max(0.1, 1.0 - mark * amount * 0.8 + clamp(relief, -1.0, 1.0) * amount * 0.5);
    return scene;
}

technique
{
    pass
    {
        VertexShader = compile vs_3_0 FrameVS();
        PixelShader = compile ps_3_0 MaterialFootprints();
    }
}
