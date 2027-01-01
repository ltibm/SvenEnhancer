#include "rest.h"
#include "netthread.h"
#include <future>
std::vector<RestClient*> g_RestClients;
std::mutex g_RestMutex;
//Register angelscript bindings for RestClient
void RestClient::RegisterAngelScript(CASDocumentation* pASDoc, asIScriptEngine* engine)
{
    int r = 0;
    r = RegisterObject<RestResponse>("RestResponse", engine, asOBJ_REF | asOBJ_GC); assert(r >= 0);
	r = engine->RegisterObjectProperty("RestResponse", "string Body", asOFFSET(RestResponse, Body)); assert(r >= 0);
	r = engine->RegisterObjectProperty("RestResponse", "int StatusCode", asOFFSET(RestResponse, StatusCode)); assert(r >= 0);
	r = engine->RegisterObjectMethod("RestResponse", "string& GetHeader(string&in key)", asMETHOD(RestResponse, GetHeader), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestResponse", "string& GetHeader(uint index)", asMETHOD(RestResponse, GetHeaderValue), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestResponse", "string& GetHeaderKey(uint index)", asMETHOD(RestResponse, GetHeaderKey), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestResponse", "uint HeaderCount()", asMETHOD(RestResponse, HeaderCount), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestResponse", "bool IsSuccessStatusCode()", asMETHOD(RestResponse, IsSuccessStatusCode), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestResponse", "JValue@ GetJsonBody()", asMETHOD(RestResponse, GetJsonBody), asCALL_THISCALL); assert(r >= 0);
    r = RegisterObject<RestRequest>("RestRequest", engine, asOBJ_REF | asOBJ_GC); assert(r >= 0);
    r = engine->RegisterObjectProperty("RestRequest", "string Url", asOFFSET(RestRequest, Url)); assert(r >= 0);
	r = engine->RegisterObjectBehaviour("RestRequest", asBEHAVE_FACTORY, "RestRequest@ RestRequest()", asFUNCTION(RestRequest::Factory), asCALL_CDECL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestRequest", "string& get_Body()", asMETHOD(RestRequest, GetBody), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestRequest", "void AddBody(string&in body, string&in contentType =\"text/plain\")", asMETHOD(RestRequest, SetBody), asCALL_THISCALL); assert(r >= 0);
	r = engine->RegisterObjectMethod("RestRequest", "void AddJsonBody(?&in obj)", asMETHOD(RestRequest, AddJsonBody), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectProperty("RestRequest", "string Method", asOFFSET(RestRequest, Method)); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestRequest", "RestRequest@ AddHeader(string&in key, string&in value)", asMETHOD(RestRequest, AddHeader), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestRequest", "RestRequest@ AddQueryParam(string&in key, string&in value)", asMETHOD(RestRequest, AddQueryParam), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestRequest", "string& GetQueryString()", asMETHOD(RestRequest, GetQueryStringAS), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestRequest", "void ClearQueryParams()", asMETHOD(RestRequest, ClearQueryParams), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestRequest", "void ClearHeaders()", asMETHOD(RestRequest, ClearHeaders), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectProperty("RestRequest", "any@ UserData", asOFFSET(RestRequest, data)); assert(r >= 0);


	r = RegisterObject<RestContext>("RestContext", engine, asOBJ_REF | asOBJ_GC); assert(r >= 0);
    r = engine->RegisterObjectProperty("RestContext", "RestRequest@ Request", asOFFSET(RestContext, Request)); assert(r >= 0);
    r = engine->RegisterObjectProperty("RestContext", "RestResponse@ Response", asOFFSET(RestContext, Response)); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestContext", "any@ get_UserData() const", asMETHOD(RestContext, GetUserData), asCALL_THISCALL); assert(r >= 0);

    ASEXT_RegisterFuncDef(pASDoc, "callback for ExecuteAsync", "void RestCallback(RestContext@ context)");

    r = RegisterObject<RestClient>("RestClient", engine, asOBJ_REF | asOBJ_GC); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("RestClient", asBEHAVE_FACTORY, "RestClient@ RestClient()", asFUNCTION(RestClient::Factory), asCALL_CDECL); assert(r >= 0);
	r = engine->RegisterObjectMethod("RestClient", "RestResponse@ Execute(RestRequest@ request)", asMETHOD(RestClient, Execute), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("RestClient", "bool ExecuteAsync(RestRequest@ request, RestCallback@ callback = null)", asMETHOD(RestClient, ExecuteAsync), asCALL_THISCALL); assert(r >= 0);
	r = engine->RegisterObjectProperty("RestClient", "uint ConnectionTimeoutMs", asOFFSET(RestClient, ConnectionTimeoutMs)); assert(r >= 0);
    r = engine->RegisterObjectProperty("RestClient", "uint TimeoutMs", asOFFSET(RestClient, TimeoutMs)); assert(r >= 0);
}

size_t RestClient::WriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    InternalRequest* job = (InternalRequest*)userp;
    if (job && job->Request) {
        job->ResponseBuffer.append((char*)contents, total);
    }
    return total;
}

size_t RestClient::HeaderCallback(char* buffer, size_t size, size_t nitems, void* userdata)
{
    size_t totalSize = size * nitems;
    InternalRequest* req = static_cast<InternalRequest*>(userdata);
    if (!req)
        return totalSize;
    std::string line(buffer, totalSize);
    if (!line.empty() && line.back() == '\n')
        line.pop_back();
    if (!line.empty() && line.back() == '\r')
        line.pop_back();
    if (line.empty())
        return totalSize;
    if (line.rfind("HTTP/", 0) == 0 || line.rfind("http/", 0) == 0)
        return totalSize;
    size_t sep = line.find(':');
    if (sep != std::string::npos)
    {
        std::string key = line.substr(0, sep);
        std::string value = line.substr(sep + 1);
        RestUtils::Trim(key);
        RestUtils::Trim(value);
        req->Headers.Add(key, value);
    }
    return totalSize;
}
void RestClient::RestFrame(void)
{
	// transfers run on the network thread, only the results are handled here
	RestClient::DispatchAll();
}
namespace
{
    // One REST transfer on the network thread. It touches nothing that belongs
    // to the engine; the script objects are built later on the game thread.
    class RestTask : public NetTask
    {
    public:
        RestTask(InternalRequest* job, std::promise<void>* waiter) : m_Job(job), m_Waiter(waiter) {}

        bool Start(CURLM* multi) override
        {
            CurlFn._curl_easy_setopt(m_Job->Curl, CURLOPT_PRIVATE, static_cast<NetTask*>(this));
            if (CurlFn._curl_multi_add_handle(multi, m_Job->Curl) == CURLM_OK)
                return true;
            Finish(multi);
            return false;
        }
        void Done(CURLM* multi, CURLcode) override
        {
            CurlFn._curl_easy_getinfo(m_Job->Curl, CURLINFO_RESPONSE_CODE, &m_Job->Status);
            Finish(multi);
        }
        bool Tick(CURLM*) override { return m_Job != nullptr; }
        void Cancel(CURLM* multi) override
        {
            if (m_Job)
                Finish(multi);
        }

    private:
        // hands the job back to the game thread, it must not be touched afterwards
        void Finish(CURLM* multi)
        {
            CurlFn._curl_multi_remove_handle(multi, m_Job->Curl);
            CurlFn._curl_easy_cleanup(m_Job->Curl);
            m_Job->Curl = nullptr;
            if (m_Job->HeaderList)
                CurlFn._curl_slist_free_all(m_Job->HeaderList);
            m_Job->HeaderList = nullptr;

            InternalRequest* job = m_Job;
            m_Job = nullptr;
            if (m_Waiter)
            {
                m_Waiter->set_value();
                return;
            }
            std::lock_guard<std::recursive_mutex> lock(g_ClientMutex);
            m_Completed.push(job);
        }

        InternalRequest* m_Job;
        std::promise<void>* m_Waiter; // set for Execute(), which blocks on it
    };

    RestResponse* CreateResponse(InternalRequest& job)
    {
        RestResponse* response = new RestResponse();
        response->StatusCode = static_cast<int>(job.Status);
        response->Body.assign(job.ResponseBuffer.c_str(), job.ResponseBuffer.size());
        response->Headers = job.Headers;
        return response;
    }
}

RestResponse* RestClient::Execute(RestRequest* request)
{
    if (!request)
        return nullptr;
    InternalRequest job; // releases the request on every way out
    job.Request = request;
    CURL* curl = CurlPrepare(request, false);
    if (!curl)
        return nullptr;
    job.Curl = curl;
    job.HeaderList = RestUtils::BuildHeaders(request->Headers);
    CurlFn._curl_easy_setopt(curl, CURLOPT_HTTPHEADER, job.HeaderList);
    CurlFn._curl_easy_setopt(curl, CURLOPT_WRITEDATA, &job);
    CurlFn._curl_easy_setopt(curl, CURLOPT_HEADERDATA, &job);

    // the game waits here, the other transfers keep running
    std::promise<void> done;
    std::future<void> finished = done.get_future();
    NetThread::Submit(std::make_shared<RestTask>(&job, &done));
    finished.wait();
    return CreateResponse(job);
}

bool RestClient::ExecuteAsync(RestRequest* request, asIScriptFunction* callback) {
    // the engine hands over a reference to both handles, the job owns them now
    InternalRequest* job = new InternalRequest();
    job->Request = request;
    job->Callback = SEFunction::CreateFromFn(callback);
    if (request && request->data)
    {
		job->UserData = request->data;
        auto engine = GetASEngine();
        engine->AddRefScriptObject(job->UserData, engine->GetTypeInfoByDecl("any"));
    }

	CURL* curl = request ? CurlPrepare(request, true) : nullptr;
    if (!curl)
    {
        delete job;
        return false;
    }

    //this->AddRef();
    job->Curl = curl;
    curl_slist* headerList = RestUtils::BuildHeaders(request->Headers);
	job->HeaderList = headerList;
    CurlFn._curl_easy_setopt(curl, CURLOPT_HEADERDATA, job);
    CurlFn._curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headerList);
    CurlFn._curl_easy_setopt(curl, CURLOPT_WRITEDATA, job);
    NetThread::Submit(std::make_shared<RestTask>(job, nullptr));
 
    return true;
}
//For common options
CURL* RestClient::CurlPrepare(RestRequest* request, bool isAsync)
{
    if (!CurlFn._curl_easy_init)
        return nullptr;

    CURL* curl = CurlFn._curl_easy_init();
    if (!curl)
        return nullptr;
	std::string _bUrl(BaseUrl.c_str());
	std::string furl = request->BuildUrl(_bUrl, curl);
    CurlFn._curl_easy_setopt(curl, CURLOPT_URL, furl.c_str());
    CurlFn._curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    CurlFn._curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCallback);
    CurlFn._curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    CurlFn._curl_easy_setopt(curl, CURLOPT_WRITEDATA, request);
    CurlFn._curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(TimeoutMs));
    CurlFn._curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(ConnectionTimeoutMs));
    if (request->Headers.Contains("content-length"))
    {
		request->Headers.Remove("content-length");
    }
    bool allowBody = true;
	if (request->GetMethod() == "post")
    {
        CurlFn._curl_easy_setopt(curl, CURLOPT_POST, 1L);
    }
    else if (request->GetMethod() == "put")
    {
        CurlFn._curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "PUT");
    }
    else if (request->GetMethod() == "delete")
    {
        CurlFn._curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
    }
    else if (request->GetMethod() == "patch")
    {
        CurlFn._curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "PATCH");
    }
    else 
    {
        allowBody = false;
        CurlFn._curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    }
    if (allowBody)
    {
        if (request->Body.length() > 0)
        {
			CurlFn._curl_easy_setopt(curl, CURLOPT_COPYPOSTFIELDS, request->Body.c_str()); // the script may change Body meanwhile
        }
        else {

            CurlFn._curl_easy_setopt(curl, CURLOPT_POSTFIELDS, "");
            CurlFn._curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, 0L);
        }

    }
    return curl;
}
void RestClient::DispatchAll()
{
    std::lock_guard<std::mutex> guard(g_RestMutex);

    if (std::lock_guard<std::recursive_mutex> lock(g_ClientMutex); m_Completed.empty())
        return;
    auto engine = GetASEngine();
    asIScriptContext* ctx = engine->RequestContext();
    while (!m_Completed.empty()) {
        InternalRequest* job = nullptr;
        {
            std::lock_guard<std::recursive_mutex> lock(g_ClientMutex);
            if (m_Completed.empty()) break;
            job = m_Completed.front();
            m_Completed.pop();
        }
        if (job && job->Callback && job->Callback->GetFunction()) {

            if (engine) {
                job->Callback->BeginCall();
                ctx->Prepare(job->Callback->GetFunction());
                auto context = RestContext::Factory();
                context->Request = job->Request;
                context->Response = CreateResponse(*job);
				context->UserData = job->UserData;
                // the context owns these now
                job->Request = nullptr;
                job->UserData = nullptr;
                ctx->SetArgObject(0, context);
                ctx->Execute();
                ctx->Unprepare();
                job->Callback->EndCall();
                context->Release();

            }
        }
        if (job) {
            delete job;
        }
    }
    engine->ReturnContext(ctx);
}
InternalRequest::~InternalRequest()
{
    if (Callback)
    {
        Callback->Release();
        delete Callback;
    }
    if (Request) Request->Release();
    if (Response) Response->Release();
    ReleaseASObject(UserData, "any");
}
RestClient* RestClient::Factory()
{
    RestClient* obj = new RestClient();
    CASServerManager* manager = ASEXT_GetServerManager();
    asIScriptEngine* engine = manager->scriptEngine;
    asITypeInfo* type = engine->GetTypeInfoByName("RestClient");
    engine->NotifyGarbageCollectorOfNewObject(obj, type);
    return obj;
}