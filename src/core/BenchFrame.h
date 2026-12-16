#pragma once
/*
* DEV ONLY - benchmark frame-time logger (same file in the Boutique bench build and in the Jyggs build).
* Bench::OnFrame() is called once per rendered frame (start of the render hook). Every 10 s it logs
*   [Bench] window <n> <state>: frames <f> avgFPS <x> low1% <x> frameMs avg <x> min <x> max <x>
* from QueryPerformanceCounter deltas. low1% = FPS of the slowest 1% of frames. Bench::SetState(name) labels the
* following windows (called by the script runner's "echo state <name>" line) and restarts the window.
* Renders nothing, makes no D3D calls.
*/
#include <windows.h>
#include <vector>
#include <algorithm>
#include <string>
#include "../base/Logger.h"

namespace Bench {
	struct Data {
		LARGE_INTEGER		Freq = {};
		LARGE_INTEGER		Last = {};
		double				WindowSeconds = 0.0;
		double				MaxMs = 0.0;
		double				MinMs = 1e9;
		std::vector<float>	Ms;
		unsigned			Window = 0;
		std::string			State = "start";
	};
	inline Data& D() { static Data d; return d; }

	inline void Flush(bool aLog) {
		Data& d = D();
		if (aLog && !d.Ms.empty() && d.WindowSeconds > 0.0) {
			std::vector<float> sorted(d.Ms);
			std::sort(sorted.begin(), sorted.end());
			size_t n = sorted.size();
			size_t worst = std::max<size_t>(1, n / 100);
			double worstSum = 0.0;
			for (size_t i = n - worst; i < n; i++) worstSum += sorted[i];
			double worstAvg = worstSum / (double)worst;
			Logger::Log("[Bench] window %u %s: frames %zu avgFPS %.1f low1%% %.1f frameMs avg %.2f min %.2f max %.1f",
				++d.Window, d.State.c_str(), n, (double)n / d.WindowSeconds, worstAvg > 0.0 ? 1000.0 / worstAvg : 0.0,
				d.WindowSeconds * 1000.0 / (double)n, d.MinMs, d.MaxMs);
		}
		if (aLog && d.Ms.size() > 100) {
			// the regular stall (item 11): frames well over the median, with the number of frames between them
			std::vector<float> sorted(d.Ms);
			std::sort(sorted.begin(), sorted.end());
			const float median = sorted[sorted.size() / 2];
			std::string line = "[Bench] spikes (> 1.6 x median " + std::to_string(median).substr(0, 5) + " ms), frame gap:ms ->";
			size_t last = 0; int shown = 0;
			for (size_t i = 0; i < d.Ms.size() && shown < 24; i++) {
				if (d.Ms[i] > median * 1.6f) { line += " " + std::to_string(i - last) + ":" + std::to_string((int)d.Ms[i]); last = i; shown++; }
			}
			Logger::Log("%s", line.c_str());
		}
		d.Ms.clear();
		d.WindowSeconds = 0.0;
		d.MaxMs = 0.0;
		d.MinMs = 1e9;
	}

	inline void SetState(const char* asName) {
		Flush(false);
		D().State = asName ? asName : "";
	}

	inline void OnFrame() {
		Data& d = D();
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		if (!d.Freq.QuadPart) { QueryPerformanceFrequency(&d.Freq); d.Last = now; d.Ms.reserve(4096); return; }
		double ms = (double)(now.QuadPart - d.Last.QuadPart) * 1000.0 / (double)d.Freq.QuadPart;
		d.Last = now;
		d.Ms.push_back((float)ms);
		d.WindowSeconds += ms / 1000.0;
		if (ms > d.MaxMs) d.MaxMs = ms;
		if (ms < d.MinMs) d.MinMs = ms;
		if (d.WindowSeconds >= 10.0) Flush(true);
	}
}
