// Blood on bare first-person hands ([Shaders.HandBlood]): a cut-down Includes/HandBlood.hlsl for the skin shaders, which are
// ps_2_a (c0-c31, no dynamic branching): spots only, no runs, no raised beads. c16-c17 are written by HandBlood::OnBind for
// every skin pass, zero for anything that is not first-person.
#ifndef HANDBLOODSKIN_INCLUDED
#define HANDBLOODSKIN_INCLUDED

#if HAND_BLOOD

float4 HandBloodDraw : register(c16);	// x amount, y wetness, z cell size, w seed
float4 HandBloodColor : register(c17);	// rgb colour

// one spot in some cells, shown when the amount passes the cell's threshold. x spot x, y spot y, z size, w threshold
float HandBloodSkinLayer(float2 p, float fill, float size, float soft) {
	float2 cell = floor(p) + HandBloodDraw.w;
	float4 h = frac(cell.xyxy * float4(0.1031, 0.1030, 0.0973, 0.1099));
	h += dot(h, h.wzxy + 33.33);
	h = frac((h.xxyz + h.yzzw) * h.zywx);
	float r = size * (0.5 + h.z * h.z);
	float2 d = frac(p) - 0.5 - (h.xy - 0.5) * (1.0 - 2.0 * r);
	return saturate((r - length(d)) / soft + 0.5) * saturate((HandBloodDraw.x * fill - h.w) * 8.0);
}

// 0..1: how much blood is on this pixel. The skin shaders have no position, so the cells are fixed to the texture.
float HandBloodSkinCover(float2 uv) {
	float2 p = uv * (48.0 / max(HandBloodDraw.z, 0.05));
	float soft = max(length(fwidth(p)), 0.01);	// edge width
	float cover = HandBloodSkinLayer(p * 3.0, 0.75, 0.08, soft * 3.0);	// specks
	return max(cover, HandBloodSkinLayer(p, 0.5, 0.17, soft));	// spots
}

float3 HandBloodSkinAlbedo(float3 albedo, float cover) {
	float3 blood = HandBloodColor.rgb * lerp(float3(0.55, 0.5, 0.5), float3(1.0, 1.0, 1.0), HandBloodDraw.y);
	return lerp(albedo, blood, cover);
}

#endif
#endif
