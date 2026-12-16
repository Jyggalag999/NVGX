#pragma once
// The player's place for log lines (overdraw, shader coverage). Plain header, no game headers.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace Place {
	// The player's place: the cell's name; unnamed interiors by form ID; unnamed exteriors by worldspace and a block of
	// cells (4x4). "" when there is no cell.
	// Fixed game offsets (FalloutNV 1.4.0.525): TESForm::refID 0x0C, TESObjectCELL name 0x1C, flags 0x24 (bit 0 =
	// interior), exterior coordinates 0x48, worldspace 0xC0.
	inline void Name(char* out, size_t size) {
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
				const int block = 4;
				const int x = coords[0] >= 0 ? coords[0] / block : -((-coords[0] + block - 1) / block);
				const int y = coords[1] >= 0 ? coords[1] / block : -((-coords[1] + block - 1) / block);
				_snprintf_s(out, size, _TRUNCATE, "world %08X block %d,%d", *(const uint32_t*)(world + 0x0C), x, y);
			}
			else _snprintf_s(out, size, _TRUNCATE, "cell %08X", *(const uint32_t*)(cell + 0x0C));
		}
		__except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; }
	}
}
