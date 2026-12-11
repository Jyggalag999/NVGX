#pragma once

#include <string>
#include <vector>
#include <utility>
#include "ShaderTemplate.h"

// One shader to load: everything the compile work needs, as plain strings (safe to hand to a worker thread).
struct ShaderJob {
	std::string Root, Name, SubPath, SrcPath, PreprocPath, BinPath, TemplateName;
	std::string KeyPath;			// <BinPath>.key: compiler, profile, defines, compile time and the size/time of every file read (warm launches skip the preprocess)
	bool Effect = false;			// a whole effect (.fx.hlsl, profile fx_2_0) instead of one shader
	char Profile[7] = { 0 };
	std::vector<std::pair<std::string, std::string>> Defines;
	std::string Signature() const;	// source + profile + defines: a queued result is used only when this matches
};

// Result of the thread-safe part of a load (preprocess, cache check, compile, cache write).
struct ShaderWorkResult {
	bool PreprocessOk = false;
	bool CompileNeeded = false;		// not a cache hit
	bool CompileFailed = false;		// d3dcompiler_47 rejected it: the loader retries with D3DX
	bool CacheWritten = false;
	bool KeyHit = false;			// the key matched: no preprocess, binary and text came from the cache
	unsigned CompileMs = 0;			// time of the d3dcompiler_47 compile (0 = none ran)
	std::string PreprocessErrors, CompileErrors;
	std::vector<std::string> Logs;	// printed by the loader on the main thread
	std::vector<char> Source;		// preprocessed text (NUL terminated); empty = read it back from the cache file
	std::vector<char> Code;			// shader bytecode
};

namespace ShaderWork {
	// Builds the job (paths, profile, final define list). Main thread only. False when the .hlsl does not exist.
	bool MakeJob(const char* Name, const char* SubPath, ShaderTemplate Template, ShaderJob& Job);
	// Builds the job for an effect (Effects\<Name>.fx.hlsl, Effects\Cache\<Name>.fx[.hlsl|.key]). False when the .hlsl does not exist.
	bool MakeEffectJob(const char* Name, ShaderJob& Job);
	// Preprocess + cache check + compile. Thread-safe unless Legacy (D3DX, main thread only).
	// KeepSource: leave the preprocessed text in the result even when the cache file has it.
	ShaderWorkResult Run(const ShaderJob& Job, bool Legacy, bool KeepSource);
	bool WriteCache(const ShaderJob& Job, const std::vector<char>& Source, const std::vector<char>& Code);
	bool ReadAll(const std::string& Path, std::vector<char>& Out);
}

namespace ShaderCompileQueue {
	// Every shader the loader will ask for, same rules as the loader (templates x Default/Exteriors/Interiors,
	// own-name .vso/.pso files, own-code subfolders). Used by the splash for its total and by Start().
	unsigned CountJobs();			// number of distinct shaders (cached after the first walk)

	void Start();					// ShaderManager::Initialize: start the workers (no-op when ShaderCompileThreads = 1 or d3dcompiler_47 is missing)
	// Main thread: the queued result for this job (waits, drawing the splash, if a worker is on it; compiles inline if no worker has started it).
	// False = not queued / mismatch: the caller runs ShaderWork::Run itself.
	bool Take(const ShaderJob& Job, ShaderWorkResult& Out);
	void Finish();					// after the first frame: stop and join the workers, log the stats
}
