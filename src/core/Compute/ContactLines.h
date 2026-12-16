#pragma once

// The CPU half of Contact.comp: the constant block (std140) and the list of light lines that cross the screen.
// Plain floats, so the compute harness uses the same code.
#include <cmath>

struct ContactConstants {
	float	Project[4], Light[4];
	int		Size[4];
	float	E[2], NearZ, FarZ;
	float	RayLength, Thickness, MaxDepth, MaxPixels;
	float	HardSamples, FadeSamples;
	int		Entries, Lines;
	int		Table[240][4];	// per sector and band: first group, band, sector, first line j
};

// Set E, Light[3] and the table from the view-space direction to the sun (unit) and Project.
inline void ContactLines(ContactConstants& k, const float light[3], int width, int height) {
	// where the direction to the sun lands on screen (homogeneous, pixels), kept at most 60000 pixels from the centre
	const float cx = width * 0.5f, cy = height * 0.5f;
	const float hx = (k.Project[0] * light[2] + k.Project[2] * light[0]) * width - cx * light[2];
	const float hy = (k.Project[1] * light[2] + k.Project[3] * light[1]) * height - cy * light[2];
	const float towards = light[2] >= 0.0f ? 1.0f : -1.0f;
	float w = fabsf(light[2]);
	const float least = (fabsf(hx) > fabsf(hy) ? fabsf(hx) : fabsf(hy)) / 60000.0f;
	if (w < least) w = least;
	if (w < 1.0e-6f) w = 1.0e-6f;
	k.E[0] = cx + hx / (towards * w);
	k.E[1] = cy + hy / (towards * w);
	k.Light[0] = light[0]; k.Light[1] = light[1]; k.Light[2] = light[2]; k.Light[3] = towards;

	k.Entries = k.Lines = 0;
	for (int sector = 0; sector < 4; sector++) {
		const bool yMajor = sector >= 2;
		const float sgn = (sector & 1) ? -1.0f : 1.0f;
		const float major = (float)(yMajor ? height : width), minor = (float)(yMajor ? width : height);
		const float eMaj = yMajor ? k.E[1] : k.E[0], eMin = yMajor ? k.E[0] : k.E[1];
		const float a = sgn * (0.5f - eMaj), b = sgn * (major - 0.5f - eMaj);
		const float dLo = (a < b) ? (a > 0.0f ? a : 0.0f) : (b > 0.0f ? b : 0.0f), dHi = a > b ? a : b;
		if (dHi <= 0.0f) continue;
		for (int band = (int)(dLo / 64.0f); band <= (int)(dHi / 64.0f) && k.Entries < 240; band++) {
			const float nearD = band * 64.0f, farD = nearD + 64.0f, n = floorf(farD * 1.02f) + 1.0f;
			float d0 = nearD > dLo ? nearD : dLo, d1 = farD < dHi ? farD : dHi;
			if (d0 < 0.001f) d0 = 0.001f;
			if (d1 < d0) d1 = d0;
			// the slopes whose lines can hit a pixel row of the screen inside this band
			const float lo0 = (0.5f - eMin) / d0, lo1 = (0.5f - eMin) / d1;
			const float hi0 = (minor - 0.5f - eMin) / d0, hi1 = (minor - 0.5f - eMin) / d1;
			float sLo = lo0 < lo1 ? lo0 : lo1, sHi = hi0 > hi1 ? hi0 : hi1;
			if (sLo < -1.0f) sLo = -1.0f;
			if (sHi > 1.0f) sHi = 1.0f;
			if (sLo > sHi) continue;
			const int first = (int)floorf(sLo * n) - 1, last = (int)ceilf(sHi * n) + 1;
			int* entry = k.Table[k.Entries++];
			entry[0] = k.Lines; entry[1] = band; entry[2] = sector; entry[3] = first;
			k.Lines += last - first + 1;
		}
	}
}
