#include "MemoryLog.h"
#include <malloc.h>
#include <new>
#include <vector>
#include <algorithm>

/*
* NVGX's own C++ heap: operator new/delete replaced for this DLL only (MSVC links the replacement per module, so the
* game and other plugins keep theirs). Each block gets a 16-byte header holding its size, which keeps malloc's
* alignment. Aligned new/delete (align_val_t) are left alone and not counted.
*/
namespace {
	const size_t HeaderSize = 16;
	volatile LONG gHeapBytes = 0;	// fits: a 32-bit process can't hold 2 GB of NVGX allocations
	volatile LONG gHeapPeak = 0;
	volatile LONG gHeapBlocks = 0;

	void* CountedAlloc(size_t Size) {
		if (Size > 0x7FFFFFFF - HeaderSize) return nullptr;
		char* raw = (char*)malloc(Size + HeaderSize);
		if (!raw) return nullptr;
		*(size_t*)raw = Size;
		LONG now = InterlockedExchangeAdd(&gHeapBytes, (LONG)Size) + (LONG)Size;
		InterlockedIncrement(&gHeapBlocks);
		LONG peak = gHeapPeak;
		while (now > peak) {
			LONG seen = InterlockedCompareExchange(&gHeapPeak, now, peak);
			if (seen == peak) break;
			peak = seen;
		}
		return raw + HeaderSize;
	}

	void CountedFree(void* Ptr) {
		if (!Ptr) return;
		char* raw = (char*)Ptr - HeaderSize;
		InterlockedExchangeAdd(&gHeapBytes, -(LONG)*(size_t*)raw);
		InterlockedDecrement(&gHeapBlocks);
		free(raw);
	}

	void* CountedNew(size_t Size) {
		if (Size == 0) Size = 1;
		for (;;) {
			if (void* p = CountedAlloc(Size)) return p;
			std::new_handler handler = std::get_new_handler();
			if (!handler) throw std::bad_alloc();
			handler();
		}
	}
}

void* operator new(size_t Size) { return CountedNew(Size); }
void* operator new[](size_t Size) { return CountedNew(Size); }
void* operator new(size_t Size, const std::nothrow_t&) noexcept { try { return CountedNew(Size); } catch (...) { return nullptr; } }
void* operator new[](size_t Size, const std::nothrow_t&) noexcept { try { return CountedNew(Size); } catch (...) { return nullptr; } }
void operator delete(void* Ptr) noexcept { CountedFree(Ptr); }
void operator delete[](void* Ptr) noexcept { CountedFree(Ptr); }
void operator delete(void* Ptr, size_t) noexcept { CountedFree(Ptr); }
void operator delete[](void* Ptr, size_t) noexcept { CountedFree(Ptr); }
void operator delete(void* Ptr, const std::nothrow_t&) noexcept { CountedFree(Ptr); }
void operator delete[](void* Ptr, const std::nothrow_t&) noexcept { CountedFree(Ptr); }

namespace MemoryLog {
	namespace {
		const double MB = 1024.0 * 1024.0;
		const double LowFreeMB = 400.0;
		const double LowBlockMB = 96.0;
		const double LeakStepMB = 64.0;

		struct Snapshot {
			double freeMB = 0, largestMB = 0, usedMB = 0;
			double privCommitMB = 0, privReserveMB = 0, mappedMB = 0, imageMB = 0;
			double heapMB = 0, heapPeakMB = 0;
			LONG heapBlocks = 0;
			double texMemMB = -1;	// IDirect3DDevice9::GetAvailableTextureMem, -1 = no device yet
		};

		bool gHaveMark = false;
		Snapshot gLastMark;
		ULONGLONG gLastLog = 0;
		void* gLastLocation = nullptr;
		double gBaselineHeapMB = -1;	// NVGX heap right after the save loaded
		double gNextLeakMB = 0;
		bool gLowLogged = false;

		bool Enabled() { return TheSettingManager && TheSettingManager->SettingsMain.Profiler.MemoryLog; }

		Snapshot Take() {
			Snapshot s;
			SYSTEM_INFO si; GetSystemInfo(&si);
			char* addr = (char*)si.lpMinimumApplicationAddress;
			char* end = (char*)si.lpMaximumApplicationAddress;
			MEMORY_BASIC_INFORMATION mbi;
			while (addr < end && VirtualQuery(addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
				double size = (double)mbi.RegionSize / MB;
				if (mbi.State == MEM_FREE) {
					s.freeMB += size;
					if (size > s.largestMB) s.largestMB = size;
				}
				else if (mbi.Type == MEM_IMAGE) s.imageMB += size;
				else if (mbi.Type == MEM_MAPPED) s.mappedMB += size;
				else if (mbi.State == MEM_COMMIT) s.privCommitMB += size;
				else s.privReserveMB += size;
				char* next = (char*)mbi.BaseAddress + mbi.RegionSize;
				if (next <= addr) break;
				addr = next;
			}
			s.usedMB = s.imageMB + s.mappedMB + s.privCommitMB + s.privReserveMB;
			s.heapMB = gHeapBytes / MB;
			s.heapPeakMB = gHeapPeak / MB;
			s.heapBlocks = gHeapBlocks;
			if (TheRenderManager && TheRenderManager->device) s.texMemMB = TheRenderManager->device->GetAvailableTextureMem() / MB;
			return s;
		}

		void LogLine(const char* Label, const Snapshot& s) {
			char tex[48] = "";
			if (s.texMemMB >= 0) snprintf(tex, sizeof(tex), " | D3D texture mem free %.0f MB", s.texMemMB);
			Logger::Log("[Mem] %s: used %.0f MB, free %.0f MB, largest free block %.0f MB | private %.0f MB (+%.0f MB reserved), mapped %.0f MB, DLLs %.0f MB | NVGX heap %.1f MB (peak %.1f, %ld blocks)%s",
				Label, s.usedMB, s.freeMB, s.largestMB, s.privCommitMB, s.privReserveMB, s.mappedMB, s.imageMB, s.heapMB, s.heapPeakMB, (long)s.heapBlocks, tex);
		}

		// Module images summed per DLL, biggest first.
		void LogModules(int Count) {
			struct Mod { void* base; double mb; };
			std::vector<Mod> mods;
			SYSTEM_INFO si; GetSystemInfo(&si);
			char* addr = (char*)si.lpMinimumApplicationAddress;
			char* end = (char*)si.lpMaximumApplicationAddress;
			MEMORY_BASIC_INFORMATION mbi;
			while (addr < end && VirtualQuery(addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
				if (mbi.State != MEM_FREE && mbi.Type == MEM_IMAGE) {
					auto it = std::find_if(mods.begin(), mods.end(), [&](const Mod& m) { return m.base == mbi.AllocationBase; });
					if (it == mods.end()) mods.push_back({ mbi.AllocationBase, mbi.RegionSize / MB });
					else it->mb += mbi.RegionSize / MB;
				}
				char* next = (char*)mbi.BaseAddress + mbi.RegionSize;
				if (next <= addr) break;
				addr = next;
			}
			std::sort(mods.begin(), mods.end(), [](const Mod& a, const Mod& b) { return a.mb > b.mb; });
			for (int i = 0; i < (int)mods.size() && i < Count; i++) {
				char path[MAX_PATH] = "";
				GetModuleFileNameA((HMODULE)mods[i].base, path, MAX_PATH);
				const char* name = strrchr(path, '\\');
				Logger::Log("[Mem]   %6.1f MB  %s", mods[i].mb, name ? name + 1 : path);
			}
		}

		void CheckLow(const Snapshot& s) {
			bool low = s.freeMB < LowFreeMB || s.largestMB < LowBlockMB;
			if (low && !gLowLogged) {
				gLowLogged = true;
				Logger::Log("[Mem] LOW: %.0f MB free, largest free block %.0f MB. The game crashes when a texture or model can't find a free block big enough. Biggest DLLs:", s.freeMB, s.largestMB);
				LogModules(15);
			}
			else if (!low && s.freeMB > LowFreeMB * 1.5 && s.largestMB > LowBlockMB * 1.5) gLowLogged = false;
		}

		void CheckLeak(const Snapshot& s) {
			if (gBaselineHeapMB < 0) return;
			double grown = s.heapMB - gBaselineHeapMB;
			if (grown >= gNextLeakMB) {
				Logger::Log("[Mem] NVGX heap keeps growing: %.1f MB now, %.1f MB right after the save loaded (+%.1f MB, %ld blocks). Please send NVGX.log.",
					s.heapMB, gBaselineHeapMB, grown, (long)s.heapBlocks);
				gNextLeakMB += LeakStepMB;
			}
		}
	}

	void Mark(const char* Stage) {
		if (!Enabled()) return;
		Snapshot s = Take();
		LogLine(Stage, s);
		if (gHaveMark) {
			char tex[64] = "";
			if (s.texMemMB >= 0 && gLastMark.texMemMB >= 0) snprintf(tex, sizeof(tex), ", D3D texture mem %+.0f MB", gLastMark.texMemMB - s.texMemMB);
			Logger::Log("[Mem]   change since previous mark: used %+.0f MB, private %+.0f MB, mapped %+.0f MB, NVGX heap %+.1f MB%s",
				s.usedMB - gLastMark.usedMB, s.privCommitMB - gLastMark.privCommitMB, s.mappedMB - gLastMark.mappedMB, s.heapMB - gLastMark.heapMB, tex);
		}
		gLastMark = s;
		gHaveMark = true;
		CheckLow(s);
	}

	void OnSaveLoaded() {
		if (!Enabled()) return;
		gBaselineHeapMB = gHeapBytes / MB;
		gNextLeakMB = LeakStepMB;
		Mark("save loaded");
	}

	void Update() {
		if (!Enabled()) return;
		ULONGLONG now = GetTickCount64();
		float seconds = TheSettingManager->SettingsMain.Profiler.MemoryLogSeconds;

		TESObjectCELL* cell = Player ? Player->parentCell : nullptr;
		void* location = nullptr;
		if (cell) location = (cell->IsInterior() || !cell->worldSpace) ? (void*)cell : (void*)cell->worldSpace;
		bool moved = location && location != gLastLocation;
		if (location) gLastLocation = location;

		bool timed = seconds > 0.0f && now - gLastLog >= (ULONGLONG)(seconds * 1000.0f);
		if (!moved && !timed) return;
		gLastLog = now;

		Snapshot s = Take();
		char label[160];
		if (moved) {
			const char* n = ((TESForm*)location)->GetEditorName();
			snprintf(label, sizeof(label), "entered %s", n ? n : "(no editor id)");
		}
		else snprintf(label, sizeof(label), "every %.0f s", seconds);
		LogLine(label, s);
		if (gBaselineHeapMB >= 0) Logger::Log("[Mem]   NVGX heap since the save loaded: %+.1f MB", s.heapMB - gBaselineHeapMB);
		CheckLow(s);
		CheckLeak(s);
	}
}
