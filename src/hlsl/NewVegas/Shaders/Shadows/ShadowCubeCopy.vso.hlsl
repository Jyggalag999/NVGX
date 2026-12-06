// Lamp shadow static/moving split: pass-through quad for ShadowCubeCopy.pso.
struct VERTEX {
    float4 position : POSITION;
    float2 uv : TEXCOORD0;
};

VERTEX main(VERTEX IN) {
    return IN;
}
