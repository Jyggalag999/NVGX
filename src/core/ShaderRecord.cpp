#include "ShaderRecord.h"
#include "OptCounters.h"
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
	ID3DXBuffer* Shader = NULL;
	ID3DXBuffer* Errors = NULL;
	ID3DXConstantTable* ConstantTable = NULL;
	void* Function = NULL;
	char ShaderProfile[7];
	
	char BaseDirectory[MAX_PATH];
	char CacheDirectory[MAX_PATH];
	char ShaderSourcePath[MAX_PATH];
	char ShaderPreprocessedPath[MAX_PATH];
	char ShaderCompiledPath[MAX_PATH];
#ifdef NVR_DEV
	bool covCompiled = false;
#endif
	
	// Build filenames.
	strcpy(BaseDirectory, ShadersPath);
	strcpy(CacheDirectory, BaseDirectory);
	strcat(CacheDirectory, "Cache\\");
	if (SubPath) strcat(BaseDirectory, SubPath);
	if (SubPath) strcat(CacheDirectory, SubPath);

	strcpy(ShaderSourcePath, BaseDirectory);
	if (Template.Name != NULL) {
		strcat(ShaderSourcePath, Template.Name);
	}
	else {
		strcat(ShaderSourcePath, Name);
	}
	strcat(ShaderSourcePath, ".hlsl");

	if (!FileExists(ShaderSourcePath)) {
		return ShaderProg;
	}

	strcpy(ShaderPreprocessedPath, CacheDirectory);
	strcat(ShaderPreprocessedPath, Name);
	strcat(ShaderPreprocessedPath, ".hlsl");

	strcpy(ShaderCompiledPath, CacheDirectory);
	strcat(ShaderCompiledPath, Name);

	D3DXMACRO* Macros = &(Template.Defines[0]);
	auto appendDefine = [&](const char* name, const char* value) {
		int i = 0;
		bool nullFound = false;
		while (!nullFound && i < 28) {
			nullFound = Template.Defines[i].Name == NULL;
			if (!nullFound) i++;
		}
		if (i >= 28) return;
		Template.Defines[i] = { name, value };
		Template.Defines[i + 1] = { NULL, NULL }; // Ensure null termination
	};
	if (TheRenderManager->IsReversedDepth()) appendDefine("REVERSED_DEPTH", "");
	// Settings that change the object shaders' code (restart to apply): metal and per-texture material rules (p84 port).
	// Compat.OriginalBehaviour = true: none of these (stock shader code)
	if (!TheSettingManager->Original()) {
		if (TheSettingManager->GetSettingI("Shaders.PBR.Main", "Mode") == 1) {	// PBR mode 1 = ours (0 = original NVR, 2 = p84 metal look); mode 0 adds no define = today's shader text
			appendDefine("PBR_MODE", "1");
			static bool pbrModeLogged = false;
			if (!pbrModeLogged) { pbrModeLogged = true; Logger::Log("[PBR] Mode 1 (ours): define added to the object shaders"); }
		}
		const bool pbrMode2 = TheSettingManager->GetSettingI("Shaders.PBR.Main", "Mode") == 2;	// PBR mode 2 = p84's metal look: mode 0 shaders with MetalOn + MaterialRules forced on
		if (pbrMode2) { static bool m2Logged = false; if (!m2Logged) { m2Logged = true; Logger::Log("[PBR] Mode 2 (metal look): original shaders, MetalOn + MaterialRules forced on"); } }
		if (pbrMode2 || TheSettingManager->GetSettingI("Shaders.PBR.Metal", "MetalOn") || TheSettingManager->GetSettingI("Shaders.PBR.MaterialRules", "Enabled")) appendDefine("PBR_METAL", "1");
		if (pbrMode2 || TheSettingManager->GetSettingI("Shaders.PBR.MaterialRules", "Enabled")) appendDefine("MATERIAL_RULES", "1");
		if (HandBloodShaders::CompiledIn()) appendDefine("HAND_BLOOD", "1");	// blood on the first-person weapon and gloves (Vegas Shaders port)
		if (ActorWetnessShaders::CompiledIn()) appendDefine("ACTOR_WET", "1");	// rain wetness on people and creatures
		if (TheSettingManager->GetSettingI("Shaders.Sky.Physical", "Enabled")) appendDefine("PHYSICAL_SKY_ON", "1");
		if (TheSettingManager->GetSettingI("Shaders.Terrain.Blending", "Enabled")) {	// land shaders: blend into objects
			appendDefine("TERRAIN_BLEND", "1");
			static bool blendLogged = false;
			if (!blendLogged) { blendLogged = true; Logger::Log("[Terrain] Blending ON (define added to the land shaders)"); }
		}
		if (TheSettingManager->GetSettingI("Shaders.Terrain.Variation", "Enabled")) {	// land shaders: stochastic 2-tap variation
			appendDefine("TERRAIN_VARIATION", "1");
			static bool variationLogged = false;
			if (!variationLogged) { variationLogged = true; Logger::Log("[Terrain] Variation ON (define added to the land shaders), layers %d", TheSettingManager->GetSettingI("Shaders.Terrain.Variation", "Layers")); }
			static char layerDefine[2] = { '2', 0 };
			layerDefine[0] = (char)('0' + std::clamp(TheSettingManager->GetSettingI("Shaders.Terrain.Variation", "Layers"), 1, 7));
			appendDefine("TERRAIN_VARIATION_LAYERS", layerDefine);
		}
	}

	HRESULT prepass = D3DXPreprocessShaderFromFileA(ShaderSourcePath, Macros, NULL, &ShaderSource, &Errors);
	if (prepass == D3D_OK) {
		bool Compile = !CheckPreprocessResult(ShaderPreprocessedPath, ShaderSource);

		if (strstr(Name, ".vso"))
			strcpy(ShaderProfile, "vs_3_0");
		else if (strstr(Name, ".pso"))
			strcpy(ShaderProfile, "ps_3_0");
		// the game draws skin with vs_2_0 vertex shaders, which a ps_3_0 pixel shader cannot pair with
		if (!memcmp(Name, "SKIN", 4) && strstr(Name, ".pso")) strcpy(ShaderProfile, "ps_2_a");
		// the same for GRASS20xx (vs_2_0); GRASS23x are vs_3_0 and take ps_3_0
		if (!strncmp(Name, "GRASS2", 6) && strncmp(Name, "GRASS23", 7) && strstr(Name, ".pso")) strcpy(ShaderProfile, "ps_2_a");

		if (!Compile){
			std::ifstream FileBinary(ShaderCompiledPath, std::ios::in | std::ios::binary | std::ios::ate);
			if (FileBinary.is_open()) {
				std::streamoff Size = FileBinary.tellg();
				if (Size > 0 && SUCCEEDED(D3DXCreateBuffer(Size, &Shader))) {
					FileBinary.seekg(0, std::ios::beg);
					Function = Shader->GetBufferPointer();
					FileBinary.read((char*)Function, Size);
					FileBinary.close();
				}
				else {
					FileBinary.close();
					Logger::Log("ERROR: Failed to create buffer for shader binary %s", ShaderCompiledPath);
#ifdef NVR_DEV
					ShaderCov::Error("binary", Name, ShaderCompiledPath);
#endif
				}
			}
			else {
				Logger::Log("ERROR: Shader binary %s not found.", ShaderCompiledPath);
#ifdef NVR_DEV
				ShaderCov::Error("binary", Name, ShaderCompiledPath);
#endif
			}
		}

		CompileSplash::Tick(Compile || !Function);	// progress screen: one shader handled
#ifdef NVR_DEV
		covCompiled = Compile || !Function;
#endif
		if (Compile || !Function) {
			// compile if option was enabled or compiled version not found
			D3DXCompileShader(
				(const char*)ShaderSource->GetBufferPointer(),
				ShaderSource->GetBufferSize(),
				NULL,
				NULL,
				"main",
				ShaderProfile,
				NULL,
				&Shader,
				&Errors,
				&ConstantTable
			);
			if (Errors) Logger::Log((char*)Errors->GetBufferPointer());
#ifdef NVR_DEV
			if (!Shader) ShaderCov::Error("compile", Name, Errors ? (const char*)Errors->GetBufferPointer() : ShaderSourcePath);
#endif
			if (Shader) {
				Function = Shader->GetBufferPointer();
				std::ofstream FileBinary(ShaderCompiledPath, std::ios::out | std::ios::binary);
				FileBinary.write((const char*)Function, Shader->GetBufferSize());
				FileBinary.flush();
				FileBinary.close();

				std::ofstream FilePreprocess(ShaderPreprocessedPath, std::ios::out | std::ios::binary);
				FilePreprocess.write((const char*)ShaderSource->GetBufferPointer(), ShaderSource->GetBufferSize());
				FilePreprocess.flush();
				FilePreprocess.close();

				if (Template.Name == NULL)
					Logger::Log("Shader compiled: %s", ShaderCompiledPath);
				else
					Logger::Log("Shader compiled: %s using template: %s", ShaderCompiledPath, ShaderSourcePath);
			}
		}

		HRESULT get = D3DXGetShaderConstantTableEx((const DWORD*)Function, D3DXCONSTTABLE_LARGEADDRESSAWARE, &ConstantTable);

		if (FAILED(get)) {
			Logger::Log("Encountered an issue getting constant table for %s", Name);
#ifdef NVR_DEV
			ShaderCov::Error("constanttable", Name, ShaderSourcePath);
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
			else if (Shader) {
				HRESULT createResult = E_FAIL;
				if (ShaderProfile[0] == 'v') {
					ShaderProg = new ShaderRecordVertex(Name);
					createResult = TheRenderManager->device->CreateVertexShader((const DWORD*)Function, &((ShaderRecordVertex*)ShaderProg)->ShaderHandle);
				}
				else {
					ShaderProg = new ShaderRecordPixel(Name);
					createResult = TheRenderManager->device->CreatePixelShader((const DWORD*)Function, &((ShaderRecordPixel*)ShaderProg)->ShaderHandle);
				}
				
				if (SUCCEEDED(createResult)) {
					ShaderProg->CreateCT(ShaderSource, ConstantTable);
					Logger::Log("Shader loaded: %s", ShaderCompiledPath);
				}
				else {
					Logger::Log("ERROR: Failed to create DirectX shader for %s", Name);
#ifdef NVR_DEV
					ShaderCov::Error("create", Name, ShaderSourcePath);
#endif
					ReportError(createResult);
					delete ShaderProg;
					ShaderProg = nullptr;
				}
			}
		}
	}
	else {
		if (Errors) Logger::Log((char*)Errors->GetBufferPointer());
#ifdef NVR_DEV
		ShaderCov::Error("preprocess", Name, Errors ? (const char*)Errors->GetBufferPointer() : ShaderSourcePath);
#endif
	}

#ifdef NVR_DEV
	ShaderCov::Loaded(Name, SubPath, !ShaderProg ? "failed" : covCompiled ? "compiled" : "binary");
#endif
	timer.LogTime("ShaderRecord::LoadShader");

	if (ShaderSource) ShaderSource->Release();
	if (Shader) Shader->Release();
	if (Errors) Errors->Release();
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
			if (!memcmp(ConstantDesc.Name, "TESR_DepthBuffer", 17)) HasDepthBuffer = true;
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

	ShaderHandle->Release();

}

ShaderRecordPixel::ShaderRecordPixel(const char* shaderName) {
	Name = shaderName;
	ShaderHandle = NULL;
	ClearSamplers = true;

}

ShaderRecordPixel::~ShaderRecordPixel() {

	ShaderHandle->Release();

}


void ShaderRecordVertex::SetShaderConstantF(UInt32 RegisterIndex, D3DXVECTOR4* Value, UInt32 RegisterCount) {

	TheRenderManager->device->SetVertexShaderConstantF(RegisterIndex, (const float*)Value, RegisterCount);

}

void ShaderRecordPixel::SetShaderConstantF(UInt32 RegisterIndex, D3DXVECTOR4* Value, UInt32 RegisterCount) {

	TheRenderManager->device->SetPixelShaderConstantF(RegisterIndex, (const float*)Value, RegisterCount);

}