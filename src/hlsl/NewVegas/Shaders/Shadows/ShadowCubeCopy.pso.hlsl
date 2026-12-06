// Lamp shadow static/moving split: static face -> live cube face when the lamp radius shrank (TESR-free).
// The cube stores distance / radius; scale = radius it was drawn with / current radius.
float4 CopyScale : register(c0);
sampler2D Static : register(s0);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    return saturate(tex2D(Static, uv).r * CopyScale.x);
}
