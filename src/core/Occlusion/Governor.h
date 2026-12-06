#pragma once
// Per-location on/off governor for features that only pay off in some places (occlusion culling, hidden object culling).
// After a location change (and every kHold frames) it switches the feature on and off in blocks and compares each pair of
// neighbouring blocks. The feature is switched off only where it clearly makes frames longer: the mean difference of the
// pairs must exceed both kMinMs and twice its standard error. No clear difference (also under a frame cap, where both
// sides take the same time) leaves it on, as without the governor. One governor probes at a time, so two of them never
// measure each other. Plain header: Occlusion.cpp includes none of our other headers.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>

namespace PerfGov {
	constexpr uint32_t kBlock = 47;          // frames per probe block (not the instancing governor's 60)
	constexpr uint32_t kSettle = 10;         // first frames of a block are not counted (answers need a few frames)
	constexpr uint32_t kMinPairs = 8;        // on/off block pairs before the first decision
	constexpr uint32_t kMaxPairs = 24;       // still unclear after this many: leave the feature on
	constexpr uint32_t kHold = 18000;        // probe again after this many frames in one place
	constexpr uint32_t kExteriorBlock = 4;   // unnamed exterior cells: one "place" per this many cells square
	constexpr double kMinMs = 0.05;          // a difference below this never counts

	inline const void* gProbing = nullptr;   // the governor that is probing (main thread only)

	// The player's place: the cell's name; unnamed interiors by form ID; unnamed exteriors by worldspace and a block of
	// cells, so walking to another part of the wasteland probes again. "" when there is no cell.
	// Fixed game offsets (FalloutNV 1.4.0.525): TESForm::refID 0x0C, TESObjectCELL name 0x1C, flags 0x24 (bit 0 =
	// interior), exterior coordinates 0x48, worldspace 0xC0.
	inline void LocationName(char* out, size_t size) {
		out[0] = 0;
		__try {
			const char* player = *(const char**)0x011DEA3C;
			const char* cell = player ? *(const char* const*)(player + 0x40) : nullptr;
			if (!cell) return;
			const char* name = *(const char* const*)(cell + 0x1C);
			if (name && name[0]) { strncpy_s(out, size, name, _TRUNCATE); return; }
			const int* coords = (cell[0x24] & 1) ? nullptr : *(const int* const*)(cell + 0x48);
			const char* world = coords ? *(const char* const*)(cell + 0xC0) : nullptr;
			if (world) {
				const int block = (int)kExteriorBlock;
				const int x = coords[0] >= 0 ? coords[0] / block : -((-coords[0] + block - 1) / block);
				const int y = coords[1] >= 0 ? coords[1] / block : -((-coords[1] + block - 1) / block);
				_snprintf_s(out, size, _TRUNCATE, "world %08X block %d,%d", *(const uint32_t*)(world + 0x0C), x, y);
			}
			else _snprintf_s(out, size, _TRUNCATE, "cell %08X", *(const uint32_t*)(cell + 0x0C));
		}
		__except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; }
	}

	inline bool InMenuMode() {
		typedef bool(__cdecl* Fn)();
		return ((Fn)0x00702360)();           // Interface::IsInMenuMode
	}

	struct Governor {
		bool off = false;                    // the caller skips the feature's per-frame work while this is set

		void Stop() {
			if (gProbing == this) gProbing = nullptr;
			state = Idle;
			off = false;
			location[0] = 0;
		}

		// Once per frame while the governor setting is on. frameMs: the frame just ended, < 0 when it does not count
		// (menu, no world drawn). True when it has just decided: line then holds the log line.
		bool Step(const char* name, double frameMs, char* line, size_t size) {
			++calls;
			lastMs = frameMs;
			if (frameMs < 0.0 || frameMs > 100.0) ++rejected;
			if (frameMs < 0.0 || frameMs > 100.0) return false;   // menus, loads and stalls neither count nor advance
			if (state == Idle || (frame % 120) == 0) {
				char now[128];
				LocationName(now, sizeof(now));
				if (state == Idle || strcmp(now, location) != 0) {
					strcpy_s(location, now);
					Want();
				}
			}
			if (state == Hold) {
				++frame;
				if (++held >= kHold) Want();
				return false;
			}
			if (state == Waiting) {
				++frame;
				if (!gProbing) Start();
				return false;
			}
			// Probing. The frame just ended ran with the current value of off.
			if ((probe % kBlock) >= kSettle) {
				const int side = off ? 1 : 0;
				sum[side] += frameMs;
				++count[side];
			}
			++frame;
			++probe;
			if ((probe % (2 * kBlock)) == 0 && count[0] && count[1]) {   // one pair done: one on block, one off block
				const double d = sum[0] / count[0] - sum[1] / count[1];
				total[0] += sum[0] / count[0];
				total[1] += sum[1] / count[1];
				++pairs;
				const double delta = d - mean;
				mean += delta / pairs;
				spread += delta * (d - mean);
				sum[0] = sum[1] = 0.0;
				count[0] = count[1] = 0;
				if (pairs >= kMinPairs) {
					const double error = std::sqrt(spread / (pairs - 1) / pairs);
					const double limit = 2.0 * error > kMinMs ? 2.0 * error : kMinMs;
					if (mean > limit || mean < -limit || pairs >= kMaxPairs) {
						off = mean > limit;
						state = Hold;
						held = 0;
						gProbing = nullptr;
						_snprintf_s(line, size, _TRUNCATE, "[Governor] %s loc='%s' frame on %.3f ms off %.3f ms, difference %+.3f +- %.3f ms (%u pairs) -> %s%s",
							name, location, total[0] / pairs, total[1] / pairs, mean, error, pairs, off ? "OFF" : "ON",
							mean > limit || mean < -limit ? "" : " (no clear difference)");
						return true;
					}
				}
			}
			// Blocks run on, off, off, on, so a slow drift in frame time falls on both sides alike.
			const uint32_t slot = (probe / kBlock) & 3u;
			off = slot == 1u || slot == 2u;
			return false;
		}

		// For the developer log: what the governor has seen so far.
		void Describe(char* line, size_t size) const {
			_snprintf_s(line, size, _TRUNCATE, "state %d calls %u rejected %u lastMs %.2f probe %u pairs %u difference %+.3f off=%d probing=%s loc='%s'",
				(int)state, calls, rejected, lastMs, probe, pairs, mean, (int)off, gProbing == this ? "me" : gProbing ? "other" : "none", location);
		}

	private:
		enum State { Idle, Waiting, Probing, Hold };
		State state = Idle;
		char location[128] = {};
		uint32_t frame = 0, probe = 0, held = 0, count[2] = {};
		double sum[2] = {}, total[2] = {};   // current pair; sum of the block means
		uint32_t pairs = 0;
		double mean = 0.0, spread = 0.0;     // running mean and squared spread of the pair differences (on - off)
		uint32_t calls = 0, rejected = 0;
		double lastMs = 0.0;

		void Want() {
			if (gProbing == this) gProbing = nullptr;
			off = false;
			state = Waiting;
			if (!gProbing) Start();
		}

		void Start() {
			gProbing = this;
			state = Probing;
			off = false;
			probe = 0;
			count[0] = count[1] = 0;
			sum[0] = sum[1] = 0.0;
			total[0] = total[1] = 0.0;
			pairs = 0;
			mean = spread = 0.0;
		}
	};
}
