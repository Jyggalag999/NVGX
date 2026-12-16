// Ambient light: half-resolution GTAO-style occlusion (horizon search with blue noise), depth-aware blur, temporal keep,
// then applied to the lit picture. Ported from NVR Unofficial Optimized (p84), GPL. Left out of the port: the light grid
// (GridBounce), the interior balance, skylighting, ComputeGI and the Vulkan paths.

float4 TESR_AmbientLightData;	// x radius, y occlusion strength, z unused, w draw distance
float4 TESR_AmbientLightData2;	// x darkest occlusion, y brightness fade, z blur radius, w debug view
float4 TESR_ReciprocalResolution;
float4 NVR_ALLayout;			// x,y half/full ratio, z,w 1/half size
float4 NVR_ALFlags;				// y: no edge outline
float4 NVR_ALTemporal;			// x history share (0 = off), y motion pixels, z frame counter
float4 NVR_ALEdges;				// x normal smoothing taps, y horizon bias (radians), z world smoothing
float4x4 NVR_ALReproject;
float4 NVR_ALGI;				// x bounced light strength (0 = off, also while there is no last frame)
float4x4 NVR_ALSceneReproject;	// this frame's view space -> the clip space of the frame in NVR_ALScene

sampler2D TESR_DepthBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_SourceBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_NormalsBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_BlueNoiseSampler : register(s3) < string ResourceName = "Effects\\bluenoise256.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_ALPrep : register(s5) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_ALBuffer : register(s6) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_ALHistory : register(s7) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_ALOcclusionHistory : register(s11) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_ALScene : register(s8) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D NVR_ALViewModel : register(s15) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

static const float Radius = max(TESR_AmbientLightData.x, 1.0f);
static const float OcclusionStrength = TESR_AmbientLightData.y;
static const float DrawDistance = max(TESR_AmbientLightData.w, 100.0f);
static const float DarkestAO = saturate(TESR_AmbientLightData2.x);
static const float BrightFade = TESR_AmbientLightData2.y;
static const float BlurStep = max(TESR_AmbientLightData2.z, 0.5f);
static const float DebugView = TESR_AmbientLightData2.w;
static const int SLICES = 2;
static const int STEPS = 4;
static const float NearFade = 40.0f;
static const float MaxScreenRadius = 0.08f;

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
struct VSIN { float4 vertPos : POSITION0; float2 UVCoord : TEXCOORD0; };

VSOUT FrameVS(VSIN IN) {
	VSOUT OUT = (VSOUT)0.0f;
	OUT.vertPos = IN.vertPos;
	OUT.UVCoord = IN.UVCoord;
	return OUT;
}

#include "Includes/Helpers.hlsl"
#include "Includes/Depth.hlsl"
#include "Includes/ScopeLens.hlsl"

bool IsViewModel(float2 uv) {
	float d = tex2Dlod(NVR_ALViewModel, float4(uv, 0.0f, 0.0f)).x;
	return (TESR_DepthConstants.z == 0 && d < 0.9f) || (TESR_DepthConstants.z > 0 && d > 0.01f);
}

float3 PositionFromLinear(float2 uv, float linear01) {
	float z = projectedDepthFromLinear(linear01);
	float4 viewSpace = mul(float4(uv.x * 2 - 1, (1 - uv.y) * 2 - 1, z, 1.0f), TESR_InvProjectionTransform);
	return viewSpace.xyz / viewSpace.w;
}

float3 PositionFromViewZ(float2 uv, float z) {
	return float3((uv.x * 2.0f - 1.0f) / TESR_ProjectionTransform[0][0], (1.0f - uv.y * 2.0f) / TESR_ProjectionTransform[1][1], 1.0f) * z;
}

float Pack2(float2 v) { v = floor(saturate(v) * 4095.0f + 0.5f); return v.x * 4096.0f + v.y; }
float2 Unpack2(float p) { float high = floor(p / 4096.0f); return float2(high, p - high * 4096.0f) / 4095.0f; }
float2 OctEncode(float3 n) {
	n /= abs(n.x) + abs(n.y) + abs(n.z);
	float2 s = n.xy >= 0.0f ? 1.0f : -1.0f;
	float2 e = n.z >= 0.0f ? n.xy : (1.0f - abs(n.yx)) * s;
	return e * 0.5f + 0.5f;
}
float3 OctDecode(float2 e) {
	e = e * 2.0f - 1.0f;
	float3 n = float3(e, 1.0f - abs(e.x) - abs(e.y));
	float t = saturate(-n.z);
	n.xy += n.xy >= 0.0f ? -t : t;
	return normalize(n);
}

float4 Prepare(VSOUT IN) : COLOR0 {
	float2 uv = IN.UVCoord;
	float viewZ = PositionFromLinear(uv, tex2Dlod(TESR_DepthBuffer, float4(uv, 0.0f, 0.0f)).x).z;
	if (IsViewModel(uv)) viewZ = 1.0e6f;
	float3 normal = normalize(tex2Dlod(TESR_NormalsBuffer, float4(uv, 0.0f, 0.0f)).xyz * 2 - 1);
	return float4(viewZ, Pack2(OctEncode(normal)), 0.0f, 0.0f);
}

float4 SmoothNormal(VSOUT IN, uniform bool alongY) : COLOR0 {
	float2 uv = IN.UVCoord;
	float viewZ; float3 normal;
	if (alongY) { float4 c = tex2Dlod(NVR_ALBuffer, float4(uv, 0.0f, 0.0f)); normal = c.xyz; viewZ = c.w; }
	else { float4 c = tex2Dlod(NVR_ALPrep, float4(uv, 0.0f, 0.0f)); viewZ = c.x; normal = OctDecode(Unpack2(c.y)); }
	[branch] if (viewZ < DrawDistance && NVR_ALEdges.x > 0.5f) {
		float3 origin = PositionFromViewZ(uv, viewZ);
		float2 axis = alongY ? float2(0.0f, 1.0f) : float2(1.0f, 0.0f);
		float texelWorld = 2.0f * viewZ * NVR_ALLayout.z / max(TESR_ProjectionTransform[0][0], 1.0e-3f);
		float reach = clamp(NVR_ALEdges.z / max(texelWorld, 1.0e-4f), NVR_ALEdges.x, 192.0f);
		float spacing = reach / 3.0f;
		float3 sum = normal;
		[unroll] for (int k = -3; k <= 3; k++) {
			if (k == 0) continue;
			float dist = abs((float)k) * spacing;
			float2 tapUV = uv + axis * (k * spacing) * NVR_ALLayout.zw;
			float onScreen = step(0.0f, tapUV.x) * step(tapUV.x, 1.0f) * step(0.0f, tapUV.y) * step(tapUV.y, 1.0f);
			tapUV = clamp(tapUV, 0.0f, 1.0f);
			float tapZ; float3 tapNormal;
			if (alongY) { float4 t = tex2Dlod(NVR_ALBuffer, float4(tapUV, 0.0f, 0.0f)); tapNormal = t.xyz; tapZ = t.w; }
			else { float4 t = tex2Dlod(NVR_ALPrep, float4(tapUV, 0.0f, 0.0f)); tapZ = t.x; tapNormal = OctDecode(Unpack2(t.y)); }
			float tolerance = max(viewZ * 0.001f * dist, 0.5f);
			float plane = abs(dot(PositionFromViewZ(tapUV, tapZ) - origin, normal));
			float weight = saturate(1.0f - plane / tolerance) * smoothstep(0.5f, 0.8f, dot(tapNormal, normal)) * onScreen;
			sum += tapNormal * weight;
		}
		normal = normalize(sum);
	}
	return alongY ? float4(viewZ, Pack2(OctEncode(normal)), 0.0f, 0.0f) : float4(normal, viewZ);
}

float SliceArc(float horizonCos0, float horizonCos1, float n, float cosNormal, float sinN) {
	float h0 = n + clamp(-acos(clamp(horizonCos1, -1.0f, 1.0f)) - n, -1.5707963f, 1.5707963f);
	float h1 = n + clamp(acos(clamp(horizonCos0, -1.0f, 1.0f)) - n, -1.5707963f, 1.5707963f);
	return (cosNormal + 2.0f * h0 * sinN - cos(2.0f * h0 - n)) * 0.25f + (cosNormal + 2.0f * h1 * sinN - cos(2.0f * h1 - n)) * 0.25f;
}

// the visible arc of one side of a slice (cosine weighted) with its horizon at horizonCos; side 0 is +omega
float SideArc(float horizonCos, int side, float n, float cosNormal, float sinN) {
	float angle = acos(clamp(horizonCos, -1.0f, 1.0f));
	float h = n + clamp((side == 0 ? angle : -angle) - n, -1.5707963f, 1.5707963f);
	return (cosNormal + 2.0f * h * sinN - cos(2.0f * h - n)) * 0.25f;
}

float4 Estimate(VSOUT IN) : COLOR0 {
	float2 uv = IN.UVCoord;
	float4 center = tex2Dlod(NVR_ALPrep, float4(uv, 0.0f, 0.0f));
	float3 origin = PositionFromViewZ(uv, center.x);
	float fade = smoothstep(NearFade, NearFade * 2.0f, origin.z) * (1.0f - smoothstep(DrawDistance * 0.7f, DrawDistance, origin.z));
	[branch] if (fade <= 0.0f) return float4(0.0f, 0.0f, 0.0f, 1.0f);

	float3 normal = OctDecode(Unpack2(center.y));
	float3 viewVec = normalize(-origin);
	float3 noise = tex2Dlod(TESR_BlueNoiseSampler, float4(uv / (256.0f * NVR_ALLayout.zw), 0.0f, 0.0f)).xyz;
	// The noise stays put between frames. Rotating it for the temporal keep made the occlusion boil on a still camera: the
	// history is clamped to the blurred current frame, so it could not average the rotation out.
	float2 screenRadius = Radius * float2(TESR_ProjectionTransform[0][0], TESR_ProjectionTransform[1][1]) / (2.0f * origin.z);
	screenRadius *= min(1.0f, MaxScreenRadius / screenRadius.x);
	float falloffStart = 0.4f * Radius;

	[branch] if (DebugView > 2.5f && DebugView < 3.5f) return float4(normal * 0.5f + 0.5f, 1.0f);
	[branch] if (DebugView > 3.5f && DebugView < 4.5f) return float4(origin.z / 2000.0f, frac(origin.z / 100.0f), 0.0f, 1.0f);
	// bounced light: the tap's colour comes from the last frame's picture; one screen offset (this pixel's) finds it there
	float2 sceneOffset = 0.0f;
	[branch] if (NVR_ALGI.x > 0.0f) {
		float4 clip = mul(float4(origin, 1.0f), NVR_ALSceneReproject);
		float w = max(clip.w, 0.001f);
		sceneOffset = float2(clip.x / w * 0.5f + 0.5f, 0.5f - clip.y / w * 0.5f) - uv;
	}
	float3 bounce = 0.0f;

	float visibility = 0.0f, weightSum = 0.0f;
	[unroll] for (int slice = 0; slice < SLICES; slice++) {
		float phi = (slice + noise.x) * (3.14159265f / SLICES);
		float2 omega = float2(cos(phi), -sin(phi));
		float3 direction = float3(cos(phi), sin(phi), 0.0f);
		float3 orthoDirection = direction - dot(direction, viewVec) * viewVec;
		float3 axis = normalize(cross(orthoDirection, viewVec));
		float3 projectedNormal = normal - axis * dot(normal, axis);
		float projectedLength = length(projectedNormal) + 1e-5f;
		float signNormal = dot(orthoDirection, projectedNormal) >= 0.0f ? 1.0f : -1.0f;
		float cosNormal = saturate(dot(projectedNormal, viewVec) / projectedLength);
		float n = signNormal * acos(cosNormal);
		float lowCos0 = cos(n + 1.5707963f - NVR_ALEdges.y), lowCos1 = cos(n - 1.5707963f + NVR_ALEdges.y);
		float horizonCos0 = lowCos0, horizonCos1 = lowCos1;
		float sinN = sin(n);
		float3 sliceBounce = 0.0f;
		[unroll] for (int k = 0; k < STEPS; k++) {
			float s = (k + frac(noise.y + k * 0.618034f)) / STEPS;
			s *= s;
			// at least 1.42 texels out: a tap that rounds back onto this pixel has only rounding noise for a direction, and
			// shades (and lights) the pixel in stripes
			float2 offset = omega * screenRadius * max(s, 1.42f * NVR_ALLayout.z / screenRadius.x);
			[unroll] for (int side = 0; side < 2; side++) {
				float2 sampleUV = uv + (side == 0 ? offset : -offset);
				float onScreen = step(0.0f, sampleUV.x) * step(sampleUV.x, 1.0f) * step(0.0f, sampleUV.y) * step(sampleUV.y, 1.0f);
				sampleUV = (floor(clamp(sampleUV, 0.0f, 1.0f) / NVR_ALLayout.zw) + 0.5f) * NVR_ALLayout.zw;
				float4 texel = tex2Dlod(NVR_ALPrep, float4(sampleUV, 0.0f, 0.0f));
				float3 delta = PositionFromViewZ(sampleUV, texel.x) - origin;
				float dist = length(delta) + 1e-4f;
				float3 dir = delta / dist;
				float weight = saturate((Radius - dist) / (Radius - falloffStart)) * onScreen * step(NearFade, origin.z + delta.z);
				float lowCos = side == 0 ? lowCos0 : lowCos1;
				float sampleCos = lerp(lowCos, dot(dir, viewVec), weight);
				// a tap that raises the horizon covers a new piece of the arc: that piece now shows this surface's light
				[branch] if (NVR_ALGI.x > 0.0f && sampleCos > (side == 0 ? horizonCos0 : horizonCos1)) {
					float covered = SideArc(side == 0 ? horizonCos0 : horizonCos1, side, n, cosNormal, sinN) - SideArc(sampleCos, side, n, cosNormal, sinN);
					float facing = saturate(dot(OctDecode(Unpack2(texel.y)), -dir) * 4.0f);	// its lit side must face us
					float2 sceneUV = sampleUV + sceneOffset;
					float inScene = step(0.0f, sceneUV.x) * step(sceneUV.x, 1.0f) * step(0.0f, sceneUV.y) * step(sceneUV.y, 1.0f);
					float3 light = min(linearize(tex2Dlod(NVR_ALScene, float4(sceneUV, 0.0f, 0.0f))).rgb, 4.0f);
					sliceBounce += light * (max(covered, 0.0f) * facing * inScene);
				}
				if (side == 0) horizonCos0 = max(horizonCos0, sampleCos); else horizonCos1 = max(horizonCos1, sampleCos);
			}
		}
		bounce += sliceBounce * projectedLength;
		visibility += projectedLength * SliceArc(horizonCos0, horizonCos1, n, cosNormal, sinN);
		weightSum += projectedLength * SliceArc(lowCos0, lowCos1, n, cosNormal, sinN);
	}
	visibility = pow(saturate(visibility / max(weightSum, 1e-4f)), 1.5f * OcclusionStrength);
	visibility = lerp(1.0f, visibility, fade);
	bounce *= fade / max(weightSum, 1e-4f);
	return float4(bounce, saturate(visibility));
}

float4 Blur(VSOUT IN, uniform float2 axis) : COLOR0 {
	float depth = readDepthLod(IN.UVCoord);
	float tolerance = max(depth * 0.03f, 2.0f);
	static const float weights[4] = { 0.30f, 0.23f, 0.11f, 0.05f };
	float4 center = tex2Dlod(NVR_ALBuffer, float4(IN.UVCoord, 0.0f, 0.0f));
	[branch] if (DebugView > 2.5f && DebugView < 6.5f) return center;
	float4 sum = center * weights[0];	// rgb bounced light, a visibility
	float total = weights[0];
	[unroll] for (int i = 1; i < 4; i++) {
		[unroll] for (int side = -1; side <= 1; side += 2) {
			float2 tapUV = clamp(IN.UVCoord + axis * NVR_ALLayout.zw * (i * side * BlurStep), 0.0f, 1.0f);
			float dz = abs(readDepthLod(tapUV) - depth);
			float w = weights[i] * saturate(1.0f - dz / tolerance);
			sum += tex2Dlod(NVR_ALBuffer, float4(tapUV, 0.0f, 0.0f)) * w;
			total += w;
		}
	}
	return sum / total;
}

struct AccumulateOut { float4 bounce : COLOR0; float4 occlusion : COLOR1; };
AccumulateOut Accumulate(VSOUT IN) {
	AccumulateOut OUT;
	float2 uv = IN.UVCoord;
	float4 current = tex2Dlod(NVR_ALBuffer, float4(uv, 0.0f, 0.0f));
	float viewZ = tex2Dlod(NVR_ALPrep, float4(uv, 0.0f, 0.0f)).x;
	OUT.bounce = float4(current.rgb, viewZ);
	OUT.occlusion = float4(current.a, viewZ, 0.0f, 1.0f);
	[branch] if (!(NVR_ALTemporal.x > 0.0f) || viewZ < NearFade) return OUT;
	float3 origin = PositionFromViewZ(uv, viewZ);
	float4 clip = mul(float4(origin, 1.0f), NVR_ALReproject);
	float w = max(clip.w, 0.001f);
	float3 last = float3(clip.x / w * 0.5f + 0.5f, 0.5f - clip.y / w * 0.5f, clip.w);
	float2 lastUV = last.xy;
	float2 position = lastUV / NVR_ALLayout.zw - 0.5f;
	float2 base = floor(position);
	float2 f = position - base;
	float2 t00 = tex2Dlod(NVR_ALOcclusionHistory, float4((base + 0.5f) * NVR_ALLayout.zw, 0.0f, 0.0f)).rg;
	float2 t10 = tex2Dlod(NVR_ALOcclusionHistory, float4((base + float2(1.5f, 0.5f)) * NVR_ALLayout.zw, 0.0f, 0.0f)).rg;
	float2 t01 = tex2Dlod(NVR_ALOcclusionHistory, float4((base + float2(0.5f, 1.5f)) * NVR_ALLayout.zw, 0.0f, 0.0f)).rg;
	float2 t11 = tex2Dlod(NVR_ALOcclusionHistory, float4((base + 1.5f) * NVR_ALLayout.zw, 0.0f, 0.0f)).rg;
	float4 weight = float4((1.0f - f.x) * (1.0f - f.y), f.x * (1.0f - f.y), (1.0f - f.x) * f.y, f.x * f.y);
	weight *= abs(float4(t00.g, t10.g, t01.g, t11.g) - last.z) < max(last.z * 0.05f, 4.0f);
	float found = dot(weight, 1.0f);
	float occlusionHistory = dot(float4(t00.r, t10.r, t01.r, t11.r), weight) / max(found, 1.0e-4f);
	float low = current.a, high = current.a;
	[unroll] for (int i = 0; i < 4; i++) {
		float2 offset = (i < 2 ? float2(i * 2 - 1, 0.0f) : float2(0.0f, i * 2 - 5)) * NVR_ALLayout.zw;
		float n = tex2Dlod(NVR_ALBuffer, float4(uv + offset, 0.0f, 0.0f)).a;
		low = min(low, n);
		high = max(high, n);
	}
	float margin = (high - low) * 0.25f;
	occlusionHistory = clamp(occlusionHistory, low - margin, high + margin);
	float inside = all(last.xy > 0.0f) && all(last.xy < 1.0f) && last.z > NearFade;
	float moved = length((lastUV - uv) / NVR_ALLayout.zw);
	float keep = NVR_ALTemporal.x / (1.0f + moved / NVR_ALTemporal.y) * saturate(found * 2.0f) * inside;
	OUT.occlusion = float4(lerp(current.a, occlusionHistory, keep), viewZ, 0.0f, 1.0f);
	[branch] if (NVR_ALGI.x > 0.0f) {
		float3 b00 = tex2Dlod(NVR_ALHistory, float4((base + 0.5f) * NVR_ALLayout.zw, 0.0f, 0.0f)).rgb;
		float3 b10 = tex2Dlod(NVR_ALHistory, float4((base + float2(1.5f, 0.5f)) * NVR_ALLayout.zw, 0.0f, 0.0f)).rgb;
		float3 b01 = tex2Dlod(NVR_ALHistory, float4((base + float2(0.5f, 1.5f)) * NVR_ALLayout.zw, 0.0f, 0.0f)).rgb;
		float3 b11 = tex2Dlod(NVR_ALHistory, float4((base + 1.5f) * NVR_ALLayout.zw, 0.0f, 0.0f)).rgb;
		float3 bounceHistory = (b00 * weight.x + b10 * weight.y + b01 * weight.z + b11 * weight.w) / max(found, 1.0e-4f);
		OUT.bounce.rgb = lerp(current.rgb, bounceHistory, keep);
	}
	return OUT;
}

float4 Apply(VSOUT IN) : COLOR0 {
	float4 color = tex2D(TESR_SourceBuffer, IN.UVCoord);
	float depth = readDepth(IN.UVCoord);
	[branch] if (depth < NearFade || depth > DrawDistance || IsViewModel(IN.UVCoord) || IsScopeLens(IN.UVCoord)) {
		return DebugView > 0.5f ? float4(0.0f, 0.0f, 0.0f, 1.0f) : color;
	}

	float2 position = IN.UVCoord / NVR_ALLayout.zw - 0.5f;
	float2 base = floor(position);
	float2 fraction = position - base;
	float tolerance = max(depth * 0.03f, 2.0f);
	float sum = 0.0f;
	float3 bounce = 0.0f;
	float weights = 1.0e-5f;
	[unroll] for (int y = 0; y < 2; y++) {
		[unroll] for (int x = 0; x < 2; x++) {
			float2 tapUV = clamp((base + float2(x, y) + 0.5f) * NVR_ALLayout.zw, 0.0f, 1.0f);
			float tapDepth = readDepthLod(tapUV);
			float weight = (x ? fraction.x : 1 - fraction.x) * (y ? fraction.y : 1 - fraction.y);
			weight /= 1.0f + abs(tapDepth - depth) / tolerance;
			sum += tex2Dlod(NVR_ALOcclusionHistory, float4(tapUV, 0.0f, 0.0f)).r * weight;
			bounce += tex2Dlod(NVR_ALHistory, float4(tapUV, 0.0f, 0.0f)).rgb * weight;
			weights += weight;
		}
	}
	float occlusion = sum / weights;
	bounce = NVR_ALGI.x > 0.0f ? bounce / weights : 0.0f;

	float3 lin = linearize(color.rgb);
	float ao = lerp(DarkestAO, 1.0f, occlusion);
	ao = lerp(ao, 1.0f, saturate((luma(lin) - BrightFade) * 3.0f));
	float2 px = TESR_ReciprocalResolution.xy;
	float left = readDepthLod(IN.UVCoord - float2(px.x, 0.0f)), right = readDepthLod(IN.UVCoord + float2(px.x, 0.0f));
	float up = readDepthLod(IN.UVCoord - float2(0.0f, px.y)), down = readDepthLod(IN.UVCoord + float2(0.0f, px.y));
	float bendX = abs(left + right - 2.0f * depth);
	float bendY = abs(up + down - 2.0f * depth);
	[branch] if (NVR_ALFlags.y > 0.5f) {
		float left2 = readDepthLod(IN.UVCoord - float2(2.0f * px.x, 0.0f)), right2 = readDepthLod(IN.UVCoord + float2(2.0f * px.x, 0.0f));
		float up2 = readDepthLod(IN.UVCoord - float2(0.0f, 2.0f * px.y)), down2 = readDepthLod(IN.UVCoord + float2(0.0f, 2.0f * px.y));
		bendX = min(bendX, min(abs(left2 + depth - 2.0f * left), abs(depth + right2 - 2.0f * right)));
		bendY = min(bendY, min(abs(up2 + depth - 2.0f * up), abs(depth + down2 - 2.0f * down)));
	}
	float busy = saturate((bendX + bendY) / depth * 20.0f - 0.1f);
	[branch] if (DebugView > 11.5f) return delinearize(float4(bounce, 1.0f));
	[branch] if (DebugView > 10.5f) return float4(busy.xxx, 1.0f);
	ao = lerp(ao, lerp(1.0f, ao, 0.25f), busy);
	[branch] if (DebugView > 2.5f) return float4(tex2Dlod(NVR_ALBuffer, float4(IN.UVCoord, 0.0f, 0.0f)).rgb, 1.0f);
	[branch] if (DebugView > 0.5f) return delinearize(float4(ao.xxx, 1.0f));
	// no albedo buffer (forward renderer): take the surface's colour from the picture, without its brightness above a floor,
	// so a lit surface is not counted twice and a black one stays black
	float3 albedo = lin / (luma(lin) + 0.15f) * 0.35f;
	return delinearize(float4(lin * ao + bounce * albedo * (NVR_ALGI.x * (1.0f - 0.75f * busy)), color.a));
}

technique AmbientLight {
	pass Prepare { VertexShader = compile vs_3_0 FrameVS(); PixelShader = compile ps_3_0 Prepare(); }
	pass Estimate { VertexShader = compile vs_3_0 FrameVS(); PixelShader = compile ps_3_0 Estimate(); }
	pass BlurX { VertexShader = compile vs_3_0 FrameVS(); PixelShader = compile ps_3_0 Blur(float2(1.0f, 0.0f)); }
	pass BlurY { VertexShader = compile vs_3_0 FrameVS(); PixelShader = compile ps_3_0 Blur(float2(0.0f, 1.0f)); }
	pass Accumulate { VertexShader = compile vs_3_0 FrameVS(); PixelShader = compile ps_3_0 Accumulate(); }
	pass Apply { VertexShader = compile vs_3_0 FrameVS(); PixelShader = compile ps_3_0 Apply(); }
}

technique AmbientLightSmooth {
	pass SmoothX { VertexShader = compile vs_3_0 FrameVS(); PixelShader = compile ps_3_0 SmoothNormal(false); }
	pass SmoothY { VertexShader = compile vs_3_0 FrameVS(); PixelShader = compile ps_3_0 SmoothNormal(true); }
}
