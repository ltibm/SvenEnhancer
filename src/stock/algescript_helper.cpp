#include <svenenhancer.h>

#pragma region Dictionary
int CScriptDictValue::GetTypeId()
{
	return m_typeId;
}
const void* CScriptDictValue::GetAddressOfValue() const
{
	if ((m_typeId & asTYPEID_MASK_OBJECT) && !(m_typeId & asTYPEID_OBJHANDLE))
	{
		return m_valueObj;
	}
	return reinterpret_cast<const void*>(&m_valueObj);
}

namespace
{
	// Looked up once per engine: helpers are created for every dictionary that is read or written.
	struct DictApi
	{
		asIScriptEngine* engine = nullptr;
		int stringTypeId = 0;
		asITypeInfo* type = nullptr;
		asIScriptFunction* opIndex = nullptr;
		asIScriptFunction* getKeys = nullptr;
		asIScriptFunction* exists = nullptr;
		asIScriptFunction* set = nullptr;
	};
	const DictApi& GetDictApi(asIScriptEngine* engine)
	{
		static DictApi api;
		if (api.engine != engine)
		{
			api.engine = engine;
			api.stringTypeId = engine->GetTypeIdByDecl("string");
			api.type = engine->GetTypeInfoByDecl("dictionary");
			api.opIndex = api.type->GetMethodByDecl("dictionaryValue &opIndex(const string &in)");
			api.getKeys = api.type->GetMethodByName("getKeys");
			api.exists = api.type->GetMethodByName("exists");
			api.set = api.type->GetMethodByDecl("void set(const string&in, const ?&in)");
		}
		return api;
	}
}

CDictHelper::CDictHelper(void* base)
{
	basePtr = base;
	engine = GetASEngine();
	const DictApi& api = GetDictApi(engine);
	stringTypeId = api.stringTypeId;
	dictType = api.type;
	fnOpIndex = api.opIndex;
	fnGetKeys = api.getKeys;
	fnExists = api.exists;
	fnSet = api.set;
}
CScriptArray* CDictHelper::getKeys()
{
	if (!basePtr)
		return nullptr;
	auto ctx = initContext(fnGetKeys);
	auto tid = fnGetKeys->GetReturnTypeId();;
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto type = engine->GetTypeInfoById(tid);
		auto r = static_cast<CScriptArray*>(ctx->GetReturnObject());
		engine->AddRefScriptObject(r, type);
		engine->ReturnContext(ctx);
		return r;
	}
	engine->ReturnContext(ctx);
	return nullptr;
}
// Reads the keys through the script's own getKeys(). The dictionary iterator functions
// of asext crash on some server builds.
std::vector<std::string> CDictHelper::getKeysV2()
{
	std::vector<std::string> keys;
	CScriptArray* names = getKeys();
	if (!names)
		return keys;
	const size_t size = names->size();
	for (size_t i = 0; i < size; i++)
		keys.push_back(static_cast<CString*>(Array_At(names, i))->c_str());
	engine->ReleaseScriptObject(names, engine->GetTypeInfoByDecl("array<string>"));
	return keys;
}

CScriptDictValue* CDictHelper::getByName(std::string name)
{
	CString str{};
	str.assign(name.c_str(), name.size());
	auto value = getByName(str);
	str.dtor();
	return value;
}

CScriptDictValue* CDictHelper::getByName(CString& name)
{
	if (!basePtr)
		return nullptr;
	auto ctx = initContext(fnOpIndex);
	ctx->SetArgObject(0, &name);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto obj = ctx->GetReturnAddress();
		engine->ReturnContext(ctx);
		return static_cast<CScriptDictValue*>(obj);
	}
	//added missed
	engine->ReturnContext(ctx);
	return nullptr;
}
CString& CDictHelper::getString(CString& name)
{
	// TODO: insert return statement here
	auto v = getByName(name);
	if (v && v->GetTypeId() == stringTypeId)
	{

		return *(CString*)v->GetAddressOfValue();
	}
	return *TempString("");
}
void CDictHelper::setByName(CString& name, void* obj, int typeId)
{
	if (!basePtr)
		return;
	ASEXT_CScriptDictionary_Set((CScriptDictionary*)basePtr, &name, obj, typeId);
	/*
	auto ctx = this->initContext(this->fnSet);
	ctx->SetArgObject(0, &name);
	ctx->SetArgVarType(1, obj, typeId);
	ctx->Execute();*/
}
bool CDictHelper::keyExists(CString& name)
{
	if (!basePtr)
		return false;
	return ASEXT_CScriptDictionary_Exists((CScriptDictionary*)basePtr, &name);
	/*auto ctx = this->initContext(this->fnExists);
	ctx->SetArgObject(0, &name);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto obj = ctx->GetReturnByte();
		return obj;
	}
	return false;*/
}
std::string CDictHelper::getStdString(CString& name, std::string fmt)
{
	auto v = getByName(name);
	if (v)
	{
		if (fmt.size() > 0)
		{
			fmt = "%" + fmt;
		}
		auto typeId = v->GetTypeId();
		char buffer[100];
		if (typeId == stringTypeId)
		{
			CString c = *(CString*)v->GetAddressOfValue();
			return c.c_str();
		}
		else if (typeId == asTYPEID_INT64)
		{
			asINT64 l;
			l = v->m_valueInt;
			//v->Get(this->engine, l);
			if (fmt.size() > 0)
			{
				sprintf(buffer, fmt.c_str(), l);
				return buffer;
			}
			return std::to_string(l);
		}
		else if (typeId == asTYPEID_DOUBLE)
		{
			double d;
			//v->Get(this->engine, d);
			d = v->m_valueFlt;
			if (fmt.size() > 0)
			{
				sprintf(buffer, fmt.c_str(), d);
				return buffer;
			}
			return std::to_string(d);
		}
	}
	return std::string();
}
size_t CDictHelper::Size()
{
	return ASEXT_CScriptDictionary_GetSize((CScriptDictionary*)basePtr);;
}
asIScriptContext* CDictHelper::initContext(asIScriptFunction* fn)
{
	auto ctx = engine->RequestContext();
	ctx->Prepare(fn);
	ctx->SetObject(basePtr);
	return ctx;
}
#pragma endregion


#pragma region DateTime
CDateTimeHelper::CDateTimeHelper(void* base)
{
	basePtr = base;
	auto manager = ASEXT_GetServerManager();
	this->engine = manager->scriptEngine;
	// looked up once per engine, not for every DateTime that is read or written
	static asIScriptEngine* cachedEngine = nullptr;
	static asITypeInfo* cachedType = nullptr;
	static std::unordered_map<std::string, asIScriptFunction*> cachedDefs;
	if (cachedEngine != this->engine)
	{
		cachedEngine = this->engine;
		cachedType = engine->GetTypeInfoByDecl("DateTime");
		cachedDefs.clear();
		for (const char* method : { "GetSeconds", "GetMinutes", "GetHour", "GetDayOfMonth", "GetMonth", "GetYear",
			"SetSeconds", "SetMinutes", "SetHour", "SetDayOfMonth", "SetMonth", "SetYear" })
		{
			cachedDefs[method] = cachedType->GetMethodByName(method);
		}
	}
	this->dateTimeType = cachedType;
	this->funcDefs = &cachedDefs;
}
asUINT CDateTimeHelper::GetSeconds()
{
	auto ctx = this->initContext("GetSeconds");
	ctx->SetObject(this->basePtr);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto res= ctx->GetReturnDWord();
		engine->ReturnContext(ctx);
		return res;

	}
	engine->ReturnContext(ctx);

	return asUINT();
}
asUINT CDateTimeHelper::GetMinutes()
{
	auto ctx = this->initContext("GetMinutes");
	ctx->SetObject(this->basePtr);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto r= ctx->GetReturnDWord();
		engine->ReturnContext(ctx);
		return r;
	}
	engine->ReturnContext(ctx);
	return asUINT();
}
asUINT CDateTimeHelper::GetHour()
{
	auto ctx = this->initContext("GetHour");
	ctx->SetObject(this->basePtr);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto r = ctx->GetReturnDWord();
		engine->ReturnContext(ctx);
		return r;
	}
	engine->ReturnContext(ctx);
	return asUINT();
}
asUINT CDateTimeHelper::GetDayOfMonth()
{
	auto ctx = this->initContext("GetDayOfMonth");
	ctx->SetObject(this->basePtr);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto r = ctx->GetReturnDWord();
		engine->ReturnContext(ctx);
		return r;
	}
	engine->ReturnContext(ctx);
	return asUINT();
}
asUINT CDateTimeHelper::GetMonth()
{
	auto ctx = this->initContext("GetMonth");
	ctx->SetObject(this->basePtr);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto r = ctx->GetReturnDWord();
		engine->ReturnContext(ctx);
		return r;
	}
	engine->ReturnContext(ctx);
	return asUINT();
}
asUINT CDateTimeHelper::GetYear()
{
	auto ctx = this->initContext("GetYear");
	ctx->SetObject(this->basePtr);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto r = ctx->GetReturnDWord();
		engine->ReturnContext(ctx);
		return r;
	}
	engine->ReturnContext(ctx);
	return asUINT();
}


void CDateTimeHelper::SetSeconds(asUINT v)
{
	auto ctx = this->initContext("SetSeconds");
	ctx->SetObject(this->basePtr);
	ctx->SetArgDWord(0, v);
	ctx->Execute();
	engine->ReturnContext(ctx);
}
void CDateTimeHelper::SetMinutes(asUINT v)
{
	auto ctx = this->initContext("SetMinutes");
	ctx->SetObject(this->basePtr);
	ctx->SetArgDWord(0, v);
	ctx->Execute();
	engine->ReturnContext(ctx);
}
void CDateTimeHelper::SetHour(asUINT v)
{
	auto ctx = this->initContext("SetHour");
	ctx->SetObject(this->basePtr);
	ctx->SetArgDWord(0, v);
	ctx->Execute();
	engine->ReturnContext(ctx);
}
void CDateTimeHelper::SetDayOfMonth(asUINT v)
{
	auto ctx = this->initContext("SetDayOfMonth");
	ctx->SetObject(this->basePtr);
	ctx->SetArgDWord(0, v);
	ctx->Execute();
	engine->ReturnContext(ctx);
}
void CDateTimeHelper::SetMonth(asUINT v)
{
	auto ctx = this->initContext("SetMonth");
	ctx->SetObject(this->basePtr);
	ctx->SetArgDWord(0, v);
	ctx->Execute();
	engine->ReturnContext(ctx);
}
void CDateTimeHelper::SetYear(asUINT v)
{
	auto ctx = this->initContext("SetYear");
	ctx->SetObject(this->basePtr);
	ctx->SetArgDWord(0, v);
	ctx->Execute();
	engine->ReturnContext(ctx);
}
void CDateTimeHelper::SetDate(asUINT year, asUINT month, asUINT day)
{
	SetYear(year);
	SetMonth(month);
	SetDayOfMonth(day);
}
void CDateTimeHelper::SetTime(asUINT hour, asUINT min, asUINT sec)
{
	SetHour(hour);
	SetMinutes(min);
	SetSeconds(sec);
}

void CDateTimeHelper::FillFromUnix(std::time_t t)
{
	std::tm* timeInfo = std::gmtime(&t);
	this->SetDate(timeInfo->tm_year + 1900, timeInfo->tm_mon + 1, timeInfo->tm_mday);
	this->SetTime(timeInfo->tm_hour, timeInfo->tm_min, timeInfo->tm_sec);
}

std::time_t CDateTimeHelper::ToUnix()
{
	std::tm timeInfo = {};
	timeInfo.tm_year = this->GetYear() - 1900;
	timeInfo.tm_mon = this->GetMonth() - 1;
	timeInfo.tm_mday = this->GetDayOfMonth();
	timeInfo.tm_hour = this->GetHour();
	timeInfo.tm_min = this->GetMinutes();
	timeInfo.tm_sec = this->GetSeconds();
	// the fields are UTC, like the ones FillFromUnix writes; mktime would read them as local time
#ifdef _WIN32
	return _mkgmtime(&timeInfo);
#else
	return timegm(&timeInfo);
#endif
}

asIScriptContext* CDateTimeHelper::initContext(std::string fnName)
{
	return initContext(funcDefs->at(fnName));
}

asIScriptContext* CDateTimeHelper::initContext(asIScriptFunction* fn)
{
	auto ctx = engine->RequestContext();
	ctx->Prepare(fn);
	ctx->SetObject(this->basePtr);
	return ctx;
}
#pragma endregion


#pragma region Any
CAnyHelper::CAnyHelper(void* base)
{
	this->basePtr = base;
	CASServerManager* manager = ASEXT_GetServerManager();
	this->engine = manager->scriptEngine;
	this->anyType = engine->GetTypeInfoByDecl("any");
	this->fnStore = this->anyType->GetMethodByDecl("void store(const ?&in)");
	this->fnRetrieve = this->anyType->GetMethodByDecl("bool retrieve(const ?&out)");
}

bool CAnyHelper::Retrieve(void* obj, int typeId)
{
	auto ctx = initContext(this->fnRetrieve);
	ctx->SetArgVarType(0, obj, typeId);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		auto r = ctx->GetReturnByte() != 0;
		engine->ReturnContext(ctx);
		return r;
	}
	engine->ReturnContext(ctx);
	return false;
}

void CAnyHelper::Store(void* obj, int typeId)
{
	auto ctx = initContext(this->fnStore);
	ctx->SetArgVarType(0, obj, typeId);
	if (ctx->Execute() == asEXECUTION_FINISHED)
	{
		
	}
	engine->ReturnContext(ctx);
}


asIScriptContext* CAnyHelper::initContext(asIScriptFunction* fn)
{
	auto ctx = engine->RequestContext();
	ctx->Prepare(fn);
	ctx->SetObject(this->basePtr);
	return ctx;
}

#pragma endregion


void CScriptAny2::FreeObject(asIScriptEngine* engine)
{
	// If it is a handle or a ref counted object, call release
	if (value.typeId & asTYPEID_MASK_OBJECT)
	{
		// Let the engine release the object
		asITypeInfo* ti = engine->GetTypeInfoById(value.typeId);
		engine->ReleaseScriptObject(value.valueObj, ti);

		// Release the object type info
		if (ti)
			ti->Release();

		value.valueObj = 0;
		value.typeId = 0;
	}

	// For primitives, there's nothing to do
}

void CScriptAny2::Store(asIScriptEngine* engine, void* ref, int refTypeId)
{
	// This method is not expected to be used for primitive types, except for bool, int64, or double
	assert(refTypeId > asTYPEID_DOUBLE || refTypeId == asTYPEID_VOID || refTypeId == asTYPEID_BOOL || refTypeId == asTYPEID_INT64 || refTypeId == asTYPEID_DOUBLE);

	// Hold on to the object type reference so it isn't destroyed too early
	if ((refTypeId & asTYPEID_MASK_OBJECT))
	{
		asITypeInfo* ti = engine->GetTypeInfoById(refTypeId);
		if (ti)
			ti->AddRef();
	}
	FreeObject(engine);
	value.typeId = refTypeId;
	if (value.typeId & asTYPEID_OBJHANDLE)
	{
		// We're receiving a reference to the handle, so we need to dereference it
		value.valueObj = *(void**)ref;
		engine->AddRefScriptObject(value.valueObj, engine->GetTypeInfoById(value.typeId));
	}
	else if (value.typeId & asTYPEID_MASK_OBJECT)
	{
		// Create a copy of the object
		value.valueObj = engine->CreateScriptObjectCopy(ref, engine->GetTypeInfoById(value.typeId));
	}
	else
	{
		// Primitives can be copied directly
		value.valueInt = 0;

		// Copy the primitive value
		// We receive a pointer to the value.
		int size = engine->GetSizeOfPrimitiveType(value.typeId);
		memcpy(&value.valueInt, ref, size);
	}
}
