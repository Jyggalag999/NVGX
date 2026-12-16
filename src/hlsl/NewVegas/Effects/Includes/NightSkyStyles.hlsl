// The night sky styles 6-11 (FantasySky). Shared by the game's bake (FantasySky.fx.hlsl) and the offline preview
// (tools/SkyPreview/nightsky.fx). Before including: SkyNoise.hlsl, Fbm(p, octaves), PI, DEG, PHOTO_SPIKE, the
// sampler PhotoData (point, clamp) and NightSkyPhoto.hlsl. Style 6 works in the galactic frame (x to the galactic
// centre, z to the north galactic pole); 7-11 in a horizon frame (x east, y north, z up), their feature due north.

float Ridged(float3 p, int octaves) { return 1.0f - abs(Fbm(p, octaves) * 2.0f - 1.0f); }
float3 Warp3(float3 p, int octaves) { return float3(Fbm(p + 3.1f, octaves), Fbm(p + 19.7f, octaves), Fbm(p + 41.2f, octaves)) - 0.5f; }
float Sq(float x) { return x * x; }
float Gauss(float x) { return exp(-x * x); }
float P(float x, float e) { return pow(max(x, 1e-6f), e); }

float3 LB(float l, float b) { return float3(cos(b * DEG) * cos(l * DEG), cos(b * DEG) * sin(l * DEG), sin(b * DEG)); }
// angle (deg) from a direction, stretched: a patch of half sizes (along l, along b)
float Patch(float l, float b, float l0, float b0, float sl, float sb) {
	float dl = l - l0; dl -= 360.0f * floor((dl + 180.0f) / 360.0f);
	return exp(-Sq(dl * cos(b * DEG) / sl) - Sq((b - b0) / sb));
}

struct Sky { float3 rgb; float crowd; float3 trans; };	// trans: what gets through the dust (dims the stars)

// ---------------------------------------------------------------------------------------------------- 6: real Milky Way
Sky MilkyWay(float3 g) {
	Sky s;
	const float l = atan2(g.y, g.x) / DEG, b = asin(clamp(g.z, -1.0f, 1.0f)) / DEG;
	const float3 wob = Warp3(g * 5.0f, 4);
	const float wb = b + wob.z * 7.0f;				// ragged edges
	const float wl = l + wob.x * 14.0f;

	const float centre = Gauss(l / 55.0f);
	// disc: a thin bright part and a wide faint one, both fading to the anticentre
	const float along = 0.22f + 0.78f * centre + 0.22f * Gauss((l - 78.0f) / 16.0f) + 0.25f * Gauss((l + 75.0f) / 20.0f);
	float light = along * (0.75f * exp(-Sq(wb / (4.5f + 4.0f * centre))) + 0.25f * exp(-abs(wb) / (10.0f + 6.0f * centre)));
	// star clouds: mottling at two sizes, and the named ones
	const float mot = Fbm(g * 16.0f + wob * 4.0f, 5);
	const float grain = Fbm(g * 70.0f + wob * 6.0f, 4);
	light *= 0.25f + 1.8f * smoothstep(0.32f, 0.72f, mot) + 1.0f * (grain - 0.5f);
	const float clouds = 0.9f * Patch(wl, wb, 4.0f, -4.0f, 8.0f, 3.5f)		// Sagittarius
		+ 0.55f * Patch(wl, wb, 27.0f, -3.0f, 5.0f, 3.5f)					// Scutum
		+ 0.45f * Patch(wl, wb, 76.0f, 1.5f, 9.0f, 4.0f)					// Cygnus
		+ 0.25f * Patch(wl, wb, -73.0f, -1.0f, 10.0f, 3.0f)				// Carina
		+ 0.18f * Patch(wl, wb, 122.0f, 0.0f, 16.0f, 4.0f);				// Cassiopeia
	light += clouds * (0.4f + 1.6f * grain) * 1.25f;
	const float bulge = exp(-Sq(wl / 13.0f) - Sq(wb / 8.0f));
	const float3 disc = lerp(float3(0.62f, 0.72f, 1.0f), float3(1.0f, 0.86f, 0.68f), Gauss(l / 75.0f));
	float3 col = disc * light * 0.046f + float3(1.0f, 0.76f, 0.48f) * bulge * (0.6f + 0.8f * grain) * 0.062f;

	// dust: the Great Rift from Cygnus to the centre, fine lanes along the whole plane, the Ophiuchus streamers
	const float3 gs = float3(g.x, g.y, g.z * 2.6f);			// stretched along the plane
	const float3 dw = Warp3(gs * 7.0f + 31.0f, 4);
	const float lanes = smoothstep(0.42f, 0.70f, Fbm(gs * 11.0f + dw * 2.5f, 6));
	const float fineDust = smoothstep(0.55f, 0.80f, Ridged(gs * 27.0f + dw * 5.0f, 4));
	const float db = b + dw.z * 6.0f;
	const float window = smoothstep(-18.0f, -2.0f, l) * (1.0f - smoothstep(70.0f, 92.0f, l));
	const float rift = window * Gauss((db - (0.6f + 2.6f * sin(saturate(l / 80.0f) * PI))) / (2.0f + 1.2f * Gauss((l - 25.0f) / 30.0f)));
	float tau = rift * (0.75f + 0.9f * lanes);
	tau += Gauss(db / (3.0f + 2.0f * centre)) * (lanes * 1.0f + fineDust * 0.55f);
	tau = min(tau, 2.2f);
	tau += Patch(wl, wb, -5.0f, 9.0f, 12.0f, 5.0f) * lanes * 2.0f;			// Pipe / rho Ophiuchi
	tau += Patch(wl, wb, 0.0f, 1.0f, 9.0f, 2.0f) * (0.1f + 0.4f * lanes);			// the dark band across the bulge
	tau += Patch(wl, wb, -57.0f, -1.0f, 4.0f, 3.0f) * 1.8f;				// Coalsack
	const float3 trans = exp(-tau * float3(0.80f, 1.0f, 1.28f));
	col *= trans;

	// small things: the Lagoon and North America nebulae, Andromeda, the Magellanic Clouds
	col += float3(1.0f, 0.38f, 0.45f) * (Patch(wl, wb, 6.0f, -1.2f, 0.8f, 0.5f) * 0.035f + Patch(l, b, 85.5f, -1.0f, 1.6f, 1.2f) * (0.2f + grain) * 0.018f);
	const float3 m31 = LB(121.2f, -21.6f), mr = normalize(cross(m31, float3(0.3f, 0.2f, 0.93f))), mu = cross(mr, m31);
	if (dot(g, m31) > 0.9f) {
		const float2 q = float2(dot(g, mr), dot(g, mu)) / DEG;
		col += float3(0.85f, 0.82f, 0.80f) * (exp(-length(q * float2(1.0f / 1.1f, 1.0f / 0.35f))) * 0.030f + Gauss(length(q) / 0.22f) * 0.040f);
	}
	col += float3(0.70f, 0.76f, 0.90f) * (Patch(wl, wb, -80.0f, -33.0f, 3.5f, 2.8f) * 0.022f + Patch(wl, wb, -57.0f, -44.0f, 1.8f, 1.2f) * 0.016f) * (0.4f + 1.2f * grain);

	s.rgb = col + float3(0.0016f, 0.0021f, 0.0046f);
	s.crowd = saturate(light * 0.75f + bulge * 0.4f);
	s.trans = trans;
	return s;
}

// ---------------------------------------------------------------------------------------------- horizon frame helpers
float2 AzEl(float3 d) { return float2(atan2(d.x, d.y), asin(clamp(d.z, -1.0f, 1.0f))) / DEG; }

// ------------------------------------------------------------------------------ 7-9: traced from the reference photos

// each picture hangs due north: x = width and y = height in degrees, z = elevation of its top edge
float3 PicFrame(int style) {
	return style == 7 ? float3(54.0f * PILLAR_ASPECT, 54.0f, 49.0f) : style == 8 ? float3(62.0f * CLIFF_ASPECT, 62.0f, 52.0f)
		: float3(60.0f * LAGOON_ASPECT, 60.0f, 58.0f);
}
// direction -> picture coordinates in units of the picture's height (x 0..aspect, y 0 at the top)
float2 Pic(float3 d, int style) {
	const float3 f = PicFrame(style);
	const float2 q = AzEl(d);
	return float2(q.x + f.x * 0.5f, f.z - q.y) / f.y;
}

float SegDist(float2 p, float4 s) {
	const float2 e = s.zw - s.xy, w = p - s.xy;
	return length(w - e * saturate(dot(w, e) / max(dot(e, e), 1e-6f)));
}

// a bright star with diffraction spikes, at distance q (picture units) from it
float3 BigStar(float2 q, float m, float3 tint, int arms) {
	if (dot(q, q) > 0.02f) return 0.0f;
	const float r = length(q);
	float spikes = 0.0f;
	for (int k = 0; k < arms; k++) {
		const float a = arms == 2 ? 0.785398f + k * 1.570796f : 1.570796f + k * 1.047198f;
		const float2 dir = float2(cos(a), sin(a));
		spikes += exp(-abs(dot(q, float2(-dir.y, dir.x))) / PHOTO_SPIKE) * exp(-abs(dot(q, dir)) / (0.030f * m * m + 0.004f));
	}
	return tint * m * (Gauss(r / (0.0034f + 0.003f * m)) * 1.6f + Gauss(r / (0.014f * m)) * 0.16f + spikes * 0.30f);
}

// signed distance to the columns, negative inside
float PillarSd(float2 p) {
	float d = dot(p - PillarOutline(0), p - PillarOutline(0)), sn = 1.0f;
	for (int i = 0, j = PILLAR_VERTS - 1; i < PILLAR_VERTS; j = i, i++) {
		const float2 e = PillarOutline(j) - PillarOutline(i), w = p - PillarOutline(i);
		const float2 b = w - e * saturate(dot(w, e) / dot(e, e));
		d = min(d, dot(b, b));
		const bool3 c = bool3(p.y >= PillarOutline(i).y, p.y < PillarOutline(j).y, e.x * w.y > e.y * w.x);
		if (all(c) || all(!c)) sn = -sn;
	}
	return sn * sqrt(d);
}

Sky PillarSky(float3 d) {
	Sky s;
	[branch] if (any(abs(Pic(d, 7) - float2(PILLAR_ASPECT * 0.5f, 0.5f)) > float2(PILLAR_ASPECT * 0.5f + 0.45f, 0.95f))) {
		s.rgb = float3(0.0030f, 0.0028f, 0.0075f) * 0.85f; s.crowd = 0.15f; s.trans = 1.0f;
		return s;
	}
	const float3 w1 = Warp3(d * 24.0f, 4), w2 = Warp3(d * 75.0f + 7.0f, 3);
	const float2 p = Pic(d, 7);
	const float2 q = p + w1.xy * 0.030f + w2.xy * 0.012f;		// ragged edges
	const float2 r = p + w1.xy * 0.09f;

	float3 sky = 0.0f, body = 0.0f;
	float ws = 0.0f, wb = 0.0f;
	for (int i = 0; i < PILLARSKYP_N; i++) {
		const float2 o = r - PillarSkyPAt(i);
		const float w = exp(-dot(o, o) / 0.0085f) + 1e-6f;
		sky += PillarSkyPRgb(i) * w; ws += w;
	}
	for (int i = 0; i < PILLARBODY_N; i++) {
		const float2 o = p + w1.xy * 0.05f + w2.xy * 0.02f - PillarBodyAt(i);
		const float w = exp(-dot(o, o) / 0.0022f) + 1e-6f;
		body += PillarBodyRgb(i) * w; wb += w;
	}
	sky /= ws; body /= wb;
	body = pow(max(body, 1e-5f), 1.25f) * 1.35f;
	const float cloud = Fbm(d * 13.0f + w1 * 1.4f, 6);
	sky *= 0.55f + 0.9f * cloud;

	// the grain and hanging strands inside the columns
	const float grain = Fbm(d * 90.0f + w2 * 1.2f, 4);
	const float strand = Fbm(float3(d.x * 48.0f, d.y * 48.0f, d.z * 13.0f) + w1 * 2.2f, 6);
	const float knots = Fbm(d * 17.0f + w1 * 1.5f, 6);
	body *= (0.55f + 0.75f * smoothstep(0.30f, 0.72f, strand)) * (0.82f + 0.36f * grain) * (0.25f + 1.25f * smoothstep(0.30f, 0.68f, knots));
	// the dense dark cores of the columns
	body *= 1.0f - 0.55f * Gauss(length((p - float2(0.50f, 0.64f)) * float2(1.6f, 0.75f)) / 0.11f) - 0.6f * Gauss(length((p - float2(0.665f, 0.50f)) * float2(1.5f, 0.6f)) / 0.06f);

	const float sd = PillarSd(q);
	const float inside = smoothstep(0.004f, -0.004f, sd);
	const float toward = saturate((PillarSd(q + float2(0.004f, -0.012f)) - sd) / 0.012f);		// 1 where the edge faces the light above
	const float lit = toward * saturate(1.25f - p.y);
	// halo of glowing gas round the heads
	const float out_ = max(sd, 0.0f);
	const float head = Gauss((p.y - 0.25f) / 0.28f);
	sky += float3(0.05f, 0.25f, 0.30f) * exp(-out_ / 0.028f) * head * (0.4f + cloud);
	sky += float3(0.30f, 0.34f, 0.20f) * exp(-out_ / 0.008f) * lit * (0.3f + 1.4f * grain);
	float3 col = lerp(sky, body, inside);
	const float3 rim = lerp(float3(0.80f, 0.62f, 0.14f), float3(0.62f, 0.70f, 0.42f), saturate(1.0f - p.y * 2.2f));
	col += rim * exp(-abs(sd) / 0.0035f) * (0.06f + lit) * (0.2f + 1.5f * grain);
	col += rim * 0.22f * inside * exp(-max(-sd, 0.0f) / 0.022f) * lit * (0.3f + strand);
	float ledge = 1.0f, above = 0.0f;
	for (int i = 0; i < PILLAR_LEDGES; i++) {
		const float dist = SegDist(q, PillarLedge(i));
		ledge = min(ledge, dist);
	}
	col += float3(0.55f, 0.36f, 0.08f) * (exp(-ledge / 0.0035f) + 0.25f * exp(-ledge / 0.02f)) * (0.15f + 1.6f * grain * grain) * inside;

	// the small dark globules low on the right
	const float2 g1 = (q - float2(0.848f, 0.915f)) * float2(1.6f, 0.6f);
	col *= 1.0f - 0.9f * smoothstep(0.022f, 0.008f, length(g1));

	// stars, and the fade at the picture's edges
	const float2 e = (p - float2(PILLAR_ASPECT * 0.5f, 0.5f)) / float2(PILLAR_ASPECT * 0.5f, 0.5f);
	const float frame = smoothstep(1.55f, 0.75f, length(e * float2(1.0f, 0.85f)) + w1.z * 0.5f);
	col = lerp(float3(0.0030f, 0.0028f, 0.0075f), col, frame);
	for (int i = 0; i < PILLAR_STARS; i++)
		col += BigStar(p - PillarStar(i).xy, PillarStar(i).z, float3(1.0f, 0.55f, 0.36f), 2) * (1.0f - 0.0f * inside);

	s.rgb = col * 0.85f;
	s.crowd = 0.15f;
	s.trans = 1.0f - 0.85f * inside * frame;
	return s;
}

float CliffSd(float2 p) {
	float d = 10.0f, sn = 1.0f;
	for (int i = 0, j = CLIFF_VERTS - 1; i < CLIFF_VERTS; j = i, i++) {
		const float2 e = CliffOutline(j) - CliffOutline(i), w = p - CliffOutline(i);
		const float2 b = w - e * saturate(dot(w, e) / dot(e, e));
		d = min(d, dot(b, b));
		const bool3 c = bool3(p.y >= CliffOutline(i).y, p.y < CliffOutline(j).y, e.x * w.y > e.y * w.x);
		if (all(c) || all(!c)) sn = -sn;
	}
	return sn * sqrt(d);
}

// the colour of a traced grid of palette points at p
#define TRACED_GRID(Name, GX, GY, Xs, Ys, Rgb, sx, sy) \
float3 Name(float2 p) { \
	float3 sum = 0.0f; float total = 0.0f; \
	for (int j = 0; j < GY; j++) { \
		float3 row = 0.0f; float rt = 0.0f; \
		for (int i = 0; i < GX; i++) { const float o = p.x - Xs(i); const float w = exp(-o * o / sx) + 1e-7f; row += Rgb(j * GX + i) * w; rt += w; } \
		const float o = p.y - Ys(j); const float w = exp(-o * o / sy) + 1e-7f; sum += row / rt * w; total += w; \
	} \
	return sum / total; \
}
TRACED_GRID(CliffGrid, CLIFF_GX, CLIFF_GY, CliffGasX, CliffGasY, CliffGasRgb, 0.0052f, 0.0045f)
TRACED_GRID(LagoonGrid, LAGOON_GX, LAGOON_GY, LagoonX, LagoonY, LagoonRgb, 0.0030f, 0.0030f)

Sky CliffSky(float3 d) {
	Sky s;
	[branch] if (any(abs(Pic(d, 8) - float2(CLIFF_ASPECT * 0.5f, 0.5f)) > float2(CLIFF_ASPECT * 0.5f + 0.45f, 0.95f))) {
		s.rgb = float3(0.0025f, 0.0022f, 0.0060f) * 0.85f; s.crowd = 0.0f; s.trans = 1.0f;
		return s;
	}
	const float3 w1 = Warp3(d * 16.0f, 5), w2 = Warp3(d * 55.0f + 5.0f, 4);
	const float2 p = Pic(d, 8);
	const float2 q = p + w1.xy * 0.022f + w2.xy * 0.012f;
	const float sd = CliffSd(q);
	const float below = -sd;
	const float wall = smoothstep(-0.006f, 0.008f, below);

	// blue cavity
	float3 sky = 0.0f;
	float ws = 0.0f;
	for (int i = 0; i < CLIFF_SKY_N; i++) {
		const float2 o = p + w1.xy * 0.08f - CliffSkyAt(i);
		const float w = exp(-dot(o, o) / 0.0120f) + 1e-6f;
		sky += CliffSkyRgb(i) * w; ws += w;
	}
	sky /= ws;
	const float streaks = Fbm(float3(d.x * 55.0f, d.y * 55.0f, d.z * 9.0f) + w1 * 3.0f, 5);
	sky *= 0.55f + 0.9f * streaks;
	sky += float3(0.10f, 0.22f, 0.34f) * exp(-max(sd, 0.0f) / 0.035f) * (0.25f + 1.2f * smoothstep(0.4f, 0.75f, streaks));

	// the gas wall: palette from the photo, flowing detail laid along its diagonal folds
	float3 gas = CliffGrid(p + w1.xy * 0.07f + w2.xy * 0.02f);
	const float3 flow = float3(d.x * 1.0f + d.z * 0.7f, d.y, d.z * 2.4f - d.x * 0.9f);
	const float billow = Fbm(flow * 13.0f + w1 * 1.6f, 7);
	const float wisp = Fbm(float3(flow.x * 46.0f, flow.y * 46.0f, flow.z * 17.0f) + w1 * 2.5f + w2 * 0.6f, 5);
	const float grain = Fbm(d * 130.0f + w2 * 0.8f, 4);
	const float lift = Fbm(flow * 13.0f + w1 * 1.6f + float3(0.0f, 0.0f, 0.55f), 7) - billow;		// relief lit from above
	gas *= (0.55f + 1.0f * smoothstep(0.30f, 0.72f, billow)) * (0.70f + 0.6f * wisp) * (0.82f + 0.36f * grain) * 1.25f;
	gas *= 1.0f + clamp(-lift * 3.0f, -0.45f, 1.0f);
	gas += float3(0.45f, 0.24f, 0.07f) * P(1.0f - abs(wisp * 2.0f - 1.0f), 10.0f) * smoothstep(0.45f, 0.7f, billow) * 0.22f;
	// the dark column hanging left of the middle
	const float2 lane = (q - float2(0.595f, 0.78f)) * float2(1.0f, 0.34f);
	gas *= 1.0f - 0.85f * smoothstep(0.075f, 0.015f, length(lane + w1.xz * 0.04f));

	float3 col = lerp(sky, gas, wall);
	col += float3(0.62f, 0.45f, 0.24f) * exp(-abs(sd) / 0.0045f) * (0.2f + 1.3f * grain) * 0.6f;
	col += float3(0.20f, 0.20f, 0.20f) * exp(-max(sd, 0.0f) / 0.016f) * step(0.0f, sd) * smoothstep(0.4f, 0.8f, streaks);

	const float2 e = (p - float2(CLIFF_ASPECT * 0.5f, 0.5f)) / float2(CLIFF_ASPECT * 0.5f, 0.5f);
	const float frame = smoothstep(1.45f, 0.80f, length(e * float2(1.0f, 0.75f)) + w1.z * 0.4f);
	col = lerp(float3(0.0025f, 0.0022f, 0.0060f), col, frame);
	for (int i = 0; i < CLIFF_STARS; i++) {
		const float3 tint = frac(CliffStar(i).x * 37.0f) < 0.5f ? float3(0.70f, 0.78f, 1.0f) : float3(1.0f, 0.80f, 0.55f);
		col += BigStar(p - CliffStar(i).xy, CliffStar(i).z, tint, 3);
	}

	s.rgb = col * 0.85f;
	s.crowd = 1.6f * frame;
	s.trans = 1.0f - 0.4f * wall * saturate(below * 3.0f);
	return s;
}

Sky EmissionSky(float3 d) {
	Sky s;
	[branch] if (any(abs(Pic(d, 9) - float2(LAGOON_ASPECT * 0.5f, 0.5f)) > float2(LAGOON_ASPECT * 0.5f + 0.45f, 0.95f))) {
		s.rgb = float3(0.0035f, 0.0030f, 0.0070f) * 0.95f; s.crowd = 1.4f; s.trans = 1.0f;
		return s;
	}
	const float3 w1 = Warp3(d * 11.0f, 5), w2 = Warp3(d * 40.0f + 9.0f, 4);
	const float2 p = Pic(d, 9);
	const float2 q = p + w1.xy * 0.030f + w2.xy * 0.011f;
	float3 col = LagoonGrid(p + w1.xy * 0.085f + w2.xy * 0.012f);

	// streaming gas: detail drawn round the bright core
	const float2 core = float2(0.878f, 0.655f);
	const float2 from = q - core;
	const float ang = atan2(from.y, from.x), rad = length(from);
	const float swept = Fbm(float3(cos(ang) * 3.2f, sin(ang) * 3.2f, rad * 26.0f) + w1 * 0.8f, 5);
	const float cloud = Fbm(d * 17.0f + w1 * 1.3f, 7);
	const float grain = Fbm(d * 110.0f + w2 * 0.8f, 4);
	const float bright = smoothstep(0.0f, 0.35f, dot(col, float3(0.3f, 0.5f, 0.2f)));
	col *= (0.65f + 0.7f * smoothstep(0.30f, 0.70f, cloud)) * (0.86f + 0.28f * grain) * 1.2f;
	col *= lerp(1.0f, 0.62f + 0.76f * swept, Gauss(rad / 0.42f) * smoothstep(0.01f, 0.09f, rad));
	col += float3(0.50f, 0.42f, 0.46f) * Gauss(length(from * float2(1.0f, 1.25f) + w2.xy * 0.02f) / 0.055f) * (0.5f + swept);

	float rim = 0.0f, dark = 0.0f;
	for (int i = 0; i < LAGOON_SEGS; i++) {
		const float3 info = LagoonSegInfo(i);
		const float dist = SegDist(q, LagoonSeg(i));
		if (info.x < 0.5f) rim = max(rim, info.y * exp(-dist / (info.z * 0.55f)));
		else dark = max(dark, info.y * 0.75f * smoothstep(info.z * 2.4f, -info.z * 0.6f, dist + (cloud - 0.5f) * info.z * 9.0f + (grain - 0.5f) * info.z * 2.0f));
	}
	for (int i = 0; i < LAGOON_KNOTS; i++) {
		const float dist = length(q - LagoonKnot(i).xy);
		dark = max(dark, LagoonKnot(i).w * smoothstep(LagoonKnot(i).z * 1.2f, LagoonKnot(i).z * 0.4f, dist + (grain - 0.5f) * LagoonKnot(i).z * 1.6f));
	}
	col += float3(0.62f, 0.20f, 0.10f) * rim * smoothstep(0.32f, 0.68f, Fbm(d * 26.0f + w2 * 2.0f, 5)) * (0.4f + 1.6f * grain);
	dark *= 0.35f + 1.3f * smoothstep(0.30f, 0.65f, Fbm(d * 30.0f + w1 * 2.0f, 5));
	col *= exp(-dark * float3(1.3f, 1.8f, 1.9f));
	// soft dark threads wrapping the core
	const float thread = Fbm(float3(cos(ang) * 2.0f, sin(ang) * 2.0f, rad * 52.0f) + w1 * 1.2f, 5);
	col *= 1.0f - 0.30f * smoothstep(0.55f, 0.75f, thread) * bright * Gauss((rad - 0.16f) / 0.22f);

	const float2 e = (p - float2(LAGOON_ASPECT * 0.5f, 0.52f)) / float2(LAGOON_ASPECT * 0.5f, 0.5f);
	const float frame = smoothstep(1.35f, 0.82f, length(e * float2(0.95f, 0.95f)) + w1.z * 0.45f);
	col = lerp(float3(0.0035f, 0.0030f, 0.0070f), col, frame);
	for (int i = 0; i < LAGOON_STARS; i++)
		col += BigStar(p - LagoonStar(i).xy, LagoonStar(i).z, float3(0.68f, 0.75f, 1.0f), 2);

	col *= lerp(1.0f, col / max(dot(col, float3(0.3f, 0.5f, 0.2f)), 0.02f), 0.18f * (1.0f - smoothstep(0.25f, 0.55f, dot(col, float3(0.3f, 0.5f, 0.2f)))));
	s.rgb = col * 0.95f;
	s.crowd = 1.4f;
	s.trans = 1.0f - 0.7f * saturate(dark);
	return s;
}

// -------------------------------------------------------------------------------------------------- 10: Neighbour galaxy
Sky GalaxySky(float3 d) {
	// the faint real band behind it
	Sky s = MilkyWay(normalize(float3(dot(d, float3(0.20f, 0.98f, 0.0f)), dot(d, float3(-0.72f, 0.15f, 0.68f)), dot(d, float3(0.66f, -0.13f, 0.74f)))));
	s.rgb *= 0.45f;
	const float3 c = float3(0.0f, cos(36.0f * DEG), sin(36.0f * DEG));
	const float3 cr = float3(1.0f, 0.0f, 0.0f), cu = cross(cr, c);
	if (dot(d, c) < 0.75f) return s;
	const float2 q0 = float2(dot(d, cr), dot(d, cu)) / dot(d, c) / DEG;
	const float cs = cos(24.0f * DEG), sn = sin(24.0f * DEG);
	const float2 q = float2(cs * q0.x + sn * q0.y, -sn * q0.x + cs * q0.y);
	const float2 disc = float2(q.x, q.y / 0.42f) / 16.0f;		// disc plane, 1 = edge (about 30 degrees across)
	const float r = length(disc), a = atan2(disc.y, disc.x);
	const float3 n3 = float3(disc, 0.3f);
	const float3 w = Warp3(n3 * 4.0f, 4);
	const float wind = 2.0f * a - 7.5f * log(max(r, 0.03f)) + w.x * 3.2f;
	const float arm = P(0.5f + 0.5f * cos(wind), 2.2f);
	const float armDust = P(0.5f + 0.5f * cos(wind + 1.25f), 4.0f);
	const float clump = Fbm(n3 * 14.0f + w * 3.0f, 5);
	const float grain = Fbm(n3 * 55.0f + w * 6.0f, 4);
	const float edge = exp(-P(r / 0.82f, 3.0f));

	float3 col = float3(0.070f, 0.052f, 0.045f) * exp(-r * 3.2f);							// old disc
	col += float3(0.055f, 0.100f, 0.210f) * arm * edge * smoothstep(0.02f, 0.3f, r) * (0.15f + 2.2f * Sq(smoothstep(0.3f, 0.72f, clump))) * (0.4f + 1.2f * grain);
	col += float3(0.45f, 0.10f, 0.20f) * arm * edge * smoothstep(0.64f, 0.78f, Fbm(n3 * 22.0f + 17.0f, 4)) * smoothstep(0.2f, 0.4f, r);	// HII knots
	const float tau = armDust * smoothstep(0.08f, 0.25f, r) * edge * (0.3f + 2.6f * smoothstep(0.35f, 0.7f, clump))
		+ smoothstep(0.55f, 0.75f, Ridged(n3 * 20.0f + w * 6.0f, 4)) * edge * smoothstep(0.1f, 0.3f, r) * 0.6f;
	col *= exp(-tau * float3(0.8f, 1.0f, 1.2f));
	const float core = length(float2(q.x, q.y / 0.68f));										// the bulge is rounder than the disc
	col += float3(0.55f, 0.36f, 0.17f) * exp(-core / 1.5f) * (q.y < 0.0f ? exp(-tau * 0.5f) : 1.0f);
	col += float3(1.0f, 0.85f, 0.60f) * Gauss(core / 0.65f) * 0.45f;
	col += float3(0.40f, 0.34f, 0.28f) * (Gauss(length((q0 - float2(10.5f, -9.0f)) * float2(1.0f, 1.3f)) / 0.9f) * 0.13f + Gauss(length(q0 - float2(-12.0f, 9.5f)) / 0.55f) * 0.11f);	// two companions

	s.rgb = s.rgb * (1.0f - 0.6f * edge) + col;
	s.crowd = max(s.crowd, 0.35f * arm * edge);
	s.trans = min(s.trans, 1.0f);
	return s;
}

// ---------------------------------------------------------------------------------------------------- 11: Galactic heart
Sky HeartSky(float3 d) {
	Sky s;
	// a galactic frame of its own: the centre due north, 5 degrees up, the plane tilted 16 degrees
	const float3 cx = float3(0.0f, cos(11.0f * DEG), sin(11.0f * DEG));
	float3 cy = float3(-1.0f, 0.0f, 0.0f), cz = cross(cx, cy);
	const float ct = cos(16.0f * DEG), st = sin(16.0f * DEG);
	const float3 gy = cy * ct + cz * st, gz = cz * ct - cy * st;
	const float3 g = float3(dot(d, cx), dot(d, gy), dot(d, gz));
	const float l = atan2(g.y, g.x) / DEG, b = asin(clamp(g.z, -1.0f, 1.0f)) / DEG;
	const float3 wob = Warp3(g * 3.5f, 5);
	const float wl = l + wob.x * 12.0f, wb = b + wob.z * 7.0f;

	const float mot = Fbm(g * 9.0f + wob * 2.0f, 6);
	const float grain = Fbm(g * 90.0f + wob * 3.0f, 4);
	const float bulge = exp(-Sq(wl / 30.0f) - Sq(wb / 15.0f));
	const float heart = exp(-Sq(wl / 10.0f) - Sq(wb / 7.5f));
	const float disc = (0.25f + 0.75f * Gauss(l / 100.0f)) * exp(-Sq(wb / 7.5f));
	const float clumps = 0.65f + 0.8f * Sq(smoothstep(0.25f, 0.75f, mot)) + 0.9f * (grain - 0.5f);
	float3 col = float3(0.115f, 0.085f, 0.080f) * disc * clumps;
	col += float3(0.330f, 0.170f, 0.062f) * bulge * clumps;
	col += float3(0.95f, 0.72f, 0.40f) * heart * (0.55f + 0.9f * grain) * 1.05f;
	col += float3(0.030f, 0.050f, 0.120f) * exp(-abs(wb) / 20.0f) * (0.4f + mot) * 0.5f;				// blue halo off the plane

	// thick dust in long lanes
	const float3 gs = float3(g.x, g.y, g.z * 3.0f);
	const float3 dw = Warp3(gs * 4.0f + 31.0f, 4);
	const float lanes = smoothstep(0.30f, 0.80f, Fbm(gs * 7.0f + dw * 1.4f, 7));
	const float fil = smoothstep(0.60f, 0.85f, Ridged(gs * 17.0f + dw * 4.0f, 5));
	const float plane = Gauss((b + dw.z * 11.0f) / 7.0f);
	float tau = plane * (0.8f + lanes * 1.5f + fil * 0.7f);
	tau += Gauss((b - 1.5f + dw.y * 7.0f) / 2.4f) * (0.5f + 1.8f * lanes);					// the main rift
	tau += Gauss(b / 18.0f) * fil * 0.3f;
	const float3 trans = exp(-tau * float3(0.72f, 1.0f, 1.35f));
	col *= trans * 1.6f;
	col += float3(0.45f, 0.08f, 0.10f) * plane * smoothstep(0.66f, 0.80f, Fbm(g * 20.0f + 66.0f, 4)) * trans * 0.4f;

	s.rgb = col + float3(0.0030f, 0.0028f, 0.0060f);
	s.crowd = saturate(bulge * 0.8f + disc * 0.6f);
	s.trans = trans;
	return s;
}

