#ifdef NVR_DEV
#include "ShaderCoverage.h"
#include "TestRunner.h"
#include "PlaceName.h"
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
	struct Use {
		std::string Name;
		bool Vertex = false;
		unsigned BindsOurs = 0, BindsGame = 0, DrawsOurs = 0, DrawsGame = 0, BindsSwitched = 0, DrawsSwitched = 0;
		int Last = 0;	// 0 game, 1 ours, 2 switched to the game's on purpose
	};

	struct State {
		std::set<std::string> Created;				// "VS name" / "PS name"
		std::set<std::string> Errors;
		std::set<std::pair<std::string, std::string>> Constants;	// owner, constant
		std::set<std::pair<std::string, std::string>> Unset;		// already reported
		std::map<std::string, Use> Uses;			// "VS name" / "PS name"
		std::unordered_map<const void*, Use*> ByShader;
		Use* CurrentVertex = nullptr;
		Use* CurrentPixel = nullptr;
		unsigned Objects = 0;
		bool Registered = false;
	};
	State& S() { static State s; return s; }

	std::string Clean(const char* text) {	// one line, no separators
		std::string s = text ? text : "";
		for (char& c : s)
			if (c == '\r' || c == '\n' || c == '\t' || c == '|') c = ' ';
		while (!s.empty() && s.back() == ' ') s.pop_back();
		if (s.size() > 400) s.resize(400);
		return s;
	}

	void Register() {
		if (S().Registered) return;
		S().Registered = true;
		TestRunner::Register("shadercov", [](const std::vector<std::string>& args, std::string& message) {
			if (args.empty() || _stricmp(args[0].c_str(), "dump")) { message = "shadercov dump [label]"; return false; }
			const std::string label = args.size() > 1 ? args[1] : "unnamed";
			ShaderCov::Dump(label.c_str());
			message = "dumped " + label;
			return true;
		});
	}

	// The game's own bytecode (the handle it had before ours).
	std::vector<DWORD> Code(const void* Shader, bool Vertex) {
		std::vector<DWORD> code;
		UINT size = 0;
		auto read = [&](auto* handle) {
			if (!handle || FAILED(handle->GetFunction(nullptr, &size)) || size < 4) return;
			code.resize(size / 4);
			if (FAILED(handle->GetFunction(code.data(), &size))) code.clear();
		};
		if (Vertex) read((IDirect3DVertexShader9*)((NiD3DVertexShaderEx*)Shader)->ShaderHandleBackup);
		else read((IDirect3DPixelShader9*)((NiD3DPixelShaderEx*)Shader)->ShaderHandleBackup);
		return code;
	}

	// e.g. "ps_2_0"
	std::string Profile(const std::vector<DWORD>& code, bool Vertex) {
		if (code.empty()) return "?";
		char text[16];
		sprintf_s(text, "%s_%u_%u", Vertex ? "vs" : "ps", (unsigned)((code[0] >> 8) & 0xFF), (unsigned)(code[0] & 0xFF));
		return text;
	}

	// D3DX has faulted once reading a game shader's table (2026-12-13, at startup). Coverage is only a dev log: skip that shader instead.
	// Kept apart from GameConstants because __try cannot share a function with objects that need unwinding.
	bool ConstantTableOf(const DWORD* code, ID3DXConstantTable** table) {
		__try { return SUCCEEDED(D3DXGetShaderConstantTable(code, table)); }
		__except (EXCEPTION_EXECUTE_HANDLER) { return false; }
	}

	// The names in the constant table of the game's own bytecode: what the vanilla shader works with (fog, lights, shadow maps...).
	std::string GameConstants(const std::vector<DWORD>& code) {
		std::string names;
		ID3DXConstantTable* table = nullptr;
		// whole shader only: a version token at the start and the end token at the end
		if (code.size() < 2 || (code[0] >> 16) < 0xFFFE || code.back() != 0x0000FFFF) return names;
		if (!ConstantTableOf(code.data(), &table) || !table) { Logger::Log("[ShaderCov] constant table unreadable"); return names; }
		D3DXCONSTANTTABLE_DESC desc;
		if (SUCCEEDED(table->GetDesc(&desc)))
			for (UINT c = 0; c < desc.Constants; c++) {
				D3DXCONSTANT_DESC d;
				UINT count = 1;
				if (SUCCEEDED(table->GetConstantDesc(table->GetConstant(NULL, c), &d, &count))) names += (names.empty() ? "" : " ") + std::string(d.Name);
			}
		table->Release();
		return names;
	}

	Use* Find(const void* Shader, const char* Name, bool Vertex) {
		if (!Shader || !Name) return nullptr;
		State& s = S();
		auto it = s.ByShader.find(Shader);
		if (it != s.ByShader.end()) return it->second;
		Use& use = s.Uses[std::string(Vertex ? "VS " : "PS ") + Name];
		use.Name = Name;
		use.Vertex = Vertex;
		s.ByShader[Shader] = &use;
		return &use;
	}
}

namespace ShaderCov {

	void Created(const void* Shader, const char* Name, bool Vertex, const char* Collection, bool Enabled, const char* Template, bool HasDefault, bool HasExterior, bool HasInterior) {
		Register();
		if (!Name) return;
		const char* stage = Vertex ? "VS" : "PS";
		if (!S().Created.insert(std::string(stage) + " " + Name).second) return;
		const std::vector<DWORD> code = Code(Shader, Vertex);
		Logger::Log("[ShaderCov] shader|%s|%s|%s|%s|%d|%s|%d|%d|%d", stage, Name, Profile(code, Vertex).c_str(), Collection ? Collection : "-",
			(int)Enabled, Template ? Template : "-", (int)HasDefault, (int)HasExterior, (int)HasInterior);
		Logger::Log("[ShaderCov] game|%s|%s|%s", stage, Name, GameConstants(code).c_str());
		// claimed through a template, but the template's source gave nothing
		if (Collection && Template && !HasDefault && !HasExterior && !HasInterior) Error("template", Name, Template);
	}

	void Loaded(const char* Name, const char* SubPath, const char* Status) {
		Logger::Log("[ShaderCov] load|%s|%s|%s", Name, SubPath ? SubPath : "-", Status);
	}

	void Error(const char* Kind, const char* Name, const char* Detail) {
		const std::string line = std::string(Kind) + "|" + Clean(Name) + "|" + Clean(Detail);
		if (!S().Errors.insert(line).second) return;
		Logger::Log("[ShaderCov] error|%s", line.c_str());
	}

	void Constant(const char* Owner, const char* Name) {
		if (Owner && Name) S().Constants.insert({ Owner, Name });
	}

	void Bound(const void* Vertex, const char* VertexName, bool VertexOurs, const void* Pixel, const char* PixelName, bool PixelOurs, bool Switched) {
		State& s = S();
		s.CurrentVertex = Find(Vertex, VertexName, true);
		s.CurrentPixel = Find(Pixel, PixelName, false);
		auto count = [Switched](Use* u, bool ours) {
			if (!u) return;
			u->Last = ours ? 1 : (Switched ? 2 : 0);
			(u->Last == 1 ? u->BindsOurs : u->Last == 2 ? u->BindsSwitched : u->BindsGame)++;
		};
		count(s.CurrentVertex, VertexOurs);
		count(s.CurrentPixel, PixelOurs);
	}

	void Drawn() {
		State& s = S();
		s.Objects++;
		for (Use* u : { s.CurrentVertex, s.CurrentPixel })
			if (u) (u->Last == 1 ? u->DrawsOurs : u->Last == 2 ? u->DrawsSwitched : u->DrawsGame)++;
	}

	void Dump(const char* Label) {
		State& s = S();
		char cell[128];
		Place::Name(cell, sizeof(cell));
		// menu: the top menu id; anything but none means the world is not being drawn behind it
		Logger::Log("[ShaderCov] dump-begin|%s|%s|%u|menu %u", Label, Clean(cell).c_str(), s.Objects, InterfaceManager ? (unsigned)InterfaceManager->menuStack[0] : 0u);
		for (auto& [key, u] : s.Uses) {
			if (!u.BindsOurs && !u.BindsGame && !u.BindsSwitched) continue;
			Logger::Log("[ShaderCov] use|%s|%s|%u|%u|%u|%u|%u|%u", u.Vertex ? "VS" : "PS", u.Name.c_str(), u.BindsOurs, u.BindsGame, u.DrawsOurs, u.DrawsGame, u.BindsSwitched, u.DrawsSwitched);
			u.BindsOurs = u.BindsGame = u.DrawsOurs = u.DrawsGame = u.BindsSwitched = u.DrawsSwitched = 0;
		}
		s.Objects = 0;
		// constants nobody registered: nothing in NVGX writes them (a script's SetCustomConstant still could)
		for (const auto& c : s.Constants) {
			if (TheShaderManager->ConstantsTable.count(c.second) || !s.Unset.insert(c).second) continue;
			Logger::Log("[ShaderCov] unset|%s|%s", c.first.c_str(), c.second.c_str());
		}
		Logger::Log("[ShaderCov] dump-end|%s|%u constants checked, %u shaders created, %u errors", Label,
			(unsigned)s.Constants.size(), (unsigned)s.Created.size(), (unsigned)s.Errors.size());
	}
}
#endif // NVR_DEV
