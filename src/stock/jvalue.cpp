#include <svenenhancer.h>
#include "jvalue.h"

int JOPT_READ = 1;
int JOPT_WRITE = 2;
int JOPT_READWRITE = JOPT_READ | JOPT_WRITE;

JValue::JValue() : json()
{

}
JValue::JValue(nlohmann::json& _json) : json(_json)
{

}
JValue::JValue(nlohmann::json& _json, int _curDepth) : json(_json)
{
	curDepth = _curDepth;

}
unsigned int JValue::GetType()
{
	if (json.is_object())
		return JVALUE_TYPE_OBJECT;
	else if (json.is_array())
		return JVALUE_TYPE_ARRAY;
	else if (json.is_string())
		return JVALUE_TYPE_STRING;
	else if (json.is_number())
		return JVALUE_TYPE_NUMBER;
	else if (json.is_boolean())
		return JVALUE_TYPE_BOOLEAN;
	else if (json.is_null())
		return JVALUE_TYPE_NULL;
	return JVALUE_TYPE_UNDEFINED;
}

bool JValue::ContainsKey(CString& key)
{
	std::string str = key.c_str();
	return json.contains(str);
}

bool JValue::ContainsKeyB(CString& key, bool isPath)
{
	try
	{
		if (!isPath)
		{
			std::string str = key.c_str();
			return json.contains(str);
		}
		else
		{
			std::string str = std::string(key.c_str());
			return json.contains(nlohmann::json::json_pointer(str));
		}
	}
	catch (const std::exception&)
	{
			
	}
	return false;
}

JValue* JValue::GetByKey(CString& key)
{
	std::string str = key.c_str();
	if (!json.contains(str))
	{
		return nullptr;
	}
	JValue* j = new JValue(json.at(str));
	return j;
}

JValue* JValue::Path(CString& key)
{
	std::string str = std::string(key.c_str());
	try
	{
		nlohmann::json& jv = json.at(nlohmann::json::json_pointer(str));
		JValue* j = new JValue(jv);
		return j;
	}
	catch (const std::exception&)
	{
		return nullptr;
	}
}

CString* JValue::GetString()
{
	std::string str = TryGetJson<std::string>();
	return TempString(str);
}

CString* JValue::GetStringB(CString& key, bool isPath)
{	
	auto str = GetValueOrDefault<std::string>(key.c_str(), isPath);
	return TempString(str.c_str());
}

asINT32 JValue::GetInt()
{
	return TryGetJson<asINT32>();
}

asINT32 JValue::GetIntB(CString& key, bool isPath)
{
	return GetValueOrDefault<asINT32>(key.c_str(), isPath);
}

float JValue::GetFloat()
{
	return TryGetJson<float>();
}

float JValue::GetFloatB(CString& key, bool isPath)
{
	return GetValueOrDefault<float>(key.c_str(), isPath);
}

double JValue::GetDouble()
{
	return TryGetJson<double>();
}
double JValue::GetDoubleB(CString& key, bool isPath)
{
	return GetValueOrDefault<double>(key.c_str(), isPath);
}

bool JValue::GetBool()
{
	return TryGetJson<bool>();
}
bool JValue::GetBoolB(CString& key, bool isPath)
{
	return GetValueOrDefault<bool>(key.c_str(), isPath);
}
template <typename T>
T TransformValue(const nlohmann::json& jvalue) {
	if constexpr (std::is_integral_v<T> && !std::is_same_v<T, bool>) {
		if (jvalue.is_number_integer()) {
			return static_cast<T>(jvalue.get<int64_t>());
		}
		else if (jvalue.is_string()) {
			return static_cast<T>(std::stoll(jvalue.get<std::string>()));
		}
	}
	else if constexpr (std::is_floating_point_v<T>) {
		if (jvalue.is_number()) {
			return static_cast<T>(jvalue.get<double>());
		}
		else if (jvalue.is_string()) {
			return static_cast<T>(std::stod(jvalue.get<std::string>()));
		}
	}
	else if constexpr (std::is_same_v<T, std::string>) {
		if (jvalue.is_string()) {
			return jvalue.get<std::string>();
		}
		else if (jvalue.is_number()) {
			return std::to_string(jvalue.get<double>());
		}
		else if (jvalue.is_boolean()) {
			return jvalue.get<bool>() ? "true" : "false";
		}
	}
	else if constexpr (std::is_same_v<T, bool>) {
		if (jvalue.is_boolean()) {
			return jvalue.get<bool>();
		}
		else if (jvalue.is_number()) {
			return jvalue.get<double>() != 0;
		}
		else if (jvalue.is_string()) {
			std::string s = jvalue.get<std::string>();
			return (s == "true" || s == "1");
		}
	}
	throw std::invalid_argument("Cannot convert JSON value to requested type");
}

template <typename T>
void setOffset(const nlohmann::json& t, void* obj, int offset)
{
	auto tVal = TransformValue<T>(t);
	*((T*)((uintptr_t)obj + offset)) = (T)tVal;
}
template <typename T>
T getOffsetValue(void* obj, int offset)
{
	T value;
	std::memcpy(&value, static_cast<char*>(obj) + offset, sizeof(T));
	return value;
}

template <typename T>
T getValueNoOffset(void* obj)
{
	T value;
	std::memcpy(&value, static_cast<char*>(obj), sizeof(T));
	return value;
}


void setJValueFromValue(int typeId, nlohmann::json& json, std::string name, void* obj)
{
	if (typeId == asTYPEID_BOOL)
		json[name] = getValueNoOffset<bool>(obj);
	else if (typeId == asTYPEID_INT8)
		json[name] = getValueNoOffset<asINT8>(obj);
	else if (typeId == asTYPEID_INT16)
		json[name] = getValueNoOffset<asINT16>(obj);
	else if (typeId == asTYPEID_INT32)
		json[name] = getValueNoOffset<asINT32>(obj);
	else if (typeId == asTYPEID_INT64)
		json[name] = getValueNoOffset<asINT64>(obj);
	else if (typeId == asTYPEID_UINT8)
		json[name] = getValueNoOffset<unsigned char>(obj);
	else if (typeId == asTYPEID_UINT16)
		json[name] = getValueNoOffset<unsigned short>(obj);
	else if (typeId == asTYPEID_UINT32)
		json[name] = getValueNoOffset<unsigned int>(obj);
	else if (typeId == asTYPEID_UINT64)
		json[name] = getValueNoOffset<unsigned long long>(obj);
	else if (typeId == asTYPEID_FLOAT)
		json[name] = getValueNoOffset<float>(obj);
	else if (typeId == asTYPEID_DOUBLE)
		json[name] = getValueNoOffset<double>(obj);
}

void setJValueFromOffset(int typeId, nlohmann::json& json, std::string name, void* obj, int offset)
{
	if (typeId == asTYPEID_BOOL)
		json[name] = getOffsetValue<bool>(obj, offset);
	else if (typeId == asTYPEID_INT8)
		json[name] = getOffsetValue<asINT8>(obj, offset);
	else if (typeId == asTYPEID_INT16)
		json[name] = getOffsetValue<asINT16>(obj, offset);
	else if (typeId == asTYPEID_INT32)
		json[name] = getOffsetValue<asINT32>(obj, offset);
	else if (typeId == asTYPEID_INT64)
		json[name] = getOffsetValue<asINT64>(obj, offset);
	else if (typeId == asTYPEID_UINT8)
		json[name] = getOffsetValue<unsigned char>(obj, offset);
	else if (typeId == asTYPEID_UINT16)
		json[name] = getOffsetValue<unsigned short>(obj, offset);
	else if (typeId == asTYPEID_UINT32)
		json[name] = getOffsetValue<unsigned int>(obj, offset);
	else if (typeId == asTYPEID_UINT64)
		json[name] = getOffsetValue<unsigned long long>(obj, offset);
	else if (typeId == asTYPEID_FLOAT)
		json[name] = getOffsetValue<float>(obj, offset);
	else if (typeId == asTYPEID_DOUBLE)
		json[name] = getOffsetValue<double>(obj, offset);
}


//Only primvite types
void setOffset(int typeId, const nlohmann::json& t, void* obj, int offset)
{
	if (typeId == asTYPEID_BOOL)
		setOffset<bool>(t, obj, offset);
	else if (typeId == asTYPEID_INT8)
		setOffset<asINT8>(t, obj, offset);
	else if (typeId == asTYPEID_INT16)
		setOffset<asINT16>(t, obj, offset);
	else if (typeId == asTYPEID_INT32)
		setOffset<asINT32>(t, obj, offset);
	else if (typeId == asTYPEID_INT64)
		setOffset<asINT64>(t, obj, offset);
	else if (typeId == asTYPEID_UINT8)
		setOffset<unsigned char>(t, obj, offset);
	else if (typeId == asTYPEID_UINT16)
		setOffset<unsigned short>(t, obj, offset);
	else if (typeId == asTYPEID_UINT32)
		setOffset<unsigned int>(t, obj, offset);
	else if (typeId == asTYPEID_UINT64)
		setOffset<unsigned long long>(t, obj, offset);
	else if (typeId == asTYPEID_FLOAT)
		setOffset<float>(t, obj, offset);
	else if (typeId == asTYPEID_DOUBLE)
		setOffset<double>(t, obj, offset);
}


static bool DeserializeNode(const nlohmann::json& json, void* obj, asITypeInfo* type, int curDepth);
// GetMethodByDecl parses the declaration every time, so only ask when a method has that name
static asIScriptFunction* FindJsonConfig(asITypeInfo* type)
{
	for (asUINT i = 0; i < type->GetMethodCount(); i++)
	{
		if (strcmp(type->GetMethodByIndex(i)->GetName(), "__JSConfig") == 0)
			return type->GetMethodByDecl("void __JSConfig(JSerializeConfig@ config)");
	}
	return nullptr;
}
void* getJValue(int typeId, const nlohmann::json& t, asIScriptEngine* engine, int curDepth);
// Everything getJValue returns is owned by the caller. Call this after the script
// side has copied it or taken its own reference.
static void freeJValue(int typeId, void* value)
{
	if (!value)
		return;
	if (typeId == AS_TYPEID_STRING)
	{
		CString* str = static_cast<CString*>(value);
		str->dtor();
		delete str;
	}
	else if (typeId == AS_TYPEID_STRING_T)
		delete static_cast<string_t*>(value);
	else if (typeId == asTYPEID_BOOL || typeId == asTYPEID_INT8 || typeId == asTYPEID_UINT8)
		delete static_cast<asBYTE*>(value);
	else if (typeId == asTYPEID_INT16 || typeId == asTYPEID_UINT16)
		delete static_cast<asWORD*>(value);
	else if (typeId == asTYPEID_INT32 || typeId == asTYPEID_UINT32 || typeId == asTYPEID_FLOAT)
		delete static_cast<asDWORD*>(value);
	else if (typeId == asTYPEID_INT64 || typeId == asTYPEID_UINT64 || typeId == asTYPEID_DOUBLE)
		delete static_cast<asQWORD*>(value);
	else
	{
		auto engine = GetASEngine();
		if (auto info = engine->GetTypeInfoById(typeId))
			engine->ReleaseScriptObject(value, info);
	}
}
void* getJValue(int typeId, const nlohmann::json& t, asIScriptEngine* engine, int curDepth)
{
	if (typeId == asTYPEID_BOOL)
	{
		return new bool(TransformValue<bool>(t));
	}
	else if (typeId == asTYPEID_INT8)
	{
		return new asINT8(TransformValue<asINT8>(t));
	}
	else if (typeId == asTYPEID_INT16)
	{
		return new asINT16(TransformValue<asINT16>(t));
	}
	else if (typeId == asTYPEID_INT32)
	{
		return new asINT32(TransformValue<asINT32>(t));
	}
	else if (typeId == asTYPEID_INT64)
	{
		return new asINT64(TransformValue<asINT64>(t));
	}
	else if (typeId == asTYPEID_UINT8)
	{
		return new unsigned char(TransformValue<unsigned char>(t));
	}
	else if (typeId == asTYPEID_UINT16)
	{
		return new unsigned short(TransformValue<unsigned short>(t));
	}
	else if (typeId == asTYPEID_UINT32)
	{
		return new unsigned int(TransformValue<unsigned int>(t));

	}
	else if (typeId == asTYPEID_UINT64)
	{
		return new unsigned long long(TransformValue<unsigned long long>(t));
	}
	else if (typeId == asTYPEID_FLOAT)
	{
		return new float(TransformValue<float>(t));
	}
	else if (typeId == asTYPEID_DOUBLE)
	{
		return new double(TransformValue<double>(t));
	}
	else if (typeId == AS_TYPEID_STRING)
	{
		CString* s = new CString();
		if (t.is_string())
		{

			s->assign(t.get<std::string>().c_str(), t.get<std::string>().length());
		}
		else if (t.is_number_unsigned())
		{
			auto str = std::to_string(t.get<unsigned long long>());
			s->assign(str.c_str(), str.length());
		}
		else if (t.is_number_float())
		{
			auto str = std::to_string(t.get<double>());
			s->assign(str.c_str(), str.length());
		}
		else if (t.is_number())
		{
			auto str = std::to_string(t.get<double>());
			s->assign(str.c_str(), str.length());
		}
		else if (t.is_boolean())
		{
			auto str = std::to_string(t.get<bool>());
			s->assign(str.c_str(), str.length());
		}
		return s;
	}
	else if (typeId == AS_TYPEID_STRING_T)
	{
		auto strIndex = ALLOC_STRING(TransformValue<std::string>(t).c_str());
		return new string_t(strIndex);

	}
	else if (typeId == AS_TYPEID_DICTIONARY)
	{
		if (t.is_object())
		{
			asITypeInfo* dictInfo = engine->GetTypeInfoById(AS_TYPEID_DICTIONARY);
			auto dict = engine->CreateScriptObject(dictInfo);
			DeserializeNode(t, dict, dictInfo, curDepth + 1);
			return dict;
		}
	}
	else if (typeId == AS_TYPEID_DATETIME)
	{
		if (t.is_number())
		{
			asITypeInfo* dateType = engine->GetTypeInfoById(AS_TYPEID_DATETIME);
			auto dt = engine->CreateScriptObject(dateType);
			CDateTimeHelper dateHelper(dt);
			dateHelper.FillFromUnix(t);
			return dt;
		}
	}
	else if (typeId == AS_TYPEID_ANY_HANDLE || typeId == AS_TYPEID_ANY)
	{
		int typeId = 0;
		if (t.is_number_unsigned())
		{
			typeId = asTYPEID_UINT64;
		}
		else if (t.is_number_float())
		{
			typeId = asTYPEID_DOUBLE;
		}
		else if (t.is_number())
		{
			typeId = asTYPEID_INT64;
		}
		else if (t.is_boolean())
		{
			typeId = asTYPEID_BOOL;
		}
		else if (t.is_string())
		{
			typeId = AS_TYPEID_STRING;
		}
		else if (t.is_object())
		{
			typeId = AS_TYPEID_DICTIONARY;
		}
		else if (t.is_array())
		{
			typeId = AS_TYPEID_ARRAY_ANY_HANDLE;
		}
		if (typeId > 0)
		{




			asITypeInfo* anyType = engine->GetTypeInfoById(AS_TYPEID_ANY);
			//asITypeInfo* anyType = engine->GetTypeInfoById(AS_TYPEID_ANY);
			auto any = engine->CreateScriptObject(anyType);
			CScriptAny2* s = reinterpret_cast<CScriptAny2*>(any);

			//CScriptAny* s_0 = reinterpret_cast<CScriptAny*>(any);
			auto* obj = getJValue(typeId, t, engine, curDepth);
			s->Store(engine, obj, typeId);
			freeJValue(typeId, obj);
			return s;
			/*
			CScriptAny2* s = reinterpret_cast<CScriptAny2*>(any);

			CScriptAny2::valueStruct* vs = new CScriptAny2::valueStruct();
			vs->typeId = typeId;
			if (isNumericType(typeId))
			{
				if (typeId == asTYPEID_FLOAT || typeId == asTYPEID_DOUBLE)
				{
					vs->valueFlt = *reinterpret_cast<double*>(obj);
				}
				else {
					vs->valueInt = *reinterpret_cast<asINT64*>(obj);
				}
			}
			else {
				vs->valueObj = obj;
			}
			s->value = *vs;
			return s;*/

		}
	}
	else if (typeId != asTYPEID_VOID) {
		if (t.is_object() || t.is_array())
		{
			auto info = engine->GetTypeInfoById(typeId);
			auto factory = getFactoryForCreate(info);
			if (factory)
			{
				auto ctx = engine->RequestContext();
				ctx->Prepare(factory);
				ctx->Execute();
				void* obj = ctx->GetReturnObject();
				if (obj)
					engine->AddRefScriptObject(obj, info);
				engine->ReturnContext(ctx);
				if (obj)
					DeserializeNode(t, obj, info, curDepth + 1);
				return obj;
			}
		}
	}
	return nullptr;
}

static asIScriptFunction* getFactoryForCreate(asITypeInfo* type)
{
	if (!type)
		return nullptr;
	size_t fct = type->GetFactoryCount();
	for (size_t i = 0; i < fct; i++)
	{
		auto fn = type->GetFactoryByIndex(i);
		if (fn->GetParamCount() == 0)
			return fn;
	}
	return nullptr;
}

// fields that could not be converted; also counts the ones in nested objects
static thread_local unsigned int g_deserializeErrors = 0;

bool JValue::DeserializeB(void* obj, asITypeInfo* type) {
	// Filling a dictionary runs no script code, so the tree can be read in place
	if (type && type->GetTypeId() == AS_TYPEID_DICTIONARY)
		return DeserializeNode(json, obj, type, curDepth);
	// Otherwise take one copy for the whole tree, so that a setter which changes this JValue
	// cannot invalidate the nodes being read; the levels below only take references.
	const nlohmann::json snapshot = json;
	return DeserializeNode(snapshot, obj, type, curDepth);
}

static bool DeserializeNode(const nlohmann::json& json, void* obj, asITypeInfo* type, int curDepth) {
	if (curDepth >= MAX_DEPTH)
		return false;

	if (!obj || !type)
		return false;
	const unsigned int errorsBefore = g_deserializeErrors;
	auto eng = type->GetEngine();
	int typeId = type->GetTypeId();
	auto c = type;
	if (!json.is_array() && !json.is_object())
		return false;
	if (isPrimviteType(typeId))
		return false;

	asIScriptFunction* fnCOnfig = FindJsonConfig(type);
	auto typeName = type->GetName();
	if (strcmp(typeName, "array") == 0)
	{
		if (json.is_array())
		{
			auto method = type->GetMethodByName("insertLast");
			CScriptArray* s = reinterpret_cast<CScriptArray*>(obj);
			auto ctx = eng->RequestContext();

			if (s && method)
			{
				int elementTypeId = s->m_ElementTypeId;
				// the JSON array replaces what the script array already holds
				if (auto resize = type->GetMethodByName("resize"))
				{
					ctx->Prepare(resize);
					ctx->SetObject(s);
					ctx->SetArgDWord(0, 0);
					ctx->Execute();
					ctx->Unprepare();
				}
				for (auto it = json.begin(); it != json.end(); ++it)
				{
					const nlohmann::json& jcur = it.value();

					void* ptr = nullptr;
					try
					{
						ptr = getJValue(elementTypeId, jcur, eng, curDepth);
					}
					catch (const std::exception&)
					{
						g_deserializeErrors++;
					}
					if (ptr)
					{
						ctx->Prepare(method);
						ctx->SetObject(s);
						if (elementTypeId == asTYPEID_INT32)
						{
							//void* obj = *reinterpret_cast<void**>(static_cast<uint8_t*>(ptr));
							ctx->SetArgAddress(0, ptr);
						}
						else {

							if (elementTypeId & asTYPEID_OBJHANDLE)
							{
								ctx->SetArgAddress(0, &ptr);
							}
							else {
								ctx->SetArgAddress(0, ptr);
							}
						}
						if (ctx->Execute() != asEXECUTION_FINISHED)
						{

						}
						ctx->Unprepare();
						freeJValue(elementTypeId, ptr);
						//ctx->Release();
					}
				}
			}
			eng->ReturnContext(ctx);

			return g_deserializeErrors == errorsBefore;
		}
		return false;
	}
	if (typeId == AS_TYPEID_DICTIONARY)
	{
		if (json.is_object())
		{
			CDictHelper dictHelper(obj);
			for (auto it = json.begin(); it != json.end(); ++it)
			{
				ScopedString scopedKey(it.key());
				CString* key = scopedKey.get();
				const nlohmann::json& subValue = it.value();
				// a script dictionary stores numbers as int64 or double
				if (subValue.is_boolean())
				{
					bool flag = subValue;
					dictHelper.setByName(*key, &flag, asTYPEID_BOOL);
				}
				else if (subValue.is_number_unsigned() && subValue.get<unsigned long long>() > static_cast<unsigned long long>(INT64_MAX))
				{
					unsigned long long numB = subValue;
					dictHelper.setByName(*key, &numB, asTYPEID_UINT64);
				}
				else if (subValue.is_number_integer())
				{
					asINT64 numB = subValue.get<asINT64>();
					dictHelper.setByName(*key, &numB, asTYPEID_INT64);
				}
				else if (subValue.is_number())
				{
					double numB = subValue;
					dictHelper.setByName(*key, &numB, asTYPEID_DOUBLE);
				}
				else if (subValue.is_string())
				{
					std::string var = subValue;
					ScopedString v(var);
					dictHelper.setByName(*key, v.get(), AS_TYPEID_STRING);
				}
				else if (subValue.is_object())
				{
					asITypeInfo* dictInfo = eng->GetTypeInfoById(AS_TYPEID_DICTIONARY);
					auto dict = eng->CreateScriptObject(dictInfo);
					DeserializeNode(subValue, dict, dictInfo, curDepth + 1);
					dictHelper.setByName(*key, dict, dictInfo->GetTypeId());
					eng->ReleaseScriptObject(dict, dictInfo);
				}
				else if (subValue.is_array())
				{

					asITypeInfo* arrInfo = eng->GetTypeInfoByDecl("array<any@>");
					int typeId = arrInfo->GetTypeId();
					auto arr = eng->CreateScriptObject(arrInfo);
					DeserializeNode(subValue, arr, arrInfo, curDepth + 1);
					dictHelper.setByName(*key, arr, typeId);
					eng->ReleaseScriptObject(arr, arrInfo);

				}
			}
			return g_deserializeErrors == errorsBefore;
		}
		return false;
	}
	JSerializeConfig* config = new JSerializeConfig();
	auto releaseConfig = [](JSerializeConfig* c) { c->Release(); };
	std::unique_ptr<JSerializeConfig, decltype(releaseConfig)> configGuard(config, releaseConfig);
	if (fnCOnfig)
	{
		auto ctxProp = eng->RequestContext();
		ctxProp->Prepare(fnCOnfig);
		ctxProp->SetObject(obj);
		ctxProp->SetArgObject(0, config);
		ctxProp->Execute();
		//ctxProp->Release();
		eng->ReturnContext(ctxProp);
	}
	int methodCount = c->GetMethodCount();
	for (size_t i = 0; i < methodCount; i++)
	{
		auto function = c->GetMethodByIndex(i);
		if (!function->IsProperty() || function->IsPrivate() || function->IsProtected())
			continue;
		std::string name = function->GetName();
		std::string nameProp;
		if (name.rfind("set_", 0) != 0) {
			continue;
		}
		nameProp = name.substr(4);
		int typeId;
		asDWORD flag;
		function->GetParam(0, &typeId, &flag);
		auto propInfo = config->GetPropDef(nameProp);
		std::string _alias;
		if (propInfo)
		{
			if (propInfo->readProp->ignore)
				continue;
			_alias = propInfo->readProp->name;
		}
		if (!json.contains(_alias.size() > 0 ? _alias : nameProp))
		{
			continue;
		}
		if (!typeId)
			continue;



		//nlohmann::json t = json.at(_alias.size() > 0 ? _alias : nameProp);
		const nlohmann::json& t = json.at(_alias.size() > 0 ? _alias : nameProp);
		//void* jvl = getJValue(typeId, t, eng, curDepth);
		auto ctx = eng->RequestContext();
		int prp = ctx->Prepare(function);
		ctx->SetObject(obj);
		void* argument = nullptr;
		try
		{
			if (typeId >= asTYPEID_BOOL && typeId <= asTYPEID_DOUBLE)
			{
				if (typeId == asTYPEID_BOOL)
				{
					ctx->SetArgByte(0, TransformValue<bool>(t));
				}
				else if (typeId == asTYPEID_INT8 || typeId == asTYPEID_UINT8)
				{
					ctx->SetArgByte(0, TransformValue<asBYTE>(t));
				}
				else if (typeId == asTYPEID_INT16 || typeId == asTYPEID_UINT16)
				{
					ctx->SetArgWord(0, TransformValue<asWORD>(t));
				}
				else if (typeId == asTYPEID_INT32 || typeId == asTYPEID_UINT32)
				{
					ctx->SetArgDWord(0, TransformValue<asDWORD>(t));
				}
				else if (typeId == asTYPEID_INT64 || typeId == asTYPEID_UINT64)
				{
					ctx->SetArgQWord(0, TransformValue<asQWORD>(t));
				}
				else if (typeId == asTYPEID_FLOAT)
				{
					ctx->SetArgFloat(0, TransformValue<float>(t));
				}
				else if (typeId == asTYPEID_DOUBLE)
				{
					ctx->SetArgDouble(0, TransformValue<double>(t));
				}
			}
			else {
				void* jvl = getJValue(typeId, t, eng, curDepth);
				argument = jvl;
				if ((typeId & asTYPEID_OBJHANDLE) && (flag & asTM_INOUTREF))
				{
					ctx->SetArgAddress(0, &jvl);
				}
				else {
					ctx->SetArgObject(0, jvl);

				}
			}
			ctx->Execute();
		}
		catch (const std::exception&)
		{
			g_deserializeErrors++;
		}
		eng->ReturnContext(ctx);
		freeJValue(typeId, argument);
		//ctx->Release();
	}
	int propertyCount = c->GetPropertyCount();
	for (size_t i = 0; i < propertyCount; i++)
	{
		const char* name; int typeId; bool isPrivate;
		int offset; bool isProtected; bool isReference;
		c->GetProperty(i, &name, &typeId, &isPrivate, &isProtected, &offset, &isReference);

		auto propInfo = config->GetPropDef(name);
		std::string _alias;
		if (propInfo)
		{
			if (propInfo->readProp->ignore)
				continue;
			_alias = propInfo->readProp->name;
		}

		if (isPrivate || isProtected)
			continue;
		if (!json.contains(_alias.size() > 0 ? _alias : name))
		{
			continue;
		}
		try
		{
			//nlohmann::json t = json.at(_alias.size() > 0 ? _alias : name);
			const nlohmann::json& t = json.at(_alias.size() > 0 ? _alias : name);
			if (typeId >= asTYPEID_BOOL && typeId <= asTYPEID_DOUBLE)
			{
				setOffset(typeId, t, obj, offset);
			}
			else if (typeId == AS_TYPEID_STRING)
			{
				CString* s = *reinterpret_cast<CString**>(static_cast<uint8_t*>(obj) + offset);

				if (!s)
					continue;

				std::string str = TransformValue<std::string>(t);
				s->assign(str.c_str(), str.length());
			}
			else if (typeId == AS_TYPEID_STRING_T)
			{
				auto strIndex = ALLOC_STRING(TransformValue<std::string>(t).c_str());
				*((string_t*)((uintptr_t)obj + offset)) = (string_t)strIndex;
			}
			else if (typeId == AS_TYPEID_DICTIONARY)
			{
				if (t.is_object())
				{
					void* dict = *reinterpret_cast<CScriptArray**>(static_cast<uint8_t*>(obj) + offset);
					asITypeInfo* dictInfo = eng->GetTypeInfoById(AS_TYPEID_DICTIONARY);
					if (!dict)
					{
						dict = eng->CreateScriptObject(dictInfo); // the member owns it
						*reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + offset) = dict;
					}
					DeserializeNode(t, dict, dictInfo, curDepth + 1);
				}
			}
			else if (typeId == AS_TYPEID_DATETIME)
			{
				if (t.is_number())
				{
					void* datetime = *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + offset);
					CDateTimeHelper dateHelper(datetime);
					dateHelper.FillFromUnix(t);
				}
			}
			else if (typeId != asTYPEID_VOID)
			{
				auto info = eng->GetTypeInfoById(typeId);
				if (t.is_array() || t.is_object())
				{
					void* newObj = *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + offset);
					if (newObj)
					{
						// newObj is already the object, not the address of a handle
						DeserializeNode(t, newObj, eng->GetTypeInfoById(typeId & ~asTYPEID_OBJHANDLE), curDepth + 1);
					}
					else {
						auto info = eng->GetTypeInfoById(typeId);
						auto n = info->GetName();
						auto factory = getFactoryForCreate(info);
						if (factory)
						{
							auto ctx = eng->RequestContext();
							ctx->Prepare(factory);
							ctx->Execute();
							void* newObjSub = ctx->GetReturnAddress();
							void* retobj = ctx->GetReturnObject();
							//ctx->Release();
							if (newObjSub)
							{
								DeserializeNode(t, newObjSub, info, curDepth + 1);
								eng->AddRefScriptObject(retobj, info);
								*reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + offset) = newObjSub;
							}
							eng->ReturnContext(ctx);
						}
					}
				}
			}
		}
		catch (const std::exception&)
		{
			g_deserializeErrors++;
		}
	}
	return g_deserializeErrors == errorsBefore;
}

//DEPRECATED
void JValue::DeserializeC(asIScriptGeneric* gen)
{
	if (!gen)
		return;
	JValue* self = reinterpret_cast<JValue*>(gen->GetObject());
	if (!self) return;
	void* addr = gen->GetAddressOfArg(0);
	void** addr2 = (void**)gen->GetAddressOfArg(0);
	bool r = false;
	if (addr)
	{
		int typeId = gen->GetArgTypeId(0);
		auto eng = ASEXT_GetServerManager()->scriptEngine;
		auto c = eng->GetTypeInfoById(typeId);
		void* ref = addr;

		if (typeId & asTYPEID_OBJHANDLE)
		{
			ref = *(void**)addr;
		}
		r = self->DeserializeB(ref, c);

	}

	*(bool*)gen->GetAddressOfReturnLocation() = r;
}
bool JValue::DeserializePlus(void** addr, int typeId)
{
	void* obj = *addr;
	if (typeId & asTYPEID_OBJHANDLE)
	{
		obj = *(void**)obj;
	}
	auto eng = ASEXT_GetServerManager()->scriptEngine;
	auto c = eng->GetTypeInfoById(typeId);
	if (!c)
		return false;
	bool result = DeserializeB(obj, c);
	//*addr = obj;
	return result;
}

bool JValue::Deserialize(void* obj, int typeId)
{
	if (!obj || !typeId)
		return false;
	if (typeId & asTYPEID_OBJHANDLE)
	{
		obj = *(void**)obj;
	}
	auto eng = ASEXT_GetServerManager()->scriptEngine;

	auto c = eng->GetTypeInfoById(typeId);
	if (!c)
		return false;
	bool result = DeserializeB(obj, c);

	return result;
}

bool JValue::FillFromObject(void* obj, asITypeInfo* type)
{
	if (!type)
		return false;
	json = FillFromObjectPrv(obj, type);
	return true;
}

nlohmann::json JValue::FillFromObjectPrv(void* obj, asITypeInfo* type, int otherTypeId, int depth)
{
	// null handles (array elements, dictionary@ members)
	if (!obj)
		return nullptr;
	// obj is always the object itself, so a handle type id means the same as the plain one
	int baseTypeId = (otherTypeId > 0 ? otherTypeId : type->GetTypeId()) & ~(asTYPEID_OBJHANDLE | asTYPEID_HANDLETOCONST);
	if (isPrimviteType(baseTypeId))
	{
		if (baseTypeId == asTYPEID_BOOL)
			return *reinterpret_cast<bool*>(obj);
		else if (baseTypeId == asTYPEID_INT8)
			return *reinterpret_cast<asINT8*>(obj);
		else if (baseTypeId == asTYPEID_INT16)
			return *reinterpret_cast<asINT16*>(obj);
		else if (baseTypeId == asTYPEID_INT32)
			return *reinterpret_cast<asINT32*>(obj);
		else if (baseTypeId == asTYPEID_INT64)
			return *reinterpret_cast<asINT64*>(obj);
		else if (baseTypeId == asTYPEID_UINT8)
			return *reinterpret_cast<unsigned char*>(obj);
		else if (baseTypeId == asTYPEID_UINT16)
			return *reinterpret_cast<unsigned short*>(obj);
		else if (baseTypeId == asTYPEID_UINT32)
			return *reinterpret_cast<unsigned int*>(obj);
		else if (baseTypeId == asTYPEID_UINT64)
			return *reinterpret_cast<unsigned long long*>(obj);
		else if (baseTypeId == asTYPEID_FLOAT)
			return *reinterpret_cast<float*>(obj);
		else if (baseTypeId == asTYPEID_DOUBLE)
			return *reinterpret_cast<double*>(obj);
		else if (baseTypeId == AS_TYPEID_STRING)
		{
			CString* s = reinterpret_cast<CString*>(obj);
			std::string str = s->c_str();
			return str;
		}
		else if (baseTypeId == AS_TYPEID_STRING_T)
		{
			string_t index = *(string_t*)(static_cast<uint8_t*>(obj));
			char* str = (char*)g_engfuncs.pfnSzFromIndex(index);
			return str;
		}
		else if (baseTypeId == AS_TYPEID_DATETIME)
		{
			CDateTimeHelper dateHelper(obj);
			return dateHelper.ToUnix();
		}
		return nullptr;
	}

	//Maximum depth
	if (depth >= MAX_DEPTH)
		return nullptr;

	if (type == GetMyTypeInfo())
	{
		auto otherJv = static_cast<JValue*>(obj);
		nlohmann::json& jv = otherJv->json;
		return jv;
	}

	auto c = type;
	auto eng = type->GetEngine();


	asIScriptFunction* fnCOnfig = FindJsonConfig(type);
	auto typeName = type->GetName();
	if (strcmp(typeName, "array") == 0)
	{
		auto method = type->GetMethodByName("insertLast");
		auto methodCount = type->GetMethodByName("size");

		//opIndex
		auto methodOp = type->GetMethodByIndex(0);
		CScriptArray* s = reinterpret_cast<CScriptArray*>(obj);

		if (s)
		{
			nlohmann::json jarray = nlohmann::json::array();

			int elementTypeId = s->m_ElementTypeId;
			auto arrT = eng->GetTypeInfoById(elementTypeId);

			auto ctxsz = eng->RequestContext();
			ctxsz->Prepare(methodCount);
			ctxsz->SetObject(s);
			ctxsz->Execute();
			size_t size = ctxsz->GetReturnDWord();
			eng->ReturnContext(ctxsz);
			//ctxsz->Release();
			auto ctx = eng->RequestContext();

			for (size_t i = 0; i < size; i++)
			{
				ctx->Prepare(methodOp);
				ctx->SetObject(s);
				ctx->SetArgDWord(0, i);
				if (ctx->Execute() != asEXECUTION_FINISHED)
				{
					ctx->Unprepare();
					continue;
				}
				void* obj = ctx->GetReturnAddress();
				void* objb = ctx->GetReturnObject();

				// only a handle element holds a pointer; reading one from a smaller element would run past the buffer
				void* value = isPrimviteType(elementTypeId) || isSpecialType(elementTypeId) ? obj : *reinterpret_cast<void**>(obj);
				jarray.push_back(this->FillFromObjectPrv(value, arrT, arrT == nullptr ? elementTypeId : 0, depth + 1));
				ctx->Unprepare();
			}
			eng->ReturnContext(ctx);

			return jarray;
		}
		return nullptr;
	}
	if (baseTypeId == AS_TYPEID_DICTIONARY)
	{
		CDictHelper dictHelper(obj);
		nlohmann::json jobject = nlohmann::json::object();
		auto keys = dictHelper.getKeys();
		//auto keysv2 = dictHelper->getKeysV2();
		auto size = keys->size();
		for (size_t i = 0; i < size; i++)
		{

			auto key = static_cast<CString*>(Array_At(keys, i));
			ScopedString cstr(key->c_str(), strlen(key->c_str()));
			auto dictValue = dictHelper.getByName(*cstr.get());
			if (dictValue)
			{
				void* addr = (void*)dictValue->GetAddressOfValue();
				auto dTypeId = dictValue->GetTypeId();
				auto dType = eng->GetTypeInfoById(dTypeId);
				// for a handle, addr is the address of the pointer to the object
				void* value = (dTypeId & asTYPEID_OBJHANDLE) ? *reinterpret_cast<void**>(addr) : addr;
				jobject[key->c_str()] = this->FillFromObjectPrv(value, dType, dType == nullptr ? dTypeId : 0, depth + 1);
			}

		}
		static asITypeInfo* keysType = eng->GetTypeInfoByDecl("array<string>");
		eng->ReleaseScriptObject(keys, keysType);
		return jobject;
	}
	if (baseTypeId == AS_TYPEID_ANY)
	{
		CScriptAny2* s = reinterpret_cast<CScriptAny2*>(obj);
		if (s)
		{
			int anyId = s->value.typeId;
			if (anyId == asTYPEID_VOID) // empty any
				return nullptr;
			if (anyId == asTYPEID_BOOL)
				return s->value.valueInt != 0;
			if (isNumericType(anyId))
			{
				if (anyId == asTYPEID_DOUBLE || anyId == asTYPEID_FLOAT)
				{
					return s->value.valueFlt;
				}
				else {
					return s->value.valueInt;
				}
			}
			void* ref = s->value.valueObj;
			auto dType = eng->GetTypeInfoById(anyId);
			return FillFromObjectPrv(ref, dType, dType == nullptr ? anyId : 0, depth + 1);
		}


	}
	JSerializeConfig* config = new JSerializeConfig();
	auto releaseConfig = [](JSerializeConfig* c) { c->Release(); };
	std::unique_ptr<JSerializeConfig, decltype(releaseConfig)> configGuard(config, releaseConfig);

	if (fnCOnfig)
	{
		auto ctxProp = eng->RequestContext();
		ctxProp->Prepare(fnCOnfig);
		ctxProp->SetObject(obj);
		ctxProp->SetArgObject(0, config);
		ctxProp->Execute();
		eng->ReturnContext(ctxProp);

	}
	nlohmann::json json = nlohmann::json::object();
	int methodCount = c->GetMethodCount();
	for (size_t i = 0; i < methodCount; i++)
	{
		auto function = c->GetMethodByIndex(i);
		if (!function->IsProperty() || function->IsPrivate() || function->IsProtected())
			continue;
		std::string name = function->GetName();
		std::string nameProp;
		if (name.rfind("get_", 0) != 0) {
			continue;
		}
		nameProp = name.substr(4);
		int typeId = function->GetReturnTypeId();
		auto propInfo = config->GetPropDef(nameProp);
		std::string _alias;
		if (propInfo)
		{
			if (propInfo->writeProp->ignore)
				continue;
			_alias = propInfo->writeProp->name;
		}
		else {
			_alias = nameProp;
		}
		if (_alias.size() == 0)
			_alias = nameProp;
		auto mtype = eng->GetTypeInfoById(typeId);
		auto ctx = eng->RequestContext();
		ctx->Prepare(function);
		ctx->SetObject(obj);
		int exRes = ctx->Execute();
		if (typeId >= asTYPEID_BOOL && typeId <= asTYPEID_DOUBLE)
		{
			if (typeId == asTYPEID_BOOL)
			{
				json[_alias] = ctx->GetReturnByte() != 0;
			}
			else if (typeId == asTYPEID_INT8 || typeId == asTYPEID_UINT8)
			{
				json[_alias] = ctx->GetReturnByte();
			}
			else if (typeId == asTYPEID_INT16 || typeId == asTYPEID_UINT16)
			{
				json[_alias] = ctx->GetReturnWord();
			}
			else if (typeId == asTYPEID_INT32 || typeId == asTYPEID_UINT32)
			{
				json[_alias] = ctx->GetReturnDWord();
			}
			else if (typeId == asTYPEID_INT64 || typeId == asTYPEID_UINT64)
			{
				json[_alias] = ctx->GetReturnQWord();
			}
			else if (typeId == asTYPEID_FLOAT)
			{
				json[_alias] = ctx->GetReturnFloat();
			}
			else if (typeId == asTYPEID_DOUBLE)
			{
				json[_alias] = ctx->GetReturnDouble();
			}
			eng->ReturnContext(ctx);

		}
		else if (typeId != asTYPEID_VOID)
		{
			asDWORD returnFlags = 0;
			function->GetReturnTypeId(&returnFlags);
			// null when the getter failed
			void* rObj = ctx->GetReturnAddress();
			// only a returned reference to a handle needs a dereference; a returned handle is the object
			if (rObj && (typeId & asTYPEID_OBJHANDLE) && (returnFlags & asTM_INOUTREF))
				rObj = *(void**)rObj;
			json[_alias] = this->FillFromObjectPrv(rObj, mtype, 0, depth + 1);
			// the context owns a value returned by the getter, so give it back only now
			eng->ReturnContext(ctx);
		}

		//ctx->Release();
	}
	int propertyCount = c->GetPropertyCount();
	auto btypeName = type->GetName();

	for (size_t i = 0; i < propertyCount; i++)
	{
		const char* name; int typeId; bool isPrivate;
		int offset; bool isProtected; bool isReference;
		c->GetProperty(i, &name, &typeId, &isPrivate, &isProtected, &offset, &isReference);
		auto propInfo = config->GetPropDef(name);
		std::string _alias;
		if (propInfo)
		{
			if (propInfo->writeProp->ignore)
				continue;
			_alias = propInfo->writeProp->name;
		}
		else {
			_alias = name;
		}
		if (_alias.size() == 0)
			_alias = name;
		if (isPrivate || isProtected)
			continue;

		if (typeId >= asTYPEID_BOOL && typeId <= asTYPEID_DOUBLE)
		{
			setJValueFromOffset(typeId, json, _alias, obj, offset);
		}
		else if (typeId == AS_TYPEID_STRING)
		{
			CString* s = *reinterpret_cast<CString**>(static_cast<uint8_t*>(obj) + offset);
			if (!s)
				continue;
			std::string _str = s->c_str();
			json[_alias] = _str;


		}
		else if (typeId == AS_TYPEID_STRING_T)
		{
			string_t index = *(string_t*)(static_cast<uint8_t*>(obj) + offset);
			char* str = (char*)g_engfuncs.pfnSzFromIndex(index);
			json[_alias] = str;
		}
		else if (typeId == AS_TYPEID_DICTIONARY)
		{
			void* newObj = *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + offset);
			asITypeInfo* dictInfo = eng->GetTypeInfoById(AS_TYPEID_DICTIONARY);
			json[_alias] = this->FillFromObjectPrv(newObj, dictInfo, 0, depth + 1);
		}
		else if (typeId == AS_TYPEID_DATETIME)
		{
			void* datetime = *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + offset);
			CDateTimeHelper dateHelper(datetime);
			json[_alias] = dateHelper.ToUnix();
		}
		else if (typeId != asTYPEID_VOID)
		{
			auto info = eng->GetTypeInfoById(typeId);
			auto subTypeName = info->GetName();
			bool isarray = strcmp(typeName, "array") == 0;
			//JValue* sub = new JValue(t, curDepth + 1);
			void* newObj = *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + offset);
			if (newObj)
			{
				if (newObj)
				{
					json[_alias] = this->FillFromObjectPrv(newObj, info, 0, depth + 1);
				}
				else {
					json[_alias] = nullptr;
				}
			}
		}
	}
	return json;
}



JValue* JValue::At(size_t index)
{
	try
	{
		nlohmann::json& jv = json.at(index);
		JValue* j = new JValue(jv);
		return j;
	}
	catch (const std::exception&)
	{
		return nullptr;
	}
}

unsigned int JValue::Size()
{
	return json.size();
}

bool JValue::Equals(const JValue& other)
{
	return json == other.json;
}

CString* JValue::ToString()
{
	return ToStringI(-1);
}

// replace invalid UTF-8 (player names) instead of throwing
static std::string DumpJson(const nlohmann::json& value, int indent)
{
	return value.dump(indent, ' ', false, nlohmann::json::error_handler_t::replace);
}

CString* JValue::ToStringI(int indent)
{
	return TempString(DumpJson(json, indent));
}

CString* JValue::ToStringB(CString& key, bool isPath, int indent)
{
	if (key.size() == 0)
		return ToStringI(indent);
	try
	{
		nlohmann::json& jv = isPath ? json.at(nlohmann::json::json_pointer(key.c_str())) : json.at(key.c_str());
		return TempString(DumpJson(jv, indent));
	}
	catch (const std::exception&)
	{
			
	}
	return TempString("");
}

void JValue::SaveToFile(CString& path)
{
	SaveToFileI(path, -1);
}
void JValue::SaveToFileI(CString& path, int indent)
{
	std::string filePath = path.c_str();
	if (filePath.ends_with(".as"))
		return;
	std::filesystem::path full = AsGetPath(filePath);
	try
	{
		std::ofstream out(full);
		out << DumpJson(json, indent);
	}
	catch (const std::exception&)
	{

	}
}
//bool JValue::Set(void* obj, int typeId)
//{
//	if (typeId & asTYPEID_OBJHANDLE)
//		obj = *(void**)obj;
//	if (!obj)
//		return false;
//	auto type = GetASEngine()->GetTypeInfoById(typeId);
//	this->Clear();
//	json = FillFromObjectPrv(obj, type, typeId, 0);
//	return true;
//}
//void JValue::SetNull()
//{
//
//}
bool JValue::SetByKey(CString& key, void* obj, int typeId)
{
	if (!json.is_object())
		return false;
	if (typeId & asTYPEID_OBJHANDLE)
		obj = *(void**)obj;
	if (!obj)
		return false;


	auto type = GetASEngine()->GetTypeInfoById(typeId);

	auto jv =   FillFromObjectPrv(obj, type, typeId, 0);
	try
	{
		json[key.c_str()] = std::move(jv);	
		return true;

	}
	catch (const std::exception&)
	{

	}
	return false;
}
bool JValue::SetByPath(CString& key, void* obj, int typeId)
{
	if (!json.is_object() && !json.is_array())
		return false;
	if (typeId & asTYPEID_OBJHANDLE)
		obj = *(void**)obj;
	if (!obj)
		return false;
	auto type = GetASEngine()->GetTypeInfoById(typeId);
	auto jv = FillFromObjectPrv(obj, type, typeId, 0);
	try
	{
		json[nlohmann::json::json_pointer(key.c_str())] = std::move(jv);
		return true;

	}
	catch (const std::exception&)
	{

	}
	return false;
}
bool JValue::SetByKeyNull(CString& key)
{
	if (!json.is_object())
		return false;
	try
	{
		json[key.c_str()] = nullptr;
		return true;
	}
	catch (const std::exception&)
	{

	}
	return false;
}
bool JValue::SetByPathNull(CString& key)
{
	if (!json.is_object() && !json.is_array())
		return false;
	try
	{
		json[nlohmann::json::json_pointer(key.c_str())] = nullptr;
		return true;
	}
	catch (const std::exception&)
	{

	}
	return false;
}
bool JValue::RemoveByIndex(size_t index)
{
	if (!json.is_array() || index < 0)
		return false;
	try
	{
		json.erase(index);
		return true;
	}
	catch (const std::exception&)
	{

	}
	return false;
}
bool JValue::RemoveByPath(CString& key)
{
	if (!json.is_object() && !json.is_array())
		return false;
	try
	{
		json.erase(nlohmann::json::json_pointer(key.c_str()));
		return true;
	}
	catch (const std::exception&)
	{

	}
	return false;
}
bool JValue::RemoveByKey(CString& key)
{
	if (!json.is_object())
		return false;
	try
	{
		json.erase(key.c_str());
		return true;
	}
	catch (const std::exception&)
	{
			
	}
	return false;
}
bool JValue::SetByIndex(size_t index, void* obj, int typeId)
{
	if (!json.is_array() || index < 0)
		return false;
	if (typeId & asTYPEID_OBJHANDLE)
		obj = *(void**)obj;
	if (!obj)
		return false;
	auto type = GetASEngine()->GetTypeInfoById(typeId);
	auto jv = FillFromObjectPrv(obj, type, typeId, 0);
	try
	{
		json[index] = std::move(jv);
		return true;

	}
	catch (const std::exception&)
	{
	}
	return false;
}
bool JValue::SetByIndexNull(size_t index)
{
	if (!json.is_array() || index < 0)
		return false;
	try
	{
		json[index] = nullptr;
		return true;
	}
	catch (const std::exception&)
	{

	}
	return false;
}
bool JValue::Add(void* obj, int typeId)
{
	if (!json.is_array())
		return false;
	if (typeId & asTYPEID_OBJHANDLE)
		obj = *(void**)obj;
	if (!obj)
		return false;
	auto type = GetASEngine()->GetTypeInfoById(typeId);
	auto jv = FillFromObjectPrv(obj, type, typeId, 0);
	try
	{
		json.push_back(std::move(jv));
		return true;

	}
	catch (const std::exception&)
	{
	}
	return false;
}
bool JValue::AddNull()
{
	if (!json.is_array())
		return false;
	try
	{
		json.push_back(nullptr);
		return true;
	}
	catch (const std::exception&)
	{

	}
	return false;
}
void JValue::Clear()
{
	json.clear();
}

void* JValue::GetKeys()
{
	auto eng = GetASEngine();
	static asITypeInfo* arrInfo = eng->GetTypeInfoByDecl("array<string>");
	int typeId = arrInfo->GetTypeId();
	auto arr = eng->CreateScriptObject(arrInfo);
	if(!json.is_object())
		return arr;
	auto ctx = eng->RequestContext();
	auto method = arrInfo->GetMethodByName("insertLast");
	for (auto& [key, value] : json.items()) {
		ScopedString s(key);
		ctx->Prepare(method);
		ctx->SetObject(arr);
		ctx->SetArgObject(0, s.get());
		ctx->Execute();
		ctx->Unprepare();
	}
	eng->ReturnContext(ctx);
	auto it = json.begin();
	return arr;
}

size_t JValue::Count()
{
	if (json.is_array() || json.is_object())
		return json.size();
	return 0;
}

JValue::~JValue()
{
	json = nlohmann::json(nullptr);
}


bool JValue::operator==(const JValue& other)
{
	return Equals(other);
}

asITypeInfo* JValue::GetMyTypeInfo()
{
	if (!myTypeInfo)
	{
		auto eng = GetASEngine();
		if(eng)
			myTypeInfo = eng->GetTypeInfoByName("JValue");
	}
	return myTypeInfo;
}

void RegisterJson(asIScriptEngine* engine) {
	RegisterJValue(engine);
}


static void JValue_Construct(void* mem)
{
	new(mem) JValue();
}

static void JValue_Destruct(JValue* obj)
{
	obj->Release();
	obj->~JValue();
}



void RegisterJValue(asIScriptEngine* engine)
{

	int thisCall = 3;
	int objLast = 4;


	int r = engine->RegisterGlobalProperty("const int JOPT_READ", &JOPT_READ);
	r = engine->RegisterGlobalProperty("const int JOPT_WRITE", &JOPT_WRITE);
	r = engine->RegisterGlobalProperty("const int JOPT_READWRITE", &JOPT_READWRITE);
	engine->RegisterEnum("JvalueType");
	engine->RegisterEnumValue("JvalueType", "JVALUE_TYPE_UNDEFINED", JVALUE_TYPE_UNDEFINED);
	engine->RegisterEnumValue("JvalueType", "JVALUE_TYPE_OBJECT", JVALUE_TYPE_OBJECT);
	engine->RegisterEnumValue("JvalueType", "JVALUE_TYPE_ARRAY", JVALUE_TYPE_ARRAY);
	engine->RegisterEnumValue("JvalueType", "JVALUE_TYPE_STRING", JVALUE_TYPE_STRING);
	engine->RegisterEnumValue("JvalueType", "JVALUE_TYPE_NUMBER", JVALUE_TYPE_NUMBER);
	engine->RegisterEnumValue("JvalueType", "JVALUE_TYPE_BOOLEAN", JVALUE_TYPE_BOOLEAN);
	engine->RegisterEnumValue("JvalueType", "JVALUE_TYPE_NULL", JVALUE_TYPE_NULL);


	r = RegisterObject<JValue>("JValue", engine, asOBJ_REF | asOBJ_GC);
	r = engine->RegisterObjectMethod("JValue", "bool opEquals(const JValue &in other) const", asMETHOD(JValue, Equals), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "string& GetString() const", asMETHOD(JValue, GetString), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "string& GetString(string& in name, bool isPath = false) const", asMETHOD(JValue, GetStringB), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "JValue@ GetByKey(string& in input) const", asMETHOD(JValue, GetByKey), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool ContainsKey(string& in input) const", asMETHOD(JValue, ContainsKey), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool ContainsKey(string& in input, bool isPath) const", asMETHOD(JValue, ContainsKeyB), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "JValue@ Path(string &in input) const", asMETHOD(JValue, Path), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "uint Size() const", asMETHOD(JValue, Size), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "JValue@ At(uint index) const", asMETHOD(JValue, At), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool GetBool() const", asMETHOD(JValue, GetBool), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool GetBool(string& in name, bool isPath = false) const", asMETHOD(JValue, GetBoolB), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "int GetInt() const", asMETHOD(JValue, GetInt), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "int GetInt(string& in name, bool isPath = false) const", asMETHOD(JValue, GetIntB), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "float GetFloat() const", asMETHOD(JValue, GetFloat), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "float GetFloat(string& in name, bool isPath = false) const", asMETHOD(JValue, GetFloatB), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "double GetDouble() const", asMETHOD(JValue, GetDouble), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "double GetDouble(string& in name, bool isPath = false) const", asMETHOD(JValue, GetDoubleB), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "string& ToString() const", asMETHOD(JValue, ToString), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "string& ToString(int indent) const", asMETHOD(JValue, ToStringI), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "string& ToString(string& in name, bool isPath = false, int indent = -1) const", asMETHOD(JValue, ToStringB), thisCall); assert(r >= 0);

	r = engine->RegisterObjectMethod("JValue", "void SaveToFile(string& in path) ", asMETHOD(JValue, SaveToFile), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "void SaveToFile(string& in path, int indent) ", asMETHOD(JValue, SaveToFileI), thisCall); assert(r >= 0);
	//r = engine->RegisterObjectMethod("JValue", "bool Deserialize(?&out)", asFUNCTION(JValue::DeserializeC), asCALL_GENERIC); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool Deserialize(?&in)", asMETHOD(JValue, Deserialize), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool Set(string&in key, ?&in)", asMETHOD(JValue, SetByKey), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool SetByIndex(uint index, ?&in)", asMETHOD(JValue, SetByIndex), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool SetByPath(string&in key, ?&in)", asMETHOD(JValue, SetByPath), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool SetNull(string&in key)", asMETHOD(JValue, SetByKeyNull), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool SetNullByIndex(uint index)", asMETHOD(JValue, SetByIndexNull), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool SetNullByPath(string&in key)", asMETHOD(JValue, SetByPathNull), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool Add(?&in)", asMETHOD(JValue, Add), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool AddNull(?&in)", asMETHOD(JValue, AddNull), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool Remove(string&in key)", asMETHOD(JValue, RemoveByKey), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool RemoveByIndex(uint index)", asMETHOD(JValue, RemoveByIndex), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "bool RemoveByPath(string&in key)", asMETHOD(JValue, RemoveByPath), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "uint Count()", asMETHOD(JValue, Count), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "array<string>@ GetKeys()", asMETHOD(JValue, GetKeys), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JValue", "JvalueType GetType()", asMETHOD(JValue, GetType), thisCall); assert(r >= 0);


	//r = engine->RegisterObjectMethod("JValue", "bool Deserialize(?&out)", asMETHOD(JValue, DeserializePlus), thisCall); assert(r >= 0);


	r = engine->RegisterObjectMethod("JValue", "void Clear() const", asMETHOD(JValue, Clear), thisCall); assert(r >= 0);

	/*
		JValue End
	*/

	/*
	JSerializeConfig Start
	*/

	r = RegisterObject<JSerializeConfig>("JSerializeConfig", engine, asOBJ_REF | asOBJ_GC);
	r = engine->RegisterObjectMethod("JSerializeConfig", "JSerializeConfig@ Ignore(string& in name, int flags = JOPT_READWRITE) const", asMETHOD(JSerializeConfig, IgnoreFlag), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JSerializeConfig", "JSerializeConfig@ PropName(string& in name, string& in _alias, int flags = JOPT_READWRITE) const", asMETHOD(JSerializeConfig, PropNameFlag), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JSerializeConfig", "JSerializeConfig@ Clear() const", asMETHOD(JSerializeConfig, Clear), thisCall); assert(r >= 0);
	r = engine->RegisterObjectMethod("JSerializeConfig", "int Count() const", asMETHOD(JSerializeConfig, Count), thisCall); assert(r >= 0);


	/*
	JSerializeConfig End
	*/
}

JSerializeConfig::JSerializeConfig()
{
}
JSerializeConfig::~JSerializeConfig()
{
	FreeDefs();
}
void JSerializeConfig::FreeDefs()
{
	for (auto& [name, def] : propInfo)
	{
		delete def->readProp;
		delete def->writeProp;
		delete def;
	}
	propInfo.clear();
}

JSerializeConfig* JSerializeConfig::Ignore(CString& name)
{
	return IgnoreFlag(name, JOPT_READ | JOPT_WRITE);
}

JSerializeConfig* JSerializeConfig::IgnoreFlag(CString& name, int flags)
{
	this->AddRef();
	JPropDef* def = getOrCreateDef(name.c_str());
	if ((flags & JOPT_READ) == JOPT_READ)
	{
		def->readProp->ignore = true;
	}
	if ((flags & JOPT_WRITE) == JOPT_WRITE)
	{
		def->writeProp->ignore = true;
	}
	return this;
}

JSerializeConfig* JSerializeConfig::PropName(CString& name, CString& alias)
{
	return PropNameFlag(name, alias, JOPT_READ | JOPT_WRITE);
}

JSerializeConfig* JSerializeConfig::PropNameFlag(CString& _name, CString& _alias, int flags)
{
	this->AddRef();
	std::string alias = _alias.c_str();
	JPropDef* def = getOrCreateDef(_name.c_str());
	if ((flags & JOPT_READ) == JOPT_READ)
	{
		def->readProp->name = alias.c_str();
	}
	if ((flags & JOPT_WRITE) == JOPT_WRITE)
	{
		def->writeProp->name = alias.c_str();
	}
	return this;
}

JSerializeConfig::JPropDef* JSerializeConfig::GetPropDef(std::string name)
{
	auto it = this->propInfo.find(name);
	if (it != this->propInfo.end())
		return it->second;
	return nullptr;
}

JSerializeConfig* JSerializeConfig::Clear()
{
	this->AddRef();
	FreeDefs();
	return this;
}

int JSerializeConfig::Count()
{
	return this->propInfo.size();
}

JSerializeConfig::JPropDef* JSerializeConfig::getOrCreateDef(std::string name)
{
	JPropDef* def = nullptr;
	auto it = this->propInfo.find(name);
	if (it == propInfo.end())
	{
		this->propInfo[name] = def = new JPropDef();
	}
	else {
		def = it->second;
	}
	if (!def->readProp)
		def->readProp = new JPropInfo();
	if (!def->writeProp)
		def->writeProp = new JPropInfo();
	return def;
}
