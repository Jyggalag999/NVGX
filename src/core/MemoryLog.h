#pragma once
/*
* Memory log ([_Main.Main.Profiler] MemoryLog): [Mem] lines in NVGX.log with the game's 32-bit address space (used,
* free, largest free block), NVGX's own C++ heap and a D3D9 texture-memory estimate. Written at startup stages, every
* MemoryLogSeconds, on each cell change and when memory runs low. No hooks or patches: VirtualQuery and counters only.
*/
namespace MemoryLog {
	void Mark(const char* Stage);	// startup stage snapshot, logged with the change since the previous mark
	void Update();					// once per frame, main thread
	void OnSaveLoaded();			// resets the "since the save loaded" baseline
}
