#include <svenenhancer.h>
#include <angelscript_expansion.h>
#include <mysql_sven.h>
#include <sqlite3_sven.h>
#include <ghooks.h>
#include <websocketclient.h>
#include <netthread.h>

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif
IMPORT_ASEXT_API_DEFINE()



static META_FUNCTIONS gMetaFunctionTable = {
	NULL,			// pfnGetEntityAPI				HL SDK; called before game DLL
	NULL,			// pfnGetEntityAPI_Post			META; called after game DLL
	GetEntityAPI2,	// pfnGetEntityAPI2				HL SDK2; called before game DLL
	GetEntityAPI2_Post,			// pfnGetEntityAPI2_Post		META; called after game DLL
	GetNewDLLFunctions,			// pfnGetNewDLLFunctions		HL SDK2; called before game DLL
	NULL,			// pfnGetNewDLLFunctions_Post	META; called after game DLL
	GetEngineFunctions,	// pfnGetEngineFunctions	META; called before HL engine
	NULL,			// pfnGetEngineFunctions_Post	META; called after HL engine
	NULL,			// pfnGetStudioBlendingInterface 2022/07/02 Added by hzqst
	NULL,			// pfnGetStudioBlendingInterface_Post 2022/07/02 Added by hzqst
};

static void SE_COMMAND()
{
	int argc = CMD_ARGC();
	char msg[100];
	if (argc < 2)
	{
		sprintf(msg, "Sven Enhancer: v%.2f\nDate: %s\nflushadmins: Reload admins list\n", SE_VERSION_FLOAT, SE_DATE);
		SERVER_PRINT(msg);
	}
	const char* subcmd = CMD_ARGV(1);
	if (!subcmd)
		return;
	if (!strcmp(subcmd, "flushadmins"))
	{
		LoadAdmins();
		SERVER_PRINT("[SE] Admins reloaded\n");
	}
}

// Script types, asext callbacks and the patched engine table keep pointing into this library
// after metamod detaches it, and those registrations cannot be undone. So it has to stay in
// memory: unloading then only disables the plugin, and a new build needs a server restart.
static bool PinLibrary()
{
#ifdef _WIN32
	HMODULE self = nullptr;
	return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
		reinterpret_cast<LPCSTR>(&SE_COMMAND), &self) != 0;
#else
	Dl_info info{};
	return dladdr(reinterpret_cast<void*>(&SE_COMMAND), &info)
		&& dlopen(info.dli_fname, RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE);
#endif
}

// En düşük desteklenen Metamod interface sürümü (5:18 ve üstü kabul edilir)
#define SE_META_MIN_IFVERS_MAJOR 5
#define SE_META_MIN_IFVERS_MINOR 18

// Plugin info
plugin_info_t Plugin_info = {
	META_INTERFACE_VERSION,	// ifvers
	"SvenEnhancer",	// name
	SE_VERSION,	// version
	SE_DATE,	// date
	"S!",	// author
	"https://github.com/ltibm/SvenEnhancer",	// url
	"SvenEnhancer",	// logtag, all caps please
	PT_ANYTIME,	// (when) loadable
	PT_STARTUP,	// (when) unloadable
};


// Global vars from metamod:
meta_globals_t* gpMetaGlobals;		// metamod globals
gamedll_funcs_t* gpGamedllFuncs;	// gameDLL function tables
mutil_funcs_t* gpMetaUtilFuncs;		// metamod utility functions

// Metamod requesting info about this plugin:
//  ifvers			(given) interface_version metamod is using
//  pPlugInfo		(requested) struct with info about plugin
//  pMetaUtilFuncs	(given) table of utility functions provided by metamod



extern "C" {

	C_DLLEXPORT int Meta_Query(const char* interfaceVersion, plugin_info_t** pPlugInfo, mutil_funcs_t* pMetaUtilFuncs)
	{
		int ifMajor = 0, ifMinor = 0;
		if (!interfaceVersion || sscanf(interfaceVersion, "%d:%d", &ifMajor, &ifMinor) != 2
			|| ifMajor != SE_META_MIN_IFVERS_MAJOR || ifMinor < SE_META_MIN_IFVERS_MINOR)
		{
			pMetaUtilFuncs->pfnLogError(PLID, "Meta_Query version mismatch! expect %d:%d or newer but got %s", SE_META_MIN_IFVERS_MAJOR, SE_META_MIN_IFVERS_MINOR, interfaceVersion ? interfaceVersion : "(null)");
			return FALSE;
		}

		// Give metamod our plugin_info struct
		*pPlugInfo = &Plugin_info;
		// Get metamod utility function table.
		gpMetaUtilFuncs = pMetaUtilFuncs;
		return TRUE;
	}

	C_DLLEXPORT int Meta_Attach(PLUG_LOADTIME /* now */,
		META_FUNCTIONS* pFunctionTable, meta_globals_t* pMGlobals,
		gamedll_funcs_t* pGamedllFuncs)
	{
#ifdef _WIN32
		SetConsoleOutputCP(65001);
		SetConsoleCP(65001);
#endif
		if (!pMGlobals) {
			LOG_ERROR(PLID, "Meta_Attach called with null pMGlobals");
			return FALSE;
		}

		gpMetaGlobals = pMGlobals;

		if (!pFunctionTable) {
			LOG_ERROR(PLID, "Meta_Attach called with null pFunctionTable");
			return FALSE;
		}

		memcpy(pFunctionTable, &gMetaFunctionTable, sizeof(META_FUNCTIONS));

		gpGamedllFuncs = pGamedllFuncs;

		auto engineHandle = gpMetaUtilFuncs->pfnGetEngineHandle();
		auto engineBase = gpMetaUtilFuncs->pfnGetEngineBase();

		if (!engineHandle)
		{
			LOG_ERROR(PLID, "engine handle not found!");
			return FALSE;
		}

		if (!engineBase)
		{
			LOG_ERROR(PLID, "engine base not found!");
			return FALSE;
		}

		void* asextHandle = nullptr;
		// yeni metamod-svencoop yerleşimi, olmazsa eski düz dlls/ klasörü
		LOAD_PLUGIN(PLID, ASEXT_PLUGIN_PATH, PLUG_LOADTIME::PT_ANYTIME, &asextHandle);
		if (!asextHandle)
		{
#ifdef _WIN32
			LOAD_PLUGIN(PLID, "addons/metamod/dlls/asext.dll", PLUG_LOADTIME::PT_ANYTIME, &asextHandle);
#else
			LOAD_PLUGIN(PLID, "addons/metamod/dlls/asext.so", PLUG_LOADTIME::PT_ANYTIME, &asextHandle);
#endif
		}
		if (!asextHandle)
		{
			LOG_ERROR(PLID, "asext dll handle not found!");
			return FALSE;
		}
		IMPORT_ASEXT_API(asext);
		if (!PinLibrary())
			LOG_ERROR(PLID, "could not keep the library in memory, do not unload this plugin");

		// the library stays loaded, so a second attach must not register everything again
		static bool registered = false;
		if (!registered)
		{
			registered = true;
			InstallEngineHook();
			RegisterAngelScriptMethods();
			AngelScript_Expand();
			RegisterAngelScriptHooks();
			RegisterMysql();
			InitCurl();
			RegisterSqlite();
		}
		StartSqliteWorker();
		StartGHooks();

		char msg[100];
		sprintf(msg, "\nSven Enhancer: v%.2f\n", SE_VERSION_FLOAT);
		SERVER_PRINT(msg);
		RegisterSVCvar("svenenhancer_version", SE_VERSION_FLOAT);
		REG_SVR_COMMAND((char*)"svenenhancer", SE_COMMAND);

		return TRUE;
	}

	// Metamod detaching plugin from the server.
	// now		(given) current phase, ie during map, etc
	// reason	(given) why detaching (refresh, console unload, forced unload, etc)
	C_DLLEXPORT int Meta_Detach(PLUG_LOADTIME /* now */,
		PL_UNLOAD_REASON /* reason */) {
		UninstallEngineHook();
		//VtableUnhook();
		CloseAngelScriptsItem();
		// stop the worker threads and take the patches out of the game library
		StopSqliteWorker();
		StopMySqlWorker();
		StopGHooks();
		WebSocketClient::Shutdown();
		NetThread::Shutdown();
		return TRUE;
	}

}