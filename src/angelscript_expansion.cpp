#include <svenenhancer.h>
#include "angelscript_expansion.h"
#include <mysql_sven.h>
#include <callbackitem.h>
#include <sqlite3_sven.h>
#include <message.h>
#include <gameevents.h>
#include <tvalue.h>
#include <websocketclient.h>
#include <lang.h>

CASDocumentation* asDoc = nullptr;
SvenEnhancerAs* g_SE = nullptr;
//SvenEnhancerEnt* g_SEEnt = nullptr;
SvenEnhancerEnt g_SEEnt;
SvenEnhancerEvent g_SEEvent;
SvenEnhancerFile g_SEFile;


typedef void (AS_CALL* DiscardFn)(asIScriptModule* pThis);
DiscardFn oDiscard = nullptr;
static bool is_hooking = true;
void AS_CALL hookDiscard(asIScriptModule* pThis) {
	//Now we can access plugin unload
	if (!is_hooking && pThis)
		Angelscript_OnModuleDiscard(pThis);
	if (oDiscard)
		oDiscard(pThis);

}
static CString* String_Interpolate(CString& str, void* dict)
{
	return g_SE->Interpolate(str, (void*)dict);
}
static CString* String_Translate(CString& key, void* player, void* params)
{
	return g_SELang.Get(player, key, params);
}
static CString* SE_LangParam(SvenEnhancerAs*, CString& key, void* player, void* params)
{
	return g_SELang.Get(player, key, params);
}
inline void* GetEdictData(edict_t* edict)
{
	return g_SEEnt.GetDataByEdict(edict);
}
inline void* GetEntityData(void* edict)
{
	return g_SEEnt.GetDataByEntity(edict);
}
inline CString* GetPlayerIpAddress(void* player)
{
	auto state = g_SE->GetPlayerStateP(player);
	if (!state)
	{
		return TempString("");
	}
	return &state->ipAddress;
}
inline asINT64 GetPlayerTimestamp(void* player)
{
	auto state = g_SE->GetPlayerStateP(player);
	if (!state)
	{
		return 0;
	}
	return state->timeStamp;
}
inline CString* GetPlayerSteamId(void* player)
{
	auto state = g_SE->GetPlayerStateP(player);
	if (!state)
	{
		return TempString("");
	}
	return &state->steamId;
}	
inline void SE_Sprintf_Generic(asIScriptGeneric* gen)
{
	CString* _format = static_cast<CString*>(gen->GetArgAddress(0));
	std::string format = _format->c_str();
	ScopedString result(AsGenericFormat(gen, format, 1));
	gen->SetReturnObject(result.get());
}
inline void SE_Printf_Generic(asIScriptGeneric* gen)
{
	CString* _format = static_cast<CString*>(gen->GetArgAddress(0));
	if (_format && !_format->empty())
	{
		std::string format = _format->c_str();
		ScopedString result(AsGenericFormat(gen, format, 1));
		gen->SetReturnObject(result.get());
		SERVER_PRINT(result.get()->c_str());
	}
}
inline void SE_Executef_Generic(asIScriptGeneric* gen)
{

	CString* _format = static_cast<CString*>(gen->GetArgAddress(0));
	if (_format && !_format->empty())
	{
		std::string format = _format->c_str();
		std::string finalResult = AsGenericFormat(gen, format, 1);
		SERVER_COMMAND((char*)finalResult.c_str());
	}
}
static asINT64 Dict_GetLong(void* dict, CString& key)
{
	CDictHelper helper(dict);
	CScriptDictValue* v = helper.getByName(key);
	if (!v)
		return 0;
	int typeId = v->GetTypeId();
	if (isNumericType(typeId))
	{
		if (IsFloatingType(typeId))
		{
			double val = v->m_valueFlt;
			return (asINT64)val;
		}
		else
			return v->m_valueInt;
	}
	return 0;
}
static bool Dict_GetBool(void* dict, CString& key)
{
	CDictHelper helper(dict);
	CScriptDictValue* v = helper.getByName(key);
	if (!v)
		return false;
	int typeId = v->GetTypeId();
	if (isNumericType(typeId))
	{
		if (IsFloatingType(typeId))
		{
			bool val = v->m_valueFlt != 0;
			return val;
		}
		else
			return v->m_valueInt != 0;
	}
	return false;
}
static asINT32 Dict_GetInt(void* dict, CString& key)
{
	CDictHelper helper(dict);
	CScriptDictValue* v = helper.getByName(key);
	if (!v)
		return 0;
	int typeId = v->GetTypeId();
	if (isNumericType(typeId))
	{
		if (IsFloatingType(typeId))
		{
			double val = v->m_valueFlt;
			return (asINT32)val;
		}
		else
			return v->m_valueInt;
	}
	return 0;
}
static float Dict_GetFloat(void* dict, CString& key)
{
	CDictHelper helper(dict);
	CScriptDictValue* v = helper.getByName(key);
	if (!v)
		return 0;
	int typeId = v->GetTypeId();
	if (isNumericType(typeId))
	{
		if (IsFloatingType(typeId))
		{
			double val = v->m_valueFlt;
			return (float)val;
		}
		else
			return (float)v->m_valueInt;
	}
	return 0;
}
static void* Dict_GetDict(void* dict, CString& key)
{
	CDictHelper helper(dict);
	CScriptDictValue* v = helper.getByName(key);
	if (!v)
		return nullptr;
	int typeId = v->GetTypeId();
	if (typeId == AS_TYPEID_DICTIONARY)
	{
		auto obj = (void*)v->GetAddressOfValue();
		GetASEngine()->AddRefScriptObject(obj, GetASEngine()->GetTypeInfoById(typeId));
		return obj;
	}
	if (typeId == AS_TYPEID_DICTIONARY_HANDLE)
	{
		return v->m_valueObj;
	}
	return nullptr;
}
static double Dict_GetDouble(void* dict, CString& key)
{
	CDictHelper helper(dict);
	CScriptDictValue* v = helper.getByName(key);
	if (!v)
		return 0;
	int typeId = v->GetTypeId();
	if (isNumericType(typeId))
	{
		if (IsFloatingType(typeId))
		{
			double val = v->m_valueFlt;
			return (double)val;
		}
		else
			return (double)v->m_valueInt;
	}
	return 0;
}
static void* Dict_GetString(void* dict, CString& key)
{
	CDictHelper helper(dict);
	CScriptDictValue* v = helper.getByName(key);
	if (!v)
		return TempString("");
	int typeId = v->GetTypeId();
	if (typeId == AS_TYPEID_STRING)
	{
		return (void*)v->GetAddressOfValue();
	}
	std::string out;
	if (typeId == asTYPEID_INT8)
	{
		out = std::to_string(*(char*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_INT16)
	{
		out = std::to_string(*(short*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_INT32)
	{
		out = std::to_string(*(int*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_INT64)
	{
		out = std::to_string(*(asINT64*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_UINT8)
	{
		out = std::to_string(*(unsigned char*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_UINT16)
	{
		out = std::to_string(*(unsigned short*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_UINT32)
	{
		out = std::to_string(*(unsigned int*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_UINT64)
	{
		out = std::to_string(*(asQWORD*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_FLOAT)
	{
		out = std::to_string(*(float*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_DOUBLE)
	{
		out = std::to_string(*(double*)v->GetAddressOfValue()).c_str();
	}
	else if (typeId == asTYPEID_BOOL)
	{
		out = (*(bool*)v->GetAddressOfValue()) ? "true" : "false";
	}
	return TempString(out.c_str());
}

#if _DEBUG
typedef bool (AS_CALL* TestGetItemInfo)(void* pThis, void *pNext, void* pData);
TestGetItemInfo oTGI = nullptr;
static bool htgiHk = false;
bool AS_CALL hookTGI(void* pThis, void* pNext, void* pData) {

	if (oTGI)
	{
		bool res = oTGI(pThis, pNext, pData);
		*(int*)((char*)pData + 0x0) = 2;
		*(int*)((char*)pData + 0x4) = 1;
		*(int*)((char*)pData + 0xC) = 350;
		return res;

	}
	return false;

}
static void TestMethod(void* pThis, int idx)
{
	if (htgiHk)
		return;
	if (pThis)
	{
		htgiHk = true;
		void** vtable = *(void***)pThis;
		for (size_t i = idx; i <= idx ; i++)
		{
			oTGI = (TestGetItemInfo)vtable[i];
			unsigned long oldProt;
			if (SetMemoryWritable(&vtable[i], sizeof(void*), true, oldProt)) {
				vtable[i] = (void*)(uintptr_t)hookTGI;
				SetMemoryWritable(&vtable[i], sizeof(void*), false, oldProt);
			}
		}

		return;
	}
}
static void TestRegs(CASDocumentation* pASDoc, asIScriptEngine* engine)
{
	engine->RegisterObjectMethod(
		"CBasePlayerItem", "void Test(int idx)", asFUNCTION(TestMethod), asCALL_CDECL_OBJFIRST
	);
}
#endif



void AngelScript_Expand()
{
	ASEXT_RegisterScriptBuilderDefineCallback([](CScriptBuilder* pScriptBuilder) {
		ASEXT_CScriptBuilder_DefineWord(pScriptBuilder, "SE");
		ASEXT_CScriptBuilder_DefineWord(pScriptBuilder, "SE_MYSQL");
		});


	ASEXT_RegisterDirInitCallback([](CASDirectoryList* pASDirList) {
		//ASEXT_CreateDirectory(pASDirList, "test/path", ASFlag_Plugin, ASFileAccessControl_Read | ASFileAccessControl_Write, true, 0);

		});

	ASEXT_RegisterDocInitCallback([](CASDocumentation* pASDoc) {
		g_SE = new SvenEnhancerAs();
		asDoc = pASDoc;
		asIScriptEngine* engine = GetASEngine();

		//Hook module Discard for detecting plugin unload
		auto tempModule = engine->GetModule("TEMP_MODULE_SE_123", asGM_ALWAYS_CREATE);
		if (tempModule) {
			void** vtable = *(void***)tempModule;
			//3= Discard();
			oDiscard = (DiscardFn)vtable[3];
			unsigned long oldProt;
			if (SetMemoryWritable(&vtable[3], sizeof(void*), true, oldProt)) {
				vtable[3] = (void*)(uintptr_t)hookDiscard;
				SetMemoryWritable(&vtable[3], sizeof(void*), false, oldProt);
			}
			//Remove temporary module
			tempModule->Discard();
			is_hooking = false;
		}

		InitializeGlobalTypes(engine);
#if _DEBUG
		TestRegs(pASDoc, engine);
#endif
		//RegsiterObject<SvenEnhancerAs>("Sven
		// Enhancer", engine, asOBJ_REF | asOBJ_NOCOUNT);
		//RegsiterObject<SvenEnhancerEnt>("SvenEnhancerEntity", engine);
		engine->RegisterObjectType("SvenEnhancer", 0, asOBJ_REF | asOBJ_NOCOUNT);
		engine->RegisterObjectType("SvenEnhancerEntity", 0, asOBJ_REF | asOBJ_NOCOUNT);
		engine->RegisterObjectType("SvenEnhancerEvent", 0, asOBJ_REF | asOBJ_NOCOUNT);
		engine->RegisterObjectType("SvenEnhancerFile", 0, asOBJ_REF | asOBJ_NOCOUNT);
		//engine->RegisterGlobalFunction("JValue@ JsonParse(string& in input)", asFunctionPtr(Json_Parse), asCALL_CDECL);
		//engine->RegisterGlobalFunction("JValue@ JsonParseFromFile(string& in path)", asFunctionPtr(Json_ParseFromFile), asCALL_CDECL);
		//engine->RegisterGlobalFunction("JValue@ JsonParseFromObject(ref @)", asFunctionPtr(Json_ParseObject), asCALL_CDECL);

		RegisterJValue(engine);
		RegisterTValue(engine);
		RegisterMysqlAngelScript(engine);
		RegisterSqliteAngelScript(engine);
		RegisterSEMessageContext(pASDoc, engine);
		RegisterSEEventsContext(pASDoc, engine);

		//Register RestClient
		RestClient::RegisterAngelScript(pASDoc, engine);
		WebSocketClient::RegisterAngelScript(pASDoc, engine);
		RegisterCallBackItem(pASDoc, engine);
		RegisterCallbackMethods(pASDoc, engine);

		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"dictionary@+ get_globals()",
			asMETHOD(SvenEnhancerAs, getGlobals),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod("SvenEnhancer", "string& Interpolate(string& in input, dictionary@ params = null) const", asMETHOD(SvenEnhancerAs, Interpolate), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "string& Fmt(string& in input, dictionary@ params = null) const", asMETHOD(SvenEnhancerAs, Interpolate), asCALL_THISCALL);

		engine->RegisterObjectMethod(
			"string",
			"string& Fmt(dictionary@ params = null) const",
			asFUNCTION(String_Interpolate),
			asCALL_CDECL_OBJFIRST
		);

		engine->RegisterObjectMethod("SvenEnhancer", "string& get_VERSION() const", asMETHOD(SvenEnhancerAs, Version), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "string& InfoKeyValue(string&in info, string&in key) const", asMETHOD(SvenEnhancerAs, InfoKeyValue), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "string& GetRawSayText() const", asMETHOD(SvenEnhancerAs, GetRawSayText), asCALL_THISCALL);

		engine->RegisterObjectMethod("SvenEnhancer", "JValue@ JsonParse(string& in input)", asMETHOD(SvenEnhancerAs, Json_Parse), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "JValue@ JsonParseFromFile(string& in path)", asMETHOD(SvenEnhancerAs, Json_ParseFromFile), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "JValue@ JsonParseFromObject(?&in obj)", asMETHOD(SvenEnhancerAs, Json_ParseObjectV2), asCALL_THISCALL);

		engine->RegisterObjectMethod("SvenEnhancer", "TValue@ TomlParse(string& in input)", asMETHOD(SvenEnhancerAs, Toml_Parse), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "TValue@ TomlParseFromFile(string& in path)", asMETHOD(SvenEnhancerAs, Toml_ParseFromFile), asCALL_THISCALL);

		engine->RegisterObjectMethod("SvenEnhancer", "bool MySql_Loaded()", asMETHOD(SvenEnhancerAs, MySql_Loaded), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "MySqlConnection@ MySql_CreateConnection(MySqlConnectionConfig& in config)", asMETHOD(SvenEnhancerAs, MySqlConnection_Create), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "void PluginExit()", asMETHOD(SvenEnhancerAs, PluginExit), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "string& HMAC_SHA1(string& in key, string& in data) const", asMETHOD(SvenEnhancerAs, HMAC_SHA1AS), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "string& HMAC_SHA256(string& in key, string& in data) const", asMETHOD(SvenEnhancerAs, HMAC_SHA256AS), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "string& MD5(string& in data) const", asMETHOD(SvenEnhancerAs, MD5AS), asCALL_THISCALL);

		engine->RegisterObjectMethod("SvenEnhancer", "string& Base64_Encode(string& in data) const", asMETHOD(SvenEnhancerAs, BASE64Encode), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "string& Base64_Decode(string& in data) const", asMETHOD(SvenEnhancerAs, BASE64Decode), asCALL_THISCALL);

		//engine->RegisterObjectMethod("SvenEnhancer", "JValue@ JsonParseFromObject(ref @)", asMETHOD(SvenEnhancerAs, Json_ParseObject), asCALL_THISCALL);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"bool SetPDataInt(CBaseEntity@ ent, int offset, int value, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, SetPDataInt),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"int GetPDataInt(CBaseEntity@ ent, int offset, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, GetPDataInt),
			asCALL_THISCALL
		);

		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"bool SetPDataUInt(CBaseEntity@ ent, int offset, uint value, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, SetPDataUInt),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"uint GetPDataUInt(CBaseEntity@ ent, int offset, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, GetPDataUInt),
			asCALL_THISCALL
		);

		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"bool SetPDataBool(CBaseEntity@ ent, int offset, bool value, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, SetPDataBool),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"bool GetPDataBool(CBaseEntity@ ent, int offset, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, GetPDataBool),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"bool SetPDataFloat(CBaseEntity@ ent, int offset, float value, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, SetPDataFloat),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"float GetPDataFloat(CBaseEntity@ ent, int offset, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, GetPDataFloat),
			asCALL_THISCALL
		);

		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"bool SetPDataShort(CBaseEntity@ ent, int offset, int16 value, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, SetPDataShort),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"int16 GetPDataShort(CBaseEntity@ ent, int offset, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, GetPDataShort),
			asCALL_THISCALL
		);

		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"bool SetPDataUShort(CBaseEntity@ ent, int offset, uint16 value, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, SetPDataUShort),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"uint16 GetPDataUShort(CBaseEntity@ ent, int offset, int linuxdiff = 12)",
			asMETHOD(SvenEnhancerEnt, GetPDataUShort),
			asCALL_THISCALL
		);

		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"dictionary@+ GetData(CBaseEntity@ entity)",
			asMETHOD(SvenEnhancerEnt, GetDataByEntity),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"dictionary@+ GetData(edict_t@ edict)",
			asMETHOD(SvenEnhancerEnt, GetDataByEdict),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerEntity",
			"dictionary@+ GetData(int index)",
			asMETHOD(SvenEnhancerEnt, GetData),
			asCALL_THISCALL
		);

		engine->RegisterObjectMethod(
			"SvenEnhancerFile",
			"array<string>@ GetFiles(string&in path, bool includeDirectory = false, string&in filter = \"\", bool recursive = false)",
			asMETHOD(SvenEnhancerFile, GetFiles),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerFile",
			"bool Exists(string&in path)",
			asMETHOD(SvenEnhancerFile, Exists),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancerFile",
			"bool IsDirectory(string&in path)",
			asMETHOD(SvenEnhancerFile, IsDirectory),
			asCALL_THISCALL
		);

		ASEXT_RegisterFuncDef(pASDoc, "callback for ClientCmd", "int ClientCmdCallback(edict_t@ edict, CallbackItem@ item = null)");
		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"bool RegisterClientCmd(string&in cmd, ClientCmdCallback@ callback, int order = 9999)",
			asMETHOD(SvenEnhancerAs, RegisterClientCmd),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"bool UnregisterClientCmd(string&in cmd, ClientCmdCallback@ callback)",
			asMETHOD(SvenEnhancerAs, UnregisterClientCmd),
			asCALL_THISCALL
		);
		ASEXT_RegisterFuncDef(pASDoc, "callback for ServerCmd", "void ServerCmdCallback(CallbackItem@ item = null)");

		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"bool RegisterServerCmd(string&in cmd, ServerCmdCallback@ callback, int order = 9999)",
			asMETHOD(SvenEnhancerAs, RegisterServerCmd),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"bool UnregisterServerCmd(string&in cmd, ServerCmdCallback@ callback)",
			asMETHOD(SvenEnhancerAs, UnregisterServerCmd),
			asCALL_THISCALL
		);

		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"bool ClientCmd(edict_t@ edict, string&in cmd)",
			asMETHOD(SvenEnhancerAs, ClientCmd),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"bool ClientCmd(uint index, string&in cmd)",
			asMETHOD(SvenEnhancerAs, ClientCmdI),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"string& SQLiteEscape(string&in input)",
			asMETHOD(SvenEnhancerAs, SqliteEscape),
			asCALL_THISCALL
		);
		engine->RegisterEnumValue("FCVAR", "FCVAR_NONE", 0);

		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"Cvar@ RegisterCvar(string&in name, string&in value=\"\", FCVAR flags = FCVAR_NONE, float flValue = 0)",
			asMETHOD(SvenEnhancerAs, RegisterCvar),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"Cvar@ GetCvar(string&in name)",
			asMETHOD(SvenEnhancerAs, GetCvar),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"CBaseEntity",
			"dictionary@+ GetData()",
			asFunctionPtr(GetEntityData),
			asCALL_CDECL_OBJFIRST
		);
		engine->RegisterObjectMethod(
			"CBasePlayer",
			"dictionary@+ GetData()",
			asFunctionPtr(GetEntityData),
			asCALL_CDECL_OBJFIRST
		);


		engine->RegisterObjectMethod(
			"CBasePlayer",
			"string& IpAddress()",
			asFunctionPtr(GetPlayerIpAddress),
			asCALL_CDECL_OBJFIRST
		);

		engine->RegisterObjectMethod(
			"CBasePlayer",
			"time_t Timestamp()",
			asFunctionPtr(GetPlayerTimestamp),
			asCALL_CDECL_OBJFIRST
		);

		engine->RegisterObjectMethod(
			"CBasePlayer",
			"string& SteamId()",
			asFunctionPtr(GetPlayerSteamId),
			asCALL_CDECL_OBJFIRST
		);

		engine->RegisterObjectMethod(
			"CBaseMonster",
			"dictionary@+ GetData()",
			asFunctionPtr(GetEntityData),
			asCALL_CDECL_OBJFIRST
		);
		engine->RegisterObjectMethod(
			"edict_t",
			"dictionary@+ GetData()",
			asFunctionPtr(GetEdictData),
			asCALL_CDECL_OBJFIRST
		);

		for (int i = 0; i <= 13; i++)
		{
			std::string sig = "string Sprintf(const string &in format";
			for (int x = 0; x < i; x++)
				sig += ", ?&in";
			sig += ")";
			engine->RegisterObjectMethod(
				"SvenEnhancer",
				sig.c_str(),
				asFUNCTION(SE_Sprintf_Generic),
				asCALL_GENERIC
			);
		}
		for (int i = 0; i <= 13; i++)
		{
			std::string sig = "void Printf(const string &in format";
			for (int x = 0; x < i; x++)
				sig += ", ?&in";
			sig += ")";
			engine->RegisterObjectMethod(
				"SvenEnhancer",
				sig.c_str(),
				asFUNCTION(SE_Printf_Generic),
				asCALL_GENERIC
			);
		}
		for (int i = 0; i <= 13; i++)
		{
			std::string sig = "void Commandf(const string &in format";
			for (int x = 0; x < i; x++)
				sig += ", ?&in";
			sig += ")";
			engine->RegisterObjectMethod(
				"SvenEnhancer",
				sig.c_str(),
				asFUNCTION(SE_Executef_Generic),
				asCALL_GENERIC
			);
		}
		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"void QueryClientCvarValue(int index, string&in queryName)",
			asMETHOD(SvenEnhancerAs, QueryClientCvarValueI),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"void QueryClientCvarValue(edict_t@ edict, string&in queryName)",
			asMETHOD(SvenEnhancerAs, QueryClientCvarValue),
			asCALL_THISCALL
		);
		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"void QueryClientCvarValue2(int index, string&in queryName, int requestId)",
			asMETHOD(SvenEnhancerAs, QueryClientCvarValue2I),
			asCALL_THISCALL
		);

		engine->RegisterObjectMethod(
			"SvenEnhancer",
			"void QueryClientCvarValue2(edict_t@ edict, string&in queryName, int requestId)",
			asMETHOD(SvenEnhancerAs, QueryClientCvarValue2),
			asCALL_THISCALL
		);

		ASEXT_RegisterGlobalProperty(pASDoc, "Sven Enhancer", "SvenEnhancer@ SE", &g_SE);
		ASEXT_RegisterGlobalProperty(pASDoc, "Sven Enhancer Entity", "SvenEnhancerEntity SE_ENT", &g_SEEnt);
		ASEXT_RegisterGlobalProperty(pASDoc, "Sven Enhancer Event", "SvenEnhancerEvent SE_EVENT", &g_SEEvent);
		ASEXT_RegisterGlobalProperty(pASDoc, "Sven Enhancer File", "SvenEnhancerFile SE_FILE", &g_SEFile);


		engine->RegisterObjectMethod(
			"dictionary", "string& GetString(string&in key) const", asFUNCTION(Dict_GetString), asCALL_CDECL_OBJFIRST
		);
		engine->RegisterObjectMethod(
			"dictionary", "bool GetBool(string&in key) const", asFUNCTION(Dict_GetBool), asCALL_CDECL_OBJFIRST
		);
		engine->RegisterObjectMethod(
			"dictionary", "int GetInt(string&in key) const", asFUNCTION(Dict_GetInt), asCALL_CDECL_OBJFIRST
		);
		engine->RegisterObjectMethod(
			"dictionary", "int64 GetLong(string&in key) const", asFUNCTION(Dict_GetLong), asCALL_CDECL_OBJFIRST
		);
		engine->RegisterObjectMethod(
			"dictionary", "float GetFloat(string&in key) const", asFUNCTION(Dict_GetFloat), asCALL_CDECL_OBJFIRST
		);
		engine->RegisterObjectMethod(
			"dictionary", "double GetDouble(string&in key) const", asFUNCTION(Dict_GetDouble), asCALL_CDECL_OBJFIRST
		);
		engine->RegisterObjectMethod(
			"dictionary", "dictionary@ GetDict(string&in key) const", asFUNCTION(Dict_GetDict), asCALL_CDECL_OBJFIRST
		);
		engine->RegisterObjectType("SEVoiceState", 0, asOBJ_REF | asOBJ_NOCOUNT);
		engine->RegisterObjectProperty("SEVoiceState", "bool Muted", asOFFSET(VoiceState, isMuted));
		engine->RegisterObjectProperty("SEVoiceState", "int TeamId", asOFFSET(VoiceState, teamId));
		engine->RegisterObjectProperty("SEVoiceState", "bool IsAdmin", asOFFSET(VoiceState, isAdmin));
		engine->RegisterObjectProperty("SEVoiceState", "int Level", asOFFSET(VoiceState, level));
		engine->RegisterObjectProperty("SvenEnhancer", "int Voice_MinLevel", asOFFSET(SvenEnhancerAs, voice_MinLevel));
		engine->RegisterObjectProperty("SvenEnhancer", "bool Voice_AdminOnly", asOFFSET(SvenEnhancerAs, voice_AdminOnly));
		engine->RegisterObjectProperty("SvenEnhancer", "bool Voice_Disabled", asOFFSET(SvenEnhancerAs, voice_Disabled));
		engine->RegisterObjectMethod("SvenEnhancer", "SEVoiceState@ GetVoiceState(int index) const", asMETHOD(SvenEnhancerAs, GetVoiceState), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "SEVoiceState@ GetVoiceState(edict_t@ edict) const", asMETHOD(SvenEnhancerAs, GetVoiceStateE), asCALL_THISCALL);

		engine->RegisterObjectType("SEPlayerState", 0, asOBJ_REF | asOBJ_NOCOUNT);
		engine->RegisterObjectProperty("SEPlayerState", "const string IPAddress", asOFFSET(PlayerState, ipAddress));
		engine->RegisterObjectProperty("SEPlayerState", "const string SteamId", asOFFSET(PlayerState, steamId));
		engine->RegisterObjectProperty("SEPlayerState", "const int timeStamp", asOFFSET(PlayerState, timeStamp));
		engine->RegisterObjectMethod("SvenEnhancer", "SEPlayerState@ GetPlayerState(int index) const", asMETHOD(SvenEnhancerAs, GetPlayerState), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "SEPlayerState@ GetPlayerState(edict_t@ edict) const", asMETHOD(SvenEnhancerAs, GetPlayerStateE), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancer", "SEPlayerState@ GetPlayerState(CBasePlayer@ player) const", asMETHOD(SvenEnhancerAs, GetPlayerStateP), asCALL_THISCALL);

		// translations
		engine->RegisterObjectType("SvenEnhancerLang", 0, asOBJ_REF | asOBJ_NOCOUNT);
		engine->RegisterObjectMethod("SvenEnhancerLang", "bool Load(const string&in path, bool isInline = false)", asMETHOD(SvenEnhancerLang, Load), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancerLang", "void Set(const string&in lang, const string&in key, const string&in text, bool isInline = false)", asMETHOD(SvenEnhancerLang, Set), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancerLang", "string& Get(CBasePlayer@ player, const string&in key, dictionary@+ params = null)", asMETHOD(SvenEnhancerLang, Get), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancerLang", "string& GetLang(const string&in lang, const string&in key, dictionary@+ params = null)", asMETHOD(SvenEnhancerLang, GetLang), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancerLang", "void SetDefaultLanguage(const string&in lang)", asMETHOD(SvenEnhancerLang, SetDefaultLanguage), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancerLang", "string& GetDefaultLanguage()", asMETHOD(SvenEnhancerLang, GetDefaultLanguage), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancerLang", "void SetPlayerLanguage(CBasePlayer@ player, const string&in lang)", asMETHOD(SvenEnhancerLang, SetPlayerLanguage), asCALL_THISCALL);
		engine->RegisterObjectMethod("SvenEnhancerLang", "string& GetPlayerLanguage(CBasePlayer@ player)", asMETHOD(SvenEnhancerLang, GetPlayerLanguage), asCALL_THISCALL);
		engine->RegisterObjectMethod("string", "string& Tr(CBasePlayer@ player = null, dictionary@+ params = null) const",
			asFUNCTION(String_Translate), asCALL_CDECL_OBJFIRST);
		engine->RegisterObjectMethod("SvenEnhancer", "string& LangParam(const string&in key, CBasePlayer@ player, dictionary@+ params = null) const",
			asFUNCTION(SE_LangParam), asCALL_CDECL_OBJFIRST);
		ASEXT_RegisterGlobalProperty(pASDoc, "Sven Enhancer Lang", "SvenEnhancerLang SE_LANG", &g_SELang);



		RegisterGHooksAS(pASDoc, engine);
		});
}




static std::unordered_set<std::string> ignored_clcmds = {

};
bool Angelscript_ClientCommand(edict_t* edict) {
	std::string cmd = CMD_ARGV(0);
	// copied before the game sees the command: its say handling can cut trailing UTF-8 bytes
	bool isSay = cmd == "say" || cmd == "say_team";
	const char* args = isSay ? CMD_ARGS() : nullptr;
	g_RawSayText = args ? args : "";
	if (g_RawSayText.size() >= 2 && g_RawSayText.front() == '"' && g_RawSayText.back() == '"')
		g_RawSayText = g_RawSayText.substr(1, g_RawSayText.size() - 2);
	if (cmd == "svenenhancer")
	{
		auto adminState = GetAdminState(edict);
		char msg[150];
		if (CMD_ARGC() > 1 && adminState.isOwner)
		{
			const char* subcmd = CMD_ARGV(1);
			if (!subcmd)
				return false;
			if (!strcmp(subcmd, "flushadmins"))
			{
				LoadAdmins();
				CLIENT_PRINTF(
					edict,
					print_console,
					"[SE] Admins Reloaded\n"
				);
				return false;
			}
		}
		if (adminState.isOwner)
		{
			sprintf(msg, "Sven Enhancer: v%.2f\nDate: %s\nflushadmins: Reload admins list\n", SE_VERSION_FLOAT, SE_DATE);
		}
		else
		{
			sprintf(msg, "Sven Enhancer: v%.2f\nDate: %s\n", SE_VERSION_FLOAT, SE_DATE);

		}

		CLIENT_PRINTF(
			edict,
			print_console,
			msg
		);
		SET_META_RESULT(MRES_SUPERCEDE);

		return true;
	}
	if (ignored_clcmds.contains(cmd))
	{
		return false;
	}
	int r = g_SE->TriggerClientCmd(edict, cmd);
	if (r)
	{
		SET_META_RESULT(MRES_SUPERCEDE);
		return true;
	}
	return false;

}
void Angelscript_ServerExecute() {
	auto cmd = CMD_ARGS();
	SET_META_RESULT(MRES_IGNORED);

}

void Angelscript_ServerCommand(char* cmd) {
	SET_META_RESULT(MRES_IGNORED);
}
//Map End
void Angelscript_ServerDeactivate()
{
	//Release all entity data
	g_SEEnt.ClearAllEntityData();
}

void Angelscript_ClientDisconnect(edict_t* edict) {
	if (!edict) return;
	//Clear player data
	g_SEEnt.ClearPlayerData(ENTINDEX(edict));
	g_SELang.ForgetPlayer(ENTINDEX(edict));
}

//Map Start
void Angelscript_ServerActivate(edict_t* pEdictList, int edictCount, int clientMax)
{
}

void Angelscript_OnModuleDiscard(asIScriptModule* module)
{
	WebSocketClient::OnModuleDiscard(module);
	g_SE->PluginExitIntl(module);
}
void AngelScript_Cleanup() {
	if (g_SE && g_SE->pDictionary)
	{

	}
}

