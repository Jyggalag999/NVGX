#include "ShaderRecord.h"
#include "OptCounters.h"
#include "ShaderCompiler.h"
#include "ShaderCompileQueue.h"
#ifdef NVR_DEV
#include "ShaderCoverage.h"
#include <algorithm>
#endif
ShaderProgram::ShaderProgram() {

	FloatShaderValues = NULL;
	TextureShaderValues = NULL;
	FloatShaderValuesCount = 0;
	TextureShaderValuesCount = 0;

}

ShaderProgram::~ShaderProgram() {

	delete[] FloatShaderValues;
	delete[] TextureShaderValues;
}


ShaderRecord::ShaderRecord() {

	HasRenderedBuffer = false;
	HasDepthBuffer = false;
	ClearSamplers = true;

}
ShaderRecord::~ShaderRecord() {}

void ShaderProgram::ReportError(HRESULT result) {
	if (result == E_ABORT) Logger::Log("Operation aborted");
	if (result == E_ACCESSDENIED) Logger::Log("Access Denied");
	if (result == E_FAIL) Logger::Log("Operation Failed");
	if (result == E_HANDLE) Logger::Log("Handle invalid");
	if (result == E_INVALIDARG) Logger::Log("Argument invalid");
	if (result == E_NOINTERFACE) Logger::Log("Interface invalid");
	if (result == E_NOTIMPL) Logger::Log("Not implemented");
	if (result == E_OUTOFMEMORY) Logger::Log("Out of memory");
	if (result == E_POINTER) Logger::Log("Invalid pointer");
	if (result == E_UNEXPECTED) Logger::Log("Unexpected fail");
}

/*
* Check for file existence.
*/
bool ShaderProgram::FileExists(const char* path) {
	WIN32_FILE_ATTRIBUTE_DATA attributes = { 0 };
	return GetFileAttributesExA(path, GetFileExInfoStandard, &attributes);
}

/*
* Check if cached preprocessed source exists and matches the current result.
*/
bool ShaderProgram::CheckPreprocessResult(const char* CachedPreprocessPath, ID3DXBuffer* ShaderSource) {
	void* CurrentContent = ShaderSource->GetBufferPointer();
	
	ID3DXBuffer* CachedSource = nullptr;
	void* CachedContent = nullptr;
	
	std::ifstream File(CachedPreprocessPath, std::ios::in | std::ios::ate);
	if (File.is_open()) {
		std::streamoff Size = File.tellg();
		if (Size > 0 && SUCCEEDED(D3DXCreateBuffer(Size, &CachedSource))) {
			File.seekg(0, std::ios::beg);
			CachedContent = CachedSource->GetBufferPointer();
			File.read((char*)CachedContent, Size);
			File.close();
		}
		else {
			File.close();
			return false;
		}
	}
	else {
		return false;
	}

	bool match = false;

	if (CachedContent && CachedSource) {
		if (ShaderSource->GetBufferSize() == CachedSource->GetBufferSize()) {
			match = !memcmp(CurrentContent, CachedContent, ShaderSource->GetBufferSize());
		}
	}

	if (CachedSource) CachedSource->Release();
	return match;
}

/*
Loads the shader by name from a given subfolder (optionally). Shader will be compiled if needed.
@returns the ShaderRecord for this shader.
*/
ShaderRecord* ShaderRecord::LoadShader(const char* Name, const char* SubPath, ShaderTemplate Template) {
	auto timer = TimeLogger();

	ShaderRecord* ShaderProg = NULL;
	ID3DXBuffer* ShaderSource = NULL;
	ID3DXConstantTable* ConstantTable = NULL;
#ifdef NVR_DEV
	bool covCompiled = false;
#endif

	// Job (main thread) -> work (a worker thread if the prewarm queue has it, else here) -> finish (here).
	ShaderJob job;
	if (!ShaderWork::MakeJob(Name, SubPath, Template, job)) return ShaderProg;	// no .hlsl for it

	const bool legacy = !ShaderCompiler::Available();	// no d3dcompiler_47: D3DX on the main thread, as before
	ShaderWorkResult r;
	if (legacy || !ShaderCompileQueue::Take(job, r)) r = ShaderWork::Run(job, legacy, true);

	for (const std::string& line : r.Logs) Logger::Log("%s", line.c_str());
#ifdef NVR_DEV
	if (r.Logs.size()) ShaderCov::Error("binary", Name, job.BinPath.c_str());
#endif

	if (r.PreprocessOk) {
		CompileSplash::Tick(r.CompileNeeded);	// progress screen: one shader handled
#ifdef NVR_DEV
		covCompiled = r.CompileNeeded;
#endif
		if (!r.CompileErrors.empty()) Logger::Log("%s", r.CompileErrors.c_str());

		if (r.CompileFailed && !legacy) {
			// d3dcompiler_47 rejected it: try the old compiler, and say which file so it can be fixed
			Logger::Log("[ShaderCompile] fallback: %s (%s)", Name, job.SrcPath.c_str());
			ID3DXBuffer* Shader = NULL; ID3DXBuffer* Errors = NULL;
			if (r.Source.empty()) ShaderWork::ReadAll(job.PreprocPath, r.Source);
			D3DXCompileShader(r.Source.data(), (UINT)r.Source.size(), NULL, NULL, "main", job.Profile, NULL, &Shader, &Errors, NULL);
			if (Errors) { Logger::Log((char*)Errors->GetBufferPointer()); Errors->Release(); }
			if (Shader) {
				const char* p = (const char*)Shader->GetBufferPointer();
				r.Code.assign(p, p + Shader->GetBufferSize());
				Shader->Release();
				ShaderWork::WriteCache(job, r.Source, r.Code);
				r.CompileFailed = false;
			}
		}
#ifdef NVR_DEV
		if (r.Code.empty()) ShaderCov::Error("compile", Name, !r.CompileErrors.empty() ? r.CompileErrors.c_str() : job.SrcPath.c_str());
#endif
		if (r.CompileNeeded && !r.Code.empty()) {
			if (Template.Name == NULL)
				Logger::Log("Shader compiled: %s", job.BinPath.c_str());
			else
				Logger::Log("Shader compiled: %s using template: %s", job.BinPath.c_str(), job.SrcPath.c_str());
		}

		// the preprocessed text CreateCT reads: kept in the result, or in the cache file the worker wrote
		if (r.Source.empty()) ShaderWork::ReadAll(job.PreprocPath, r.Source);
		if (!r.Source.empty() && SUCCEEDED(D3DXCreateBuffer((UINT)r.Source.size(), &ShaderSource)))
			memcpy(ShaderSource->GetBufferPointer(), r.Source.data(), r.Source.size());

		const void* Function = r.Code.empty() ? NULL : r.Code.data();
		HRESULT get = Function ? D3DXGetShaderConstantTableEx((const DWORD*)Function, D3DXCONSTTABLE_LARGEADDRESSAWARE, &ConstantTable) : E_FAIL;

		if (FAILED(get)) {
			Logger::Log("Encountered an issue getting constant table for %s", Name);
#ifdef NVR_DEV
			ShaderCov::Error("constanttable", Name, job.SrcPath.c_str());
#endif
			ReportError(get);
		}
		else {
			D3DXCONSTANTTABLE_DESC ConstantTableDesc;
			get = ConstantTable->GetDesc(&ConstantTableDesc);
			ReportError(get);

			if (FAILED(get)) {
				Logger::Log("Issues getting constants descriptions for %s", Name);
			}
			else {
				HRESULT createResult = E_FAIL;
				if (job.Profile[0] == 'v') {
					ShaderProg = new ShaderRecordVertex(Name);
					createResult = TheRenderManager->device->CreateVertexShader((const DWORD*)Function, &((ShaderRecordVertex*)ShaderProg)->ShaderHandle);
				}
				else {
					ShaderProg = new ShaderRecordPixel(Name);
					createResult = TheRenderManager->device->CreatePixelShader((const DWORD*)Function, &((ShaderRecordPixel*)ShaderProg)->ShaderHandle);
				}

				if (SUCCEEDED(createResult)) {
					ShaderProg->CreateCT(ShaderSource, ConstantTable);
					Logger::Log("Shader loaded: %s", job.BinPath.c_str());
				}
				else {
					Logger::Log("ERROR: Failed to create DirectX shader for %s (profile %s, HRESULT 0x%08X); the game's own shader is used instead", Name, job.Profile, (unsigned)createResult);
#ifdef NVR_DEV
					ShaderCov::Error("create", Name, job.SrcPath.c_str());
#endif
					ReportError(createResult);
					delete ShaderProg;
					ShaderProg = nullptr;
				}
			}
		}
	}
	else {
		if (!r.PreprocessErrors.empty()) Logger::Log("%s", r.PreprocessErrors.c_str());
#ifdef NVR_DEV
		ShaderCov::Error("preprocess", Name, !r.PreprocessErrors.empty() ? r.PreprocessErrors.c_str() : job.SrcPath.c_str());
#endif
	}

#ifdef NVR_DEV
	ShaderCov::Loaded(Name, SubPath, !ShaderProg ? "failed" : covCompiled ? "compiled" : "binary");
#endif
	timer.LogTime("ShaderRecord::LoadShader");

	if (ShaderSource) ShaderSource->Release();
	// the constant table stays alive: the records point at the constant names inside it
	return ShaderProg;
}

/**
* Creates the constants table for the Shader.
* @param ShaderSource
* @param ConstantTable
*/
void ShaderRecord::CreateCT(ID3DXBuffer* ShaderSource, ID3DXConstantTable* ConstantTable) {

	D3DXCONSTANTTABLE_DESC ConstantTableDesc;
	D3DXCONSTANT_DESC ConstantDesc;
	D3DXHANDLE Handle;
	UINT ConstantCount = 1;
	UInt32 FloatIndex = 0;
	UInt32 TextureIndex = 0;

	HRESULT get = ConstantTable->GetDesc(&ConstantTableDesc);
	if (FAILED(get)) Logger::Log("CreateCT : failed to get constants desc");
	ReportError(get);

	// vertex: hands the forward position to the pixel shader (Includes/ForwardShadow.hlsl; it uses no constants, so look at the source)
	if (ShaderSource) {
		const char* text = (const char*)ShaderSource->GetBufferPointer();
		const char* end = text + ShaderSource->GetBufferSize();
		const char* call = "= ForwardShadowPosition";	// the preprocessor spaces tokens out: "= ForwardShadowPosition ("; the definition has no "="
		ForwardPosition = std::search(text, end, call, call + strlen(call)) != end;
	}

	//Logger::Log("CreateCT: Shader %s has %i constants", Name, ConstantTableDesc.Constants);
	//Logger::Log("%s", (const char*)ShaderSource->GetBufferPointer());

	for (UINT c = 0; c < ConstantTableDesc.Constants; c++) {
		Handle = ConstantTable->GetConstant(NULL, c);
		ConstantTable->GetConstantDesc(Handle, &ConstantDesc, &ConstantCount);
		if (memcmp(ConstantDesc.Name, "TESR_", 5)) continue; // Only treat constants named with TESR prefix
		if (!strcmp(ConstantDesc.Name, "TESR_ForwardShadowMark")) ForwardMark = true;	// forward shadow mark writer (Includes/ForwardShadow.hlsl)
		if (!strcmp(ConstantDesc.Name, "TESR_ShadowForwardData")) ForwardLookup = true;
		if (ConstantDesc.RegisterSet == D3DXRS_FLOAT4) FloatShaderValuesCount += 1;
		if (ConstantDesc.RegisterSet == D3DXRS_SAMPLER) TextureShaderValuesCount += 1;
	}

	auto timer = TimeLogger();
	if (FloatShaderValuesCount) FloatShaderValues = new ShaderFloatValue[FloatShaderValuesCount];
	if (TextureShaderValuesCount) TextureShaderValues = new ShaderTextureValue[TextureShaderValuesCount];

	// Should be better but still crashes with NVHR -- TODO: Check how to fix it
	//if (FloatShaderValuesCount) FloatShaderValues = (ShaderValue*)Pointers::Functions::FormMemoryAlloc(FloatShaderValuesCount * sizeof(ShaderValue));
	//if (TextureShaderValuesCount) TextureShaderValues = (ShaderValue*)Pointers::Functions::FormMemoryAlloc(TextureShaderValuesCount * sizeof(ShaderValue));

	timer.LogTime("ShaderRecord::createCT Malloc");

	for (UINT c = 0; c < ConstantTableDesc.Constants; c++) {
		Handle = ConstantTable->GetConstant(NULL, c);
		ConstantTable->GetConstantDesc(Handle, &ConstantDesc, &ConstantCount);
		if (memcmp(ConstantDesc.Name, "TESR_", 5)) continue; // Only treat constants named with TESR prefix
#ifdef NVR_DEV
		if (ConstantDesc.RegisterSet == D3DXRS_FLOAT4) ShaderCov::Constant(Name, ConstantDesc.Name);
#endif

		switch (ConstantDesc.RegisterSet) {
		case D3DXRS_FLOAT4:
			FloatShaderValues[FloatIndex].Name = ConstantDesc.Name;
			FloatShaderValues[FloatIndex].Type = ConstantDesc.Type;
			FloatShaderValues[FloatIndex].RegisterIndex = ConstantDesc.RegisterIndex;
			FloatShaderValues[FloatIndex].RegisterCount = ConstantDesc.RegisterCount;
			FloatIndex++;
			break;
		case D3DXRS_SAMPLER:
			TextureShaderValues[TextureIndex].Name = ConstantDesc.Name;
			TextureShaderValues[TextureIndex].Type = TextureRecord::GetTextureType(ConstantDesc.Type);
			TextureShaderValues[TextureIndex].RegisterIndex = ConstantDesc.RegisterIndex;
			TextureShaderValues[TextureIndex].RegisterCount = 1;
			TextureShaderValues[TextureIndex].GetSamplerStateString(ShaderSource, ConstantDesc.RegisterIndex);
			TextureShaderValues[TextureIndex].GetTextureRecord();

			// mark this shader as needing to render depth/a buffer of the scene before the object can be rendered
			if (!memcmp(ConstantDesc.Name, "TESR_DepthBuffer", 17) || !strcmp(ConstantDesc.Name, "TESR_DepthBufferWorld")) HasDepthBuffer = true;
			if (!memcmp(ConstantDesc.Name, "TESR_RenderedBuffer", 20)) HasRenderedBuffer = true;
			if (!strcmp(ConstantDesc.Name, "TESR_TerrainBlendDepth")) HasTerrainBlendDepth = true;
	
			TextureIndex++;
			break;
		default:
			Logger::Log("Found unsupported constant type in shader constant table: %s : %s", ConstantDesc.Name, ConstantDesc.RegisterSet);
#ifdef NVR_DEV
			ShaderCov::Error("constant-type", Name, ConstantDesc.Name);
#endif
			break;
		}
	}

	timer.LogTime("ShaderRecord::createCT Done");
}


// extract info about texture from the shader source code
void ShaderTextureValue::GetSamplerStateString(ID3DXBuffer* ShaderSource, UINT32 Index) {
	std::string Source = std::string((const char*)ShaderSource->GetBufferPointer());

	size_t SamplerPos = Source.find(("register ( s" + std::to_string(Index) + " )"));
	if (SamplerPos == std::string::npos) {
		Logger::Log("[ERROR] %s  cannot be binded: sampler index not found", Name);
#ifdef NVR_DEV
		ShaderCov::Error("sampler", Name, "register not found in source");
#endif
		return;
	}

	size_t SamplerEnd = Source.find("\n", SamplerPos + 1);
	std::string SamplerLine = Source.substr(SamplerPos, SamplerEnd - SamplerPos);

	//Only these samplers are bindable to an arbitrary texture
	size_t StartTexture = SamplerLine.find("<");
	size_t EndTexture = SamplerLine.rfind(">");
	if (StartTexture != std::string::npos && EndTexture != std::string::npos) {
		std::string TextureString = SamplerLine.substr(StartTexture + 1, EndTexture - StartTexture - 1);

		// find texture path
		if (TextureString.find("ResourceName") != std::string::npos) {
			size_t StartPath = TextureString.find("\"");
			size_t EndPath = TextureString.rfind("\"");
			std::string PathS;
			PathS = TextureString.substr(StartPath + 1, EndPath - 1 - StartPath);
			PathS.insert(0, "Data\\Textures\\");
			TexturePath = PathS;
		}
	}

	size_t StartStatePos = SamplerLine.find("{");
	size_t EndStatePos = SamplerLine.rfind("}");
	if (EndStatePos == std::string::npos || StartStatePos == std::string::npos) {
		Logger::Log("[ERROR] during binding of %s : Samplerstate description not found", Name);
#ifdef NVR_DEV
		ShaderCov::Error("sampler", Name, "no sampler state block");
#endif
		return;
	}
	SamplerString = SamplerLine.substr(StartStatePos + 1, EndStatePos - StartStatePos - 1);
}


/*
* Gets a texture record with information from the Sampler and source
*/
void ShaderTextureValue::GetTextureRecord() {
	auto timer = TimeLogger();

	//Logger::Log("Loading texture %s (type:%i) (path: %s)", Name, Type, TexturePath);

	if (!Type) {
		Logger::Log("[ERROR] Sampler %s doesn't have a valid type", Name);
#ifdef NVR_DEV
		ShaderCov::Error("sampler", Name, "no valid type");
#endif
		return;
	}

	Texture = new TextureRecord();

	// preload file textures, game textures will get bind during constant table setting
	if (TexturePath != "") Texture->Texture = TheTextureManager->GetFileTexture(TexturePath, Type);

	// override default sampler states if the sampler string was found
	if (!SamplerString.empty()) Texture->GetSamplerStates(trim(SamplerString));

	timer.LogTime("ShaderTextureValue::GetTextureRecord");
}


/*
* Associates a found shader constant name to a D3DXVECTOR4 pointer from the ConstantsTable.
*/
void ShaderFloatValue::GetValueFromConstantTable() {
	std::string constantName = Name;
	std::map<std::string, D3DXVECTOR4*>::iterator iter = TheShaderManager->ConstantsTable.find(constantName);

	if (iter != TheShaderManager->ConstantsTable.end()) {
		Value = TheShaderManager->ConstantsTable.at(Name);
	}
	else {
		Logger::Log("Custom constant found: %s", Name);
		D3DXVECTOR4 v; v.x = v.y = v.z = v.w = 0.0f;
		TheShaderManager->CustomConst[Name] = v;
		Value = &TheShaderManager->CustomConst[Name];
	}
}


/*
* Sets the Constant Table for the shader
*/
void ShaderRecord::SetCT() {

#ifdef NVR_DEV
	if (OptCounters::Current == OptCounters::FromSetupShader) OPT_COUNT(SetCTSetupShader);
	else if (OptCounters::Current == OptCounters::FromRenderPass) OPT_COUNT(SetCTRenderPass);
	else OPT_COUNT(SetCTOther);
#endif
	if (HasRenderedBuffer) {
		OPT_COUNT(CopySetCT);
		TheRenderManager->device->StretchRect(TheRenderManager->currentRTGroup->RenderTargets[0]->data->Surface, NULL, TheTextureManager->RenderedSurface, NULL, D3DTEXF_NONE);
	}
	if (HasDepthBuffer) {
		//Logger::Log("Resolving depth buffer for shader %s", Name);
		TheRenderManager->ResolveDepthBuffer(TheTextureManager->DepthTexture);
	}
	if (HasTerrainBlendDepth && TheShaderManager->Shaders.Terrain) TheShaderManager->Shaders.Terrain->PrepareBlending();
	else if (strncmp(Name, "SLS2", 4)) TerrainShaders::NoteWorldBind();	// counts the object shaders bound before the first land draw of the world scene
#ifdef NVR_DEV
	TerrainShaders::DevNoteBind(Name, HasTerrainBlendDepth);
#endif

	// reset samplers
	if (ClearSamplers) {
		OPT_COUNT(ClearLoops);
		for (int i = 0; i < 16; i++) {
			OPT_COUNT(ClearSets);
			TheRenderManager->renderState->SetTexture(i, nullptr);
		}
	}
	
	// binds textures
	ShaderTextureValue* Sampler;
	for (UInt32 c = 0; c < TextureShaderValuesCount; c++) {
		Sampler = &TextureShaderValues[c];
		if (Sampler->Texture->Texture == nullptr) {
			Sampler->Texture->BindTexture(Sampler->Name);

			if (Sampler->Texture->Texture) Logger::Log("%s : Texture %s Successfully bound", Name, Sampler->Name);
			//else Logger::Log("[ERROR] : Could not bind texture %s for shader %s", Sampler->Name, Name);
		}

		if (Sampler->Texture->Texture != nullptr) {
			TheRenderManager->renderState->SetTexture(Sampler->RegisterIndex, Sampler->Texture->Texture);

			for (int i = 1; i < SamplerStatesMax; i++) {
				if (TheRenderManager->renderState->GetSamplerState(Sampler->RegisterIndex, (D3DSAMPLERSTATETYPE)i) != Sampler->Texture->SamplerStates[i])
					TheRenderManager->SetSamplerState(Sampler->RegisterIndex, (D3DSAMPLERSTATETYPE)i, Sampler->Texture->SamplerStates[i]);
			}
		}
		else {
			if (!Sampler->Reported) {
				Logger::Log("%s : Texture %s was not bound", Name, Sampler->Name);
#ifdef NVR_DEV
				ShaderCov::Error("unbound", Name, Sampler->Name);
#endif
				Sampler->Reported = true;
			}
		}
	}

	// update constants
	ShaderFloatValue* Constant;
	for (UInt32 c = 0; c < FloatShaderValuesCount; c++) {
		Constant = &FloatShaderValues[c];

		if (Constant->Value == nullptr) Constant->GetValueFromConstantTable();
		if (Constant->Value == nullptr) {
			if (!Constant->Reported) {
				Logger::Log("[Error] %s : Couldn't get value for Constant %s", Name, Constant->Name);
#ifdef NVR_DEV
				ShaderCov::Error("constant", Name, Constant->Name);
#endif
				Constant->Reported = true;
			}
			continue;
		}

		SetShaderConstantF(Constant->RegisterIndex, Constant->Value, Constant->RegisterCount); // TODO: for matrices, rows and columns are inverted because of the way this works.
	}
}


/*
* Hook - Function to replace shader handles during pass initialisation. 
*/
void NiD3DVertexShaderEx::SetupShader(IDirect3DVertexShader9* CurrentVertexHandle) {

	OPT_COUNT(SetupShaderCalls);
	OPT_FROM(FromSetupShader);

	if ((!Enabled || !TheSettingManager->SettingsMain.Main.RenderEffects) && ShaderHandleBackup) {
		ShaderHandle = (IDirect3DVertexShader9*)ShaderHandleBackup;
		return;
	}

	if (GetShaderRecord(ShaderRecordType::Exterior) && Player->GetWorldSpace()) {
		ShaderHandle = GetShaderRecord(ShaderRecordType::Exterior)->ShaderHandle;
		if (CurrentVertexHandle != ShaderHandle) { OPT_COUNT(HandleChanges); GetShaderRecord(ShaderRecordType::Exterior)->SetCT(); }
	}
	else if (GetShaderRecord(ShaderRecordType::Interior) && !Player->GetWorldSpace()) {
		ShaderHandle = GetShaderRecord(ShaderRecordType::Interior)->ShaderHandle;
		if (CurrentVertexHandle != ShaderHandle) { OPT_COUNT(HandleChanges); GetShaderRecord(ShaderRecordType::Interior)->SetCT(); }
	}
	else if (GetShaderRecord(ShaderRecordType::Default)) {
		ShaderHandle = GetShaderRecord(ShaderRecordType::Default)->ShaderHandle;
		if (CurrentVertexHandle != ShaderHandle) { OPT_COUNT(HandleChanges); GetShaderRecord(ShaderRecordType::Default)->SetCT(); }
	}
	else if (ShaderHandleBackup) {
		ShaderHandle = (IDirect3DVertexShader9*)ShaderHandleBackup;
	}

}

void NiD3DVertexShaderEx::DisposeShader() {
	for (UInt32 i = 0; i < 3; i++) {
		if (ShaderProg[i]) {
			delete ShaderProg[i];
			ShaderProg[i] = NULL;
		}
	}
}

ShaderRecordVertex* NiD3DVertexShaderEx::GetShaderRecord(ShaderRecordType Type) {
	return (ShaderRecordVertex*)NiD3DShaderProgram::GetShaderRecord(Type);
}

void __fastcall NiD3DVertexShaderEx::Free(NiD3DVertexShaderEx* shader) {
	shader->DisposeShader();
	ShaderCollection* Collection = TheShaderManager->GetShaderCollection(shader->Name);
	if (Collection) {
		std::vector<NiD3DVertexShaderEx*>* pList = &Collection->VertexShaderList;
		pList->erase(std::remove(pList->begin(), pList->end(), shader), pList->end());
	}
	ThisCall(0xE89B70, shader);
}


/*
* Hook - Function to replace shader handles during pass initialisation.
*/
void NiD3DPixelShaderEx::SetupShader(IDirect3DPixelShader9* CurrentPixelHandle) {

	OPT_COUNT(SetupShaderCalls);
	OPT_FROM(FromSetupShader);

	if (!Enabled || !TheSettingManager->SettingsMain.Main.RenderEffects) {
		ShaderHandle = (IDirect3DPixelShader9*)ShaderHandleBackup;
		return;
	}

	if (GetShaderRecord(ShaderRecordType::Exterior) && Player->GetWorldSpace()) {
		ShaderHandle = GetShaderRecord(ShaderRecordType::Exterior)->ShaderHandle;
		if (CurrentPixelHandle != ShaderHandle) { OPT_COUNT(HandleChanges); GetShaderRecord(ShaderRecordType::Exterior)->SetCT(); }
	}
	else if (GetShaderRecord(ShaderRecordType::Interior) && !Player->GetWorldSpace()) {
		ShaderHandle = GetShaderRecord(ShaderRecordType::Interior)->ShaderHandle;
		if (CurrentPixelHandle != ShaderHandle) { OPT_COUNT(HandleChanges); GetShaderRecord(ShaderRecordType::Interior)->SetCT(); }
	}
	else if (GetShaderRecord(ShaderRecordType::Default)) {
		ShaderHandle = GetShaderRecord(ShaderRecordType::Default)->ShaderHandle;
		if (CurrentPixelHandle != ShaderHandle) { OPT_COUNT(HandleChanges); GetShaderRecord(ShaderRecordType::Default)->SetCT(); }
	}
	else {
		ShaderHandle = (IDirect3DPixelShader9*)ShaderHandleBackup;
	}
}


void NiD3DPixelShaderEx::DisposeShader() {
	for (UInt32 i = 0; i < 3; i++) {
		if (ShaderProg[i]) {
			delete ShaderProg[i];
			ShaderProg[i] = NULL;
		}
	}
}

ShaderRecordPixel* NiD3DPixelShaderEx::GetShaderRecord(ShaderRecordType Type) {
	return (ShaderRecordPixel*)NiD3DShaderProgram::GetShaderRecord(Type);
}

void __fastcall NiD3DPixelShaderEx::Free(NiD3DPixelShaderEx* shader) {
	shader->DisposeShader();
	ShaderCollection* Collection = TheShaderManager->GetShaderCollection(shader->Name);
	if (Collection) {
		std::vector<NiD3DPixelShaderEx*>* pList = &Collection->PixelShaderList;
		pList->erase(std::remove(pList->begin(), pList->end(), shader), pList->end());
	}
	ThisCall(0xE89970, shader);
}

ShaderRecordVertex::ShaderRecordVertex(const char* shaderName) {

	Name = shaderName;
	ShaderHandle = NULL;
	ClearSamplers = false;

}

ShaderRecordVertex::~ShaderRecordVertex() {

	if (ShaderHandle) ShaderHandle->Release();

}

ShaderRecordPixel::ShaderRecordPixel(const char* shaderName) {
	Name = shaderName;
	ShaderHandle = NULL;
	ClearSamplers = true;

}

ShaderRecordPixel::~ShaderRecordPixel() {

	if (ShaderHandle) ShaderHandle->Release();

}


void ShaderRecordVertex::SetShaderConstantF(UInt32 RegisterIndex, D3DXVECTOR4* Value, UInt32 RegisterCount) {

	TheRenderManager->device->SetVertexShaderConstantF(RegisterIndex, (const float*)Value, RegisterCount);

}

void ShaderRecordPixel::SetShaderConstantF(UInt32 RegisterIndex, D3DXVECTOR4* Value, UInt32 RegisterCount) {

	TheRenderManager->device->SetPixelShaderConstantF(RegisterIndex, (const float*)Value, RegisterCount);

}