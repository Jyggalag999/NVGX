// Is there water at a place? Flat ground only counts as water where one of the engine's water planes is at its height
// (TESR_WaterSettings.x is only the height of whichever water the camera faces). Further out than the list reaches, the
// test against that one height. rel is camera-relative, band the height tolerance. Needs TESR_CameraPosition and
// TESR_WaterSettings declared before the include.
// The list: 16 planes (x, y, height, radius; 0 = unused), then one entry whose x is how far out the list is complete.
// Define WATER_PLANE_MAP_REGISTER to read it from a texture in a shader that has no 17 constant registers to spare.
#ifdef WATER_PLANE_MAP_REGISTER
sampler2D TESR_WaterPlaneMap : register(WATER_PLANE_MAP_REGISTER) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
#define WATER_PLANE(i) tex2Dlod(TESR_WaterPlaneMap, float4(((i) + 0.5f) / 32.0f, 0.5f, 0.0f, 0.0f))
#else
float4 TESR_WaterPlanes[17];
#define WATER_PLANE(i) TESR_WaterPlanes[i]
#endif

float OnWaterPlane(float3 rel, float band)
{
	float3 p = rel + TESR_CameraPosition.xyz;
	float water = (length(rel.xy) > WATER_PLANE(16).x && abs(p.z - TESR_WaterSettings.x) < band) ? 1.0f : 0.0f;
	[loop]
	for (int i = 0; i < 16; i++) {
		float4 w = WATER_PLANE(i);
		if (w.w > 0.0f && abs(p.z - w.z) < band && length(p.xy - w.xy) < w.w) water = 1.0f;
	}
	return water;
}
