// Is there water at a place? Flat ground only counts as water where one of the engine's water planes is at its height
// (TESR_WaterSettings.x is only the height of whichever water the camera faces). Further out than the list reaches, any
// listed height counts, whatever its disc (distant water has no planes; which height was tested used to hang on the camera).
// rel is camera-relative, band the height tolerance. Needs TESR_CameraPosition and TESR_WaterSettings declared before the include.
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
	float far = length(rel.xy) > WATER_PLANE(16).x;
	float water = (far > 0.0f && abs(p.z - TESR_WaterSettings.x) < band) ? 1.0f : 0.0f;
	[loop]
	for (int i = 0; i < 16; i++) {
		float4 w = WATER_PLANE(i);
		if (w.w > 0.0f && abs(p.z - w.z) < band && (far > 0.0f || length(p.xy - w.xy) < w.w)) water = 1.0f;
	}
	return water;
}

// The water surface nearest in height to this place, within reach: x 1 if there is one, y its camera-relative height.
float2 NearestWater(float3 rel, float reach)
{
	float3 p = rel + TESR_CameraPosition.xyz;
	float best = reach;
	float far = length(rel.xy) > WATER_PLANE(16).x;
	float2 found = 0.0f;
	if (far > 0.0f && abs(p.z - TESR_WaterSettings.x) < best) {
		best = abs(p.z - TESR_WaterSettings.x);
		found = float2(1.0f, TESR_WaterSettings.x - TESR_CameraPosition.z);
	}
	[loop]
	for (int i = 0; i < 16; i++) {
		float4 w = WATER_PLANE(i);
		float gap = abs(p.z - w.z);
		if (w.w > 0.0f && gap < best && (far > 0.0f || length(p.xy - w.xy) < w.w)) {
			best = gap;
			found = float2(1.0f, w.z - TESR_CameraPosition.z);
		}
	}
	return found;
}
