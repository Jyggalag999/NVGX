#pragma once

#include <string>
#include <vector>
#include <utility>

// Thread-safe HLSL preprocess + compile through the system's d3dcompiler_47.dll (loaded by hand, no link dependency).
// Safe to call from worker threads: no D3DX, no Logger, no device. If the DLL is missing, Available() is false and the
// loader keeps using D3DX on the main thread.
namespace ShaderCompiler {
	bool Available();	// loads the DLL on first call (call once on the main thread before starting workers)

	struct Output {
		bool Ok = false;
		std::vector<char> Data;		// preprocess: text with exactly one trailing NUL; compile: bytecode
		std::string Errors;			// compiler messages (errors and warnings; the X4717 "Effects deprecated" line is dropped)
		std::vector<std::string> Files;	// preprocess: the source and every include it read (full paths)
	};

	// Preprocesses the file with the given defines. #include "x" resolves relative to the including file, then the root.
	Output Preprocess(const std::string& Path, const std::string& IncludeRoot, const std::vector<std::pair<std::string, std::string>>& Defines);
	// Compiles preprocessed text (entry "main"; a profile starting "fx_" compiles a whole effect, no entry).
	Output Compile(const std::vector<char>& Source, const char* Profile, const std::string& SourceName);
}
