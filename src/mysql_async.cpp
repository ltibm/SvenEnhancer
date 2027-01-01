// Parameterized and asynchronous MySQL queries.
#include <svenenhancer.h>
#include <mysql_sven.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <signal.h>
#endif

// The connection the background thread uses for one MySqlConnection. A MYSQL handle
// must not be shared between threads, so it is separate from the one Query() uses.
struct MySqlLink {
	MySqlConnectionConfig config;
	MYSQL* handle = nullptr;
	explicit MySqlLink(const MySqlConnectionConfig& source) : config(source) {}
	~MySqlLink()
	{
		if (handle)
			MysqlFn._close(handle);
	}
};

namespace
{
	struct MySqlJob {
		std::shared_ptr<MySqlLink> link;
		std::string query;
		SqlParams params;
		bool hasParams = false;
		// filled by the background thread
		MYSQL_RES* result = nullptr;
		std::string error;
		// used by the game thread only
		SEFunction* callback = nullptr;
		void* userData = nullptr;
		asIScriptModule* module = nullptr;
	};
	using JobPtr = std::shared_ptr<MySqlJob>;

	std::mutex g_Mutex;
	std::condition_variable g_Wake;
	std::deque<JobPtr> g_Requests;
	std::deque<JobPtr> g_Results;
	bool g_Stop = false;
	// a pointer, so that exiting without Meta_Detach does not call std::terminate
	std::thread* g_Thread = nullptr;
	// jobs whose callback has not run yet, game thread only
	std::vector<JobPtr> g_Pending;

	bool RunQuery(MYSQL* handle, const std::string& query, const SqlParams* params, MYSQL_RES*& result, std::string& error)
	{
		result = nullptr;
		error.clear();
		std::string built;
		if (params)
		{
			// a quote that comes back doubled means the server runs with NO_BACKSLASH_ESCAPES
			const bool backslashEscapes = MySqlEscape(handle, "'") != "''";
			if (!BuildSqlQuery(query, *params, backslashEscapes,
				[handle](const std::string& value) { return MySqlEscape(handle, value); }, built, error))
				return false;
		}
		if (MysqlFn.query(handle, params ? built.c_str() : query.c_str()) == 0)
		{
			result = MysqlFn.store_result(handle);
			if (result)
				return true;
		}
		// without a result this is either an error or a statement that returns no rows
		const char* message = MysqlFn.error(handle);
		if (message && *message)
			error = message;
		return error.empty();
	}

	void RunJob(MySqlJob& job)
	{
		MySqlLink& link = *job.link;
		// reconnect before the query, never repeat one that may already have run
		if (link.handle && MysqlFn.ping(link.handle) != 0)
		{
			MysqlFn._close(link.handle);
			link.handle = nullptr;
		}
		if (!link.handle)
		{
			link.handle = MysqlFn.init(nullptr);
			if (!link.handle)
			{
				job.error = "mysql_init failed";
				return;
			}
			unsigned int timeout = 10;
			if (MysqlFn.options)
				MysqlFn.options(link.handle, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);
			const MySqlConnectionConfig& config = link.config;
			if (!MysqlFn.real_connect(link.handle, config.host.c_str(), config.username.c_str(), config.password.c_str(), config.database.c_str(), config.port, nullptr, 0))
			{
				job.error = MysqlFn.error(link.handle);
				MysqlFn._close(link.handle);
				link.handle = nullptr;
				return;
			}
		}
		RunQuery(link.handle, job.query, job.hasParams ? &job.params : nullptr, job.result, job.error);
	}

	void Worker()
	{
#ifndef _WIN32
		// a write to a dropped socket must not kill the server process
		sigset_t blocked;
		sigemptyset(&blocked);
		sigaddset(&blocked, SIGPIPE);
		pthread_sigmask(SIG_BLOCK, &blocked, nullptr);
#endif
		while (true)
		{
			JobPtr job;
			{
				std::unique_lock<std::mutex> lock(g_Mutex);
				g_Wake.wait(lock, [] { return g_Stop || !g_Requests.empty(); });
				// queued queries are finished before stopping
				if (g_Requests.empty())
					break;
				job = std::move(g_Requests.front());
				g_Requests.pop_front();
			}
			RunJob(*job);
			// let go of the connection here, so that the last user closes it off the game thread
			job->link.reset();
			std::lock_guard<std::mutex> lock(g_Mutex);
			g_Results.push_back(std::move(job));
		}
		if (MysqlFn.thread_end)
			MysqlFn.thread_end();
	}

	void Submit(JobPtr job)
	{
		g_Pending.push_back(job);
		{
			std::lock_guard<std::mutex> lock(g_Mutex);
			g_Requests.push_back(std::move(job));
			if (!g_Thread)
			{
				g_Stop = false;
				g_Thread = new std::thread(Worker);
			}
		}
		g_Wake.notify_one();
	}

	void ReleaseHandles(MySqlJob& job)
	{
		if (job.callback)
		{
			job.callback->Release();
			delete job.callback;
			job.callback = nullptr;
		}
		ReleaseASObject(job.userData, "any");
		job.userData = nullptr;
	}

	template <class T>
	std::string NumberText(T value)
	{
		char buffer[64];
		const auto end = std::to_chars(buffer, buffer + sizeof(buffer), value).ptr;
		return std::string(buffer, end);
	}

	bool ToParam(CScriptDictValue& value, SqlParam& param)
	{
		const int rawType = value.GetTypeId();
		const int type = rawType & ~(asTYPEID_OBJHANDLE | asTYPEID_HANDLETOCONST);
		// a plain null arrives as void, a null handle as an empty pointer
		if (rawType == asTYPEID_VOID || ((rawType & asTYPEID_OBJHANDLE) && !value.m_valueObj))
		{
			param.value = "NULL";
			return true;
		}
		switch (type)
		{
		case asTYPEID_BOOL: param.value = static_cast<char>(value.m_valueInt) ? "1" : "0"; return true;
		case asTYPEID_INT8: param.value = NumberText(static_cast<int>(static_cast<signed char>(value.m_valueInt))); return true;
		case asTYPEID_INT16: param.value = NumberText(static_cast<short>(value.m_valueInt)); return true;
		case asTYPEID_INT32: param.value = NumberText(static_cast<int>(value.m_valueInt)); return true;
		case asTYPEID_INT64: param.value = NumberText(static_cast<long long>(value.m_valueInt)); return true;
		case asTYPEID_UINT8: param.value = NumberText(static_cast<unsigned int>(static_cast<unsigned char>(value.m_valueInt))); return true;
		case asTYPEID_UINT16: param.value = NumberText(static_cast<unsigned short>(value.m_valueInt)); return true;
		case asTYPEID_UINT32: param.value = NumberText(static_cast<unsigned int>(value.m_valueInt)); return true;
		case asTYPEID_UINT64: param.value = NumberText(static_cast<unsigned long long>(value.m_valueInt)); return true;
		case asTYPEID_FLOAT:
		case asTYPEID_DOUBLE:
			// the dictionary keeps both as double
			param.value = std::isfinite(value.m_valueFlt) ? NumberText(value.m_valueFlt) : "NULL";
			return true;
		}
		if (type == AS_TYPEID_STRING)
		{
			CString* text = static_cast<CString*>(value.m_valueObj);
			param.value = text->c_str();
			param.isText = true;
			return true;
		}
		if (type == AS_TYPEID_DATETIME)
		{
			CDateTimeHelper helper(value.m_valueObj);
			const time_t seconds = static_cast<time_t>(helper.ToUnix());
			tm parts{};
#ifdef _WIN32
			if (gmtime_s(&parts, &seconds) != 0)
				return false;
#else
			if (!gmtime_r(&seconds, &parts))
				return false;
#endif
			char buffer[32];
			strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &parts);
			param.value = buffer;
			param.isText = true;
			return true;
		}
		// enums
		if (!(type & asTYPEID_MASK_OBJECT))
		{
			param.value = NumberText(static_cast<int>(value.m_valueInt));
			return true;
		}
		return false;
	}

	// releases the dictionary handle the script passed in
	bool ToParams(CScriptDictionary* dictionary, SqlParams& params, std::string& error)
	{
		if (!dictionary)
			return true;
		{
			CDictHelper helpers(dictionary);
			for (auto& key : helpers.getKeysV2())
			{
				auto value = helpers.getByName(key);
				SqlParam param;
				if (!value || !ToParam(*value, param))
				{
					error = std::string("unsupported type for parameter ") + key.c_str();
					break;
				}
				params.emplace(key.c_str(), std::move(param));
			}
		}
		ReleaseASObject(dictionary, "dictionary");
		return error.empty();
	}

	// takes over the result, the rows keep it alive
	CScriptArray* MakeRows(MYSQL_RES* result)
	{
		asIScriptEngine* engine = GetASEngine();
		asITypeInfo* arrayType = engine->GetTypeInfoByDecl("array<MySqlRow@>");
		void* rows = engine->CreateScriptObject(arrayType);
		if (!result)
			return static_cast<CScriptArray*>(rows);
		MySqlStoreResult* store = new MySqlStoreResult(result, true);
		asIScriptFunction* insertLast = arrayType->GetMethodByName("insertLast");
		asIScriptContext* context = engine->RequestContext();
		while (MySqlRow* row = store->FetchRow())
		{
			context->Prepare(insertLast);
			context->SetObject(rows);
			context->SetArgAddress(0, &row);
			context->Execute();
			context->Unprepare();
			row->Release(); // the array holds its own reference
		}
		engine->ReturnContext(context);
		store->Release();
		return static_cast<CScriptArray*>(rows);
	}

	void PrintError(const std::string& error)
	{
		const std::string message = "[Sven Enhancer] MySql: " + error + "\r\n";
		g_engfuncs.pfnServerPrint(message.c_str());
	}
}

void MySqlAsync_Frame()
{
	if (g_Pending.empty())
		return;
	std::deque<JobPtr> finished;
	{
		std::lock_guard<std::mutex> lock(g_Mutex);
		finished.swap(g_Results);
	}
	for (auto& job : finished)
	{
		std::erase(g_Pending, job);
		if (!job->error.empty())
			PrintError(job->error);
		if (job->callback && job->callback->GetFunction())
		{
			CScriptArray* rows = nullptr; // null tells the script that the query failed
			if (job->error.empty())
			{
				rows = MakeRows(job->result);
				job->result = nullptr;
			}
			asIScriptEngine* engine = GetASEngine();
			asIScriptContext* context = engine->RequestContext();
			job->callback->BeginCall();
			context->Prepare(job->callback->GetFunction());
			context->SetArgObject(0, rows);
			context->SetArgObject(1, job->userData);
			context->Execute();
			context->Unprepare();
			job->callback->EndCall();
			engine->ReturnContext(context);
			ReleaseASObject(rows, "array<MySqlRow@>");
		}
		if (job->result)
		{
			MysqlFn.free_result(job->result);
			job->result = nullptr;
		}
		ReleaseHandles(*job);
	}
}

// the queries of a plugin that is unloading still run, its callbacks do not
void MySqlAsync_ForgetModule(asIScriptModule* module)
{
	for (auto& job : g_Pending)
		if (job->module == module)
			ReleaseHandles(*job);
}

void StopMySqlWorker()
{
	if (!g_Thread)
		return;
	{
		std::lock_guard<std::mutex> lock(g_Mutex);
		g_Stop = true;
	}
	g_Wake.notify_one();
	g_Thread->join();
	delete g_Thread;
	g_Thread = nullptr;
}

void MySqlConnection::StartAsync()
{
	this->link = std::make_shared<MySqlLink>(*this->config);
}

bool MySqlConnection::QueryParams(CString& query, CScriptDictionary* parameters)
{
	SqlParams params;
	const bool hasParams = parameters != nullptr;
	this->lastError.clear();
	if (!ToParams(parameters, params, this->lastError) || !this->_isopened)
		return false;
	MYSQL_RES* result = nullptr;
	const bool ok = RunQuery(this->connection, query.c_str(), hasParams ? &params : nullptr, result, this->lastError);
	// Query() does not return rows, Execute() does
	if (result)
		MysqlFn.free_result(result);
	return ok;
}

CScriptArray* MySqlConnection::Execute(CString& query, CScriptDictionary* parameters)
{
	SqlParams params;
	const bool hasParams = parameters != nullptr;
	this->lastError.clear();
	if (!ToParams(parameters, params, this->lastError) || !this->_isopened)
		return nullptr;
	MYSQL_RES* result = nullptr;
	if (!RunQuery(this->connection, query.c_str(), hasParams ? &params : nullptr, result, this->lastError))
		return nullptr;
	return MakeRows(result);
}

bool MySqlConnection::ExecuteAsync(CString& query, asIScriptFunction* callback, void* userData)
{
	return ExecuteAsyncParams(query, nullptr, callback, userData);
}

bool MySqlConnection::ExecuteAsyncParams(CString& query, CScriptDictionary* parameters, asIScriptFunction* callback, void* userData)
{
	JobPtr job = std::make_shared<MySqlJob>();
	job->callback = SEFunction::CreateFromFn(callback);
	job->userData = userData;
	job->hasParams = parameters != nullptr;
	this->lastError.clear();
	if (!ToParams(parameters, job->params, this->lastError) || !this->_isopened || !this->link)
	{
		ReleaseHandles(*job);
		return false;
	}
	job->link = this->link;
	job->query = query.c_str();
	job->module = GetActiveModule();
	Submit(std::move(job));
	return true;
}
