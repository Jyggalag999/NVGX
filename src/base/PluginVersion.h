#pragma once

class PluginVersion {
public:
	static void CreateVersionString() {

		char FileName[MAX_PATH];
		HMODULE ModuleHandle = NULL;

		// Get game filename
		if (GetModuleFileNameA(NULL, FileName, MAX_PATH)) {
			AddVersion(FileName);
		}

		strncat(VersionString, " ", sizeof(VersionString));

		// Get DLL filename
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&CreateVersionString, &ModuleHandle) && GetModuleFileNameA(ModuleHandle, FileName, MAX_PATH)) {
			AddVersion(FileName);
		}
	}
	
	static void AddVersion(char* FileName) {
		
		DWORD VersionHandle = NULL;

		DWORD VersionSize = GetFileVersionInfoSizeA(FileName, &VersionHandle);
		if (VersionSize) {
			LPSTR VersionData = new char[VersionSize];
			UINT BufferSize = 0;
			void* BufferData = NULL;

			if (GetFileVersionInfoA(FileName, VersionHandle, VersionSize, VersionData)) {
				if (VerQueryValueA(VersionData, "\\StringFileInfo\\040904b0\\ProductName", &BufferData, &BufferSize)) {
					strncat(VersionString, (char*)BufferData, sizeof(VersionString));
					strncat(VersionString, " v", sizeof(VersionString));
				}
				if (VerQueryValueA(VersionData, "\\StringFileInfo\\040904b0\\ProductVersion", &BufferData, &BufferSize)) {
					strncat(VersionString, (char*)BufferData, sizeof(VersionString));
                }
			}
			delete VersionData;
		}

	}

	// "NVGX: New Vegas Graphics Extender v<ProductVersion>", the version read once from this DLL's own version resource.
	static const char* NameWithVersion() {
		static char Name[0x80] = { 0 };
		if (Name[0]) return Name;
		strcpy_s(Name, "NVGX: New Vegas Graphics Extender");
		char FileName[MAX_PATH];
		HMODULE ModuleHandle = NULL;
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&NameWithVersion, &ModuleHandle) && GetModuleFileNameA(ModuleHandle, FileName, MAX_PATH)) {
			DWORD VersionHandle = 0;
			DWORD VersionSize = GetFileVersionInfoSizeA(FileName, &VersionHandle);
			if (VersionSize) {
				char* VersionData = new char[VersionSize];
				void* BufferData = NULL;
				UINT BufferSize = 0;
				if (GetFileVersionInfoA(FileName, VersionHandle, VersionSize, VersionData) &&
					VerQueryValueA(VersionData, "\\StringFileInfo\\040904b0\\ProductVersion", &BufferData, &BufferSize) && BufferSize) {
					strcat_s(Name, " v");
					strncat_s(Name, (const char*)BufferData, _TRUNCATE);
				}
				delete[] VersionData;
			}
		}
		return Name;
	}

	static char VersionString[0x80];
};
