#include "ShaderCompiler.h"
#include <windows.h>
#include <fstream>
#include <map>
#include <mutex>

namespace {
	// Same vtable as ID3DXBuffer / ID3DBlob.
	struct IBlob : IUnknown {
		virtual LPVOID STDMETHODCALLTYPE GetBufferPointer() = 0;
		virtual SIZE_T STDMETHODCALLTYPE GetBufferSize() = 0;
	};
	// Same layout as ID3DInclude.
	struct IIncludeHandler {
		virtual HRESULT STDMETHODCALLTYPE Open(int IncludeType, LPCSTR pFileName, LPCVOID pParentData, LPCVOID* ppData, UINT* pBytes) = 0;
		virtual HRESULT STDMETHODCALLTYPE Close(LPCVOID pData) = 0;
	};
	struct Macro { LPCSTR Name; LPCSTR Definition; };

	typedef HRESULT(WINAPI* PreprocessFn)(LPCVOID, SIZE_T, LPCSTR, const Macro*, IIncludeHandler*, IBlob**, IBlob**);
	typedef HRESULT(WINAPI* CompileFn)(LPCVOID, SIZE_T, LPCSTR, const Macro*, IIncludeHandler*, LPCSTR, LPCSTR, UINT, UINT, IBlob**, IBlob**);

	PreprocessFn PreprocessProc = nullptr;
	CompileFn CompileProc = nullptr;
	bool Loaded = false;
	std::once_flag LoadOnce;

	bool ReadAll(const std::string& path, std::vector<char>& out) {
		std::ifstream f(path, std::ios::in | std::ios::binary | std::ios::ate);
		if (!f.is_open()) return false;
		std::streamoff size = f.tellg();
		if (size < 0) return false;
		out.resize((size_t)size);
		f.seekg(0, std::ios::beg);
		if (size) f.read(out.data(), size);
		return true;
	}

	std::string DirOf(const std::string& path) {
		size_t p = path.find_last_of("\\/");
		return p == std::string::npos ? std::string() : path.substr(0, p + 1);
	}

	// Resolves includes next to the file that includes them, then under the shaders root. One instance per Preprocess call.
	class IncludeHandler : public IIncludeHandler {
	public:
		IncludeHandler(const std::string& root, const std::string& mainDir) : Root(root), MainDir(mainDir) {}
		std::vector<std::string> Opened;	// every include file read, in order (for the cache key)
		HRESULT STDMETHODCALLTYPE Open(int, LPCSTR pFileName, LPCVOID pParentData, LPCVOID* ppData, UINT* pBytes) override {
			std::string dir = MainDir;
			auto parent = Files.find(pParentData);
			if (pParentData && parent != Files.end()) dir = parent->second;
			std::string full = dir + pFileName;
			auto data = new std::vector<char>();
			if (!ReadAll(full, *data)) {
				full = Root + pFileName;
				if (!ReadAll(full, *data)) { delete data; return E_FAIL; }
			}
			data->push_back('\0');	// keep a terminator beyond the reported size
			*ppData = data->data();
			*pBytes = (UINT)(data->size() - 1);
			Opened.push_back(full);
			Files[*ppData] = DirOf(full);
			Buffers[*ppData] = data;
			return S_OK;
		}
		HRESULT STDMETHODCALLTYPE Close(LPCVOID pData) override {
			auto b = Buffers.find(pData);
			if (b != Buffers.end()) { delete b->second; Buffers.erase(b); }
			Files.erase(pData);
			return S_OK;
		}
		~IncludeHandler() { for (auto& b : Buffers) delete b.second; }
	private:
		std::string Root, MainDir;
		std::map<LPCVOID, std::string> Files;
		std::map<LPCVOID, std::vector<char>*> Buffers;
	};

	// Drops the "X4717: Effects deprecated" warning d3dcompiler_47 prints once per effect.
	void DropDeprecatedWarning(std::string& text) {
		std::string kept;
		size_t pos = 0;
		while (pos < text.size()) {
			size_t end = text.find('\n', pos);
			if (end == std::string::npos) end = text.size();
			const std::string line = text.substr(pos, end - pos);
			if (line.find("X4717") == std::string::npos) { kept += line; if (end < text.size()) kept += '\n'; }
			pos = end + 1;
		}
		text = kept;
	}

	void Fill(ShaderCompiler::Output& out, HRESULT hr, IBlob* code, IBlob* errors) {
		out.Ok = SUCCEEDED(hr) && code;
		if (errors) {
			out.Errors.assign((const char*)errors->GetBufferPointer(), errors->GetBufferSize());
			DropDeprecatedWarning(out.Errors);
			while (!out.Errors.empty() && (out.Errors.back() == '\0' || out.Errors.back() == '\n')) out.Errors.pop_back();
			errors->Release();
		}
		if (code) {
			if (out.Ok) {
				const char* p = (const char*)code->GetBufferPointer();
				out.Data.assign(p, p + code->GetBufferSize());
			}
			code->Release();
		}
		if (!out.Ok && out.Errors.empty()) out.Errors = "d3dcompiler error 0x" + std::to_string((unsigned)hr);
	}
}

bool ShaderCompiler::Available() {
	std::call_once(LoadOnce, [] {
		char path[MAX_PATH];
		UINT n = GetSystemWow64DirectoryA(path, MAX_PATH);	// 32-bit process: SysWOW64 (or System32 on a 32-bit OS)
		if (!n) n = GetSystemDirectoryA(path, MAX_PATH);
		HMODULE dll = NULL;
		if (n && n < MAX_PATH - 24) {
			strcat_s(path, "\\d3dcompiler_47.dll");
			dll = LoadLibraryA(path);
		}
		if (!dll) return;
		PreprocessProc = (PreprocessFn)GetProcAddress(dll, "D3DPreprocess");
		CompileProc = (CompileFn)GetProcAddress(dll, "D3DCompile");
		Loaded = PreprocessProc && CompileProc;
	});
	return Loaded;
}

ShaderCompiler::Output ShaderCompiler::Preprocess(const std::string& Path, const std::string& IncludeRoot, const std::vector<std::pair<std::string, std::string>>& Defines) {
	Output out;
	std::vector<char> src;
	if (!Available() || !ReadAll(Path, src)) { out.Errors = "cannot read " + Path; return out; }
	std::vector<Macro> macros;
	for (auto& d : Defines) macros.push_back({ d.first.c_str(), d.second.c_str() });
	macros.push_back({ nullptr, nullptr });
	IncludeHandler handler(IncludeRoot, DirOf(Path));
	IBlob* code = nullptr; IBlob* errors = nullptr;
	HRESULT hr = PreprocessProc(src.data(), src.size(), Path.c_str(), macros.data(), &handler, &code, &errors);
	Fill(out, hr, code, errors);
	if (out.Ok) {
		while (!out.Data.empty() && out.Data.back() == '\0') out.Data.pop_back();
		out.Data.push_back('\0');
		out.Files.push_back(Path);
		out.Files.insert(out.Files.end(), handler.Opened.begin(), handler.Opened.end());
	}
	return out;
}

ShaderCompiler::Output ShaderCompiler::Compile(const std::vector<char>& Source, const char* Profile, const std::string& SourceName) {
	Output out;
	if (!Available()) { out.Errors = "d3dcompiler_47 not available"; return out; }
	size_t len = Source.size();
	while (len && Source[len - 1] == '\0') len--;
	IBlob* code = nullptr; IBlob* errors = nullptr;
	const char* entry = strncmp(Profile, "fx_", 3) ? "main" : nullptr;	// effects have no entry point
	HRESULT hr = CompileProc(Source.data(), len, SourceName.c_str(), nullptr, nullptr, entry, Profile, 0, 0, &code, &errors);
	Fill(out, hr, code, errors);
	return out;
}
