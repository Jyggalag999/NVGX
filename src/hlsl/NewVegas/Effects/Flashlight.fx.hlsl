float4x4 TESR_FlashLightViewProjTransform;
float4 TESR_CameraForward;
float4 TESR_SpotLightPosition;
float4 TESR_SpotLightColor;
float4 TESR_SpotLightDirection;
float4 TESR_SunColor;
float4 TESR_SunAmbient;
float4 TESR_SunDirection;
float4 TESR_DebugVar;
float4 TESR_ReciprocalResolution;
float4 TESR_FlashlightProjected;

sampler2D TESR_SourceBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_RenderedBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_DepthBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = ANISOTROPIC; MIPFILTER = LINEAR; };
sampler2D TESR_PointShadowBuffer : register(s3)  = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_NormalsBuffer : register(s4) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_ShadowSpotlightBuffer0 : register(s5) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_SpotLightTexture : register(s6) < string ResourceName = "Effects\Flashlight.png"; > = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };


struct VSOUT
{
	float4 vertPos : POSITION;
	float2 UVCoord : TEXCOORD0;
};

struct VSIN
{
	float4 vertPos : POSITION0;
	float2 UVCoord : TEXCOORD0;
};

VSOUT FrameVS(VSIN IN)
{
	VSOUT OUT = (VSOUT)0.0f;
	OUT.vertPos = IN.vertPos;
	OUT.UVCoord = IN.UVCoord;
	return OUT;
}

#include "Includes/Depth.hlsl"
#include "Includes/Helpers.hlsl"
#include "Includes/Normals.hlsl"
#include "Includes/BlurDepth.hlsl"

float4 displayBuffer(float4 color, float2 uv, float2 bufferPosition, float2 bufferSize, sampler2D buffer){
	float2 lowerCorner = bufferPosition + bufferSize;
	if ((uv.x < bufferPosition.x || uv.y < bufferPosition.y) || (uv.x > lowerCorner.x || uv.y > lowerCorner.y )) return color;
	return tex2D(buffer, float2(invlerp(bufferPosition, lowerCorner, uv)))/TESR_DebugVar.y;
}


float4 ScreenCoordToTexCoord(float4 coord){
	// apply perspective (perspective division) and convert from -1/1 to range to 0/1 (shadowMap range);
	coord.xyz /= coord.w;
	coord.x = coord.x * 0.5f + 0.5f;
	coord.y = coord.y * -0.5f + 0.5f;

	return coord;
}


float4 Shadows(VSOUT IN) : COLOR0
{
	float depth = readDepth(IN.UVCoord);
    float3 eyeVector = toWorld(IN.UVCoord);
    float4 worldPos = float4(TESR_CameraPosition.xyz + eyeVector * depth, 1);
    float3 lightToWorld = TESR_SpotLightPosition.xyz - worldPos.xyz;

    float radius = TESR_SpotLightPosition.w;
    float Distance = length(lightToWorld)/radius;

	float4 lightSpaceCoord = ScreenCoordToTexCoord(mul(worldPos, TESR_FlashLightViewProjTransform));
	float shadowDepth =	tex2D(TESR_ShadowSpotlightBuffer0, lightSpaceCoord.xy).r;
	float isShadow = shadowDepth + 0.05 * Distance > Distance; // BIAS to reduce shadowing artefacts

	if (Distance < 1 && lightSpaceCoord.x > 0.0 && lightSpaceCoord.x < 1.0 && lightSpaceCoord.y > 0.0 && lightSpaceCoord.y < 1.0) return float4(isShadow.rrr, 1);
	return float4(1, 1, 1, 1);
}

float4 NoShadow(VSOUT IN) : COLOR0
{
	return float4(1, 1, 1, 1);
}

float4 Flashlight(VSOUT IN) : COLOR0
{
	float depth = readDepth(IN.UVCoord);
    float3 eyeVector = toWorld(IN.UVCoord);
	float3 eyeDirection = normalize(eyeVector);
    float3 worldPos = TESR_CameraPosition.xyz + eyeVector * depth;
	float3 eyePos = TESR_CameraPosition.xyz;
	float fogDepth = length(eyeVector * depth); // a depth measure that's at the same distance from the camera at all angles
	float3 normal = GetWorldNormal(IN.UVCoord);

    float3 lightpos = TESR_SpotLightPosition.xyz;
    float3 lightDir = TESR_SpotLightDirection.xyz;
    float3 lightToWorld = lightpos - worldPos;
    float3 lightVector = normalize(lightToWorld);

    float diffuse = shade(lightVector, normal);
    float specular = pows(shades(normalize(eyeDirection + lightVector * -1), normal), 5);

	// radius based attenuation based on https://lisyarus.github.io/blog/graphics/2022/07/30/point-light-attenuation.html
    float radius = TESR_SpotLightPosition.w;
    float Distance = length(lightToWorld)/radius;
	float s = saturate(Distance * Distance); 
	float atten = saturate(((1 - s) * (1 - s)) / (1 + 5.0 * s));

	float4 lightSpaceCoord = ScreenCoordToTexCoord(mul(float4(worldPos, 1), TESR_FlashLightViewProjTransform));
	float isShadow = tex2D(TESR_RenderedBuffer, IN.UVCoord);

	float lightTexture = tex2D(TESR_SpotLightTexture, lightSpaceCoord.xy).r;

	float sunLuma = 1 / max(0.05, luma(TESR_SunColor));
    float3 lightColor = TESR_SpotLightColor.rgb * TESR_SpotLightColor.w * sunLuma;
	
	float angleCosMax = cos(radians(TESR_SpotLightDirection.w));
	float angleCosMin = cos(radians(TESR_SpotLightDirection.w * 0.5));
	float cone = pow(invlerps(angleCosMax, angleCosMin, shades(lightDir, lightVector * -1)), 2.0);

    float3 light = (diffuse + specular) * lightColor * cone * atten * lightTexture * isShadow;


	// if (lightSpaceCoord.x > 0.0 && lightSpaceCoord.x < 1.0 && lightSpaceCoord.y > 0.0 && lightSpaceCoord.y < 1.0) return float4(light.xxx, 1);
	// color = displayBuffer(color, IN.UVCoord, float2(0.7, 0.15), float2(0.2, 0.2), TESR_ShadowSpotlightBuffer0);

    // return delinearize(color);
    return float4(light, 1);
}


// simple local average without weights. Use scaleFactor to only blur a portion of the screen starting from the top left corner
float ProjectedVisibility(float2 uv, float distance) {
	if (frac(TESR_FlashlightProjected.w * 0.5) < 0.25) return 1.0;	// w: 1 shadow map valid, + 2 outdoors
	const float texel = TESR_FlashlightProjected.z;
	uv = clamp(uv, texel, 1.0 - texel);
	float receiver = distance - (0.0015 + 0.01 * distance);
	float lit = 0.0;
	[unroll]
	for (int x = 0; x < 2; ++x) {
		[unroll]
		for (int y = 0; y < 2; ++y) {
			float2 tap = uv + (float2(x, y) - 0.5) * texel;
			float caster = tex2Dlod(TESR_ShadowSpotlightBuffer0, float4(tap, 0, 0)).r;
			lit += caster >= receiver ? 0.25 : 0.0;
		}
	}
	return lit;
}

// What the surface itself looks like, from a frame that holds lit colours only. Its own pattern and hue: the pixel divided by the
// light around it (the average of nearby pixels at about the same distance). How light or dark the material is as a whole: that
// average divided by the light falling there, which outdoors is the weather's ambient light, or more where lamps shine (judged
// from the wider surroundings). So asphalt stays darker than plaster in the beam instead of both turning the same grey.
float3 SurfaceColor(float2 uv, float depth, float3 own, bool outdoors) {
	static const float2 ring[12] = {
		float2(1.0, 0.0), float2(0.5, 0.87), float2(-0.5, 0.87), float2(-1.0, 0.0), float2(-0.5, -0.87), float2(0.5, -0.87),
		float2(2.17, 1.25), float2(0.0, 2.5), float2(-2.17, 1.25), float2(-2.17, -1.25), float2(0.0, -2.5), float2(2.17, -1.25) };
	const float2 scale = float2(0.012 * TESR_ReciprocalResolution.x / TESR_ReciprocalResolution.y, 0.012);
	float3 nearColor = own;
	float nearWeight = 1.0, wide = luma(own), wideWeight = 1.0;
	[unroll]
	for (int i = 0; i < 12; ++i) {
		float2 at = saturate(uv + ring[i] * scale);
		float3 color = max(0.0, linearize(tex2Dlod(TESR_SourceBuffer, float4(at, 0, 0))).rgb);
		float weight = saturate(1.5 - abs(readDepthLod(at) - depth) / (depth * 0.06 + 4.0));
		nearColor += color * weight;
		nearWeight += weight;
		// a lit window or sign is not light on the surfaces around it
		wide += min(luma(color), 0.1);
		wideWeight += 1.0;
	}
	nearColor /= nearWeight;
	wide /= wideWeight;
	// Only keeps the division safe. It was 0.0002, more than a dark night's whole picture holds: there every surface came out
	// with the same flat pattern.
	const float floorLight = 0.000004;
	float near = luma(nearColor) + floorLight;
	float3 pattern = (own + floorLight) / near;
	float3 ambient = max(linearize(TESR_SunAmbient).rgb, 0.0001);
	float falling = outdoors ? luma(ambient) * 0.5 : 0.0;	// about what a surface gets of it (PBR ambient scale, facing)
	float lamps = wide * 4.0;	// surroundings of average brightness: a quarter of the light comes back
	float material = clamp(near / max(max(falling, lamps), floorLight), 0.12, 0.5);
	// the hue still has the light's own colour in it: the ambient light's, or under a coloured lamp part of the local colour
	float3 tint = clamp(ambient / luma(ambient), 0.6, 1.6);
	float3 localTint = clamp((nearColor + floorLight) / near, 0.6, 1.6);
	if (!outdoors) tint = 1.0;
	// At least a third from the place itself: on a night whose ground is less blue than its ambient light, dividing by the ambient
	// hue alone turned a white beam yellow.
	tint = lerp(tint, localTint, max(0.35, 0.6 * saturate(lamps / max(falling, floorLight) * 0.25 - 0.5)));
	pattern = min(pattern / tint, 3.0);
	// the frame's own pattern is flattened by fog and even night light; a lamp beside the eye shows more of it
	return pattern * pow(max(luma(pattern), 0.001), 0.4) * material;
}

float4 ProjectedBeam(VSOUT IN) : COLOR0 {
	float4 scene = tex2D(TESR_SourceBuffer, IN.UVCoord);
	float depth = readDepth(IN.UVCoord);
	float range = TESR_SpotLightPosition.w;
	if (!(depth > 0.0 && depth < farZ * 0.999 && range > 0.1)) return scene;
	float3 receiver = TESR_CameraPosition.xyz + toWorld(IN.UVCoord) * depth;
	float3 fromLight = receiver - TESR_SpotLightPosition.xyz;
	float distance = length(fromLight);
	if (!(distance > 0.0001 && distance < range)) return scene;
	float3 ray = fromLight / distance;
	float alignment = dot(TESR_SpotLightDirection.xyz, ray);
	float angle = radians(clamp(TESR_SpotLightDirection.w, 0.5, 89.0));
	float cone = smoothstep(cos(angle), cos(angle * 0.60), alignment);
	float4 clip = mul(float4(receiver, 1.0), TESR_FlashLightViewProjTransform);
	if (!(cone > 0.0 && clip.w > 0.0)) return scene;
	float2 uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
	if (any(uv < 0.0) || any(uv > 1.0)) return scene;
	float normalized = distance / range;
	float attenuation = (1.0 - normalized * normalized) * (1.0 - normalized * normalized);
	// Rough surfaces send light back toward the lamp, and the eye is next to the lamp: ground seen at a low angle is far brighter
	// than its angle to the beam alone says (Oren-Nayar for light and eye in the same direction). Without it roads stayed black.
	float facing = saturate(dot(GetWorldNormal(IN.UVCoord), -ray));
	float diffuse = max(facing * 0.8 + 0.35 * (1.0 - facing * facing) * saturate(facing * 8.0), TESR_FlashlightProjected.y);
	// a bright middle that falls off to a dim rim: an evenly lit disc only looked like a brighter, flatter patch of the picture
	float cookie = 0.3 + exp(-20.0 * dot(uv - 0.5, uv - 0.5));
	float3 light = max(0.0, TESR_SpotLightColor.rgb * TESR_SpotLightColor.w) * 0.6 * TESR_FlashlightProjected.x;
	scene = linearize(scene);
	float3 own = max(0.0, scene.rgb);
	// Where lamps already light a place the beam's fixed amount could not be seen at all: there it adds at least half of what is
	// there, up to half the beam's strength (so it still fades out in daylight).
	float3 added = max(light * SurfaceColor(IN.UVCoord, depth, own, TESR_FlashlightProjected.w > 1.5), min(own * 0.5, light * 0.5));
	scene.rgb += added * (cone * attenuation * diffuse * cookie * ProjectedVisibility(uv, normalized));
	return delinearize(scene);
}

float4 BoxBlurMin (VSOUT IN, uniform sampler2D buffer, uniform float scaleFactor) :COLOR0
{
	float2 io = float2(-1, 1) * 0.5;
	clip((IN.UVCoord <= scaleFactor) - 1);

	float2 maxuv = scaleFactor - 1.5 * TESR_ReciprocalResolution.xy;
	float4 color = tex2D(buffer, IN.UVCoord);
	color = min(color, tex2D(buffer, min(IN.UVCoord + io.xx * TESR_ReciprocalResolution.xy, maxuv)));
	color = min(color, tex2D(buffer, min(IN.UVCoord + io.xy * TESR_ReciprocalResolution.xy, maxuv)));
	color = min(color, tex2D(buffer, min(IN.UVCoord + io.yx * TESR_ReciprocalResolution.xy, maxuv)));
	color = min(color, tex2D(buffer, min(IN.UVCoord + io.yy * TESR_ReciprocalResolution.xy, maxuv)));

	return color;
	// return float4(color.rgb/= 5, 1);
}


// simple local average without weights. Use scaleFactor to only blur a portion of the screen starting from the top left corner
float4 BoxBlurAvg (VSOUT IN, uniform sampler2D buffer, uniform float scaleFactor) :COLOR0
{
	float2 io = float2(-1, 1) * 0.5;
	clip((IN.UVCoord <= scaleFactor) - 1);

	float2 maxuv = scaleFactor - 1.5 * TESR_ReciprocalResolution.xy;
	float4 color = tex2D(buffer, IN.UVCoord);
	color += tex2D(buffer, min(IN.UVCoord + io.xx * TESR_ReciprocalResolution.xy, maxuv));
	color += tex2D(buffer, min(IN.UVCoord + io.xy * TESR_ReciprocalResolution.xy, maxuv));
	color += tex2D(buffer, min(IN.UVCoord + io.yx * TESR_ReciprocalResolution.xy, maxuv));
	color += tex2D(buffer, min(IN.UVCoord + io.yy * TESR_ReciprocalResolution.xy, maxuv));

	// return color;
	return float4(color.rgb/= 5, 1);
}


float4 Combine (VSOUT IN) : COLOR0
{
	float4 color = linearize(tex2D(TESR_SourceBuffer, IN.UVCoord));
	float4 light = tex2D(TESR_RenderedBuffer, IN.UVCoord);

	color.rgb += color.rgb * max(0.0, luma(exp(-color.rgb * 3.5)) * light.rgb); // modulate light with base color brightness to compensate for the post process aspect

    return delinearize(color);
}

technique {

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 NoShadow();
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Flashlight();
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 BoxBlurMin(TESR_RenderedBuffer, 1.0);
	}
	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 BoxBlurAvg(TESR_RenderedBuffer, 1.0);
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Combine();
	}
}


technique {

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Shadows();
	}
	
	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 DepthBlur(TESR_RenderedBuffer, OffsetMaskH, 1.0, 350, TESR_SpotLightPosition.w * 2);
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 DepthBlur(TESR_RenderedBuffer, OffsetMaskV, 1.0, 350, TESR_SpotLightPosition.w * 2);
	}
	
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Flashlight();
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 BoxBlurMin(TESR_RenderedBuffer, 1.0);
	}
	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 BoxBlurAvg(TESR_RenderedBuffer, 1.0);
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Combine();
	}

}

technique Projected
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ProjectedBeam();
		MinFilter[5] = POINT;
		MagFilter[5] = POINT;
	}
}
