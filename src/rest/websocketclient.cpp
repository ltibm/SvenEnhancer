#include "websocketclient.h"
#include <algorithm>

namespace
{
    constexpr int MaxEventsPerFrame = 64;
    // keeps a zero timeout from retrying on every frame
    constexpr unsigned int MinReconnectTimeoutMs = 1000;

    // Connected clients; one reference is held on each, so a script may drop its
    // handle and still receive callbacks.
    std::vector<WebSocketClient*> g_Active;
    // Aborted connections, deleted once their thread has ended.
    std::vector<std::shared_ptr<WsConnection>> g_Retired;

    std::string ToStd(const CString& value)
    {
        return value.c_str() ? std::string(value.c_str(), value.length()) : std::string();
    }

    // CString has no destructor, this one frees it.
    struct ScriptString
    {
        CString Value{};
        explicit ScriptString(const std::string& text) { Value.assign(text.c_str(), text.size()); }
        ~ScriptString() { Value.dtor(); }
    };

    template <typename SetArgs>
    void Invoke(const SEFunction* callback, SetArgs setArgs)
    {
        if (!callback || !callback->function)
            return;
        // copy: the script may replace this callback while it is running
        SEFunction call = *callback;
        call.function->AddRef();
        auto engine = GetASEngine();
        asIScriptContext* context = engine->RequestContext();
        call.BeginCall();
        if (context->Prepare(call.function) >= 0)
        {
            setArgs(context);
            context->Execute();
        }
        context->Unprepare();
        call.EndCall();
        engine->ReturnContext(context);
        call.function->Release();
    }

    bool ToJson(void* obj, int typeId, nlohmann::json& out)
    {
        if (!obj)
            return false;
        switch (typeId)
        {
        case asTYPEID_BOOL:   out = *static_cast<bool*>(obj); return true;
        case asTYPEID_INT8:   out = *static_cast<asINT8*>(obj); return true;
        case asTYPEID_INT16:  out = *static_cast<asINT16*>(obj); return true;
        case asTYPEID_INT32:  out = *static_cast<asINT32*>(obj); return true;
        case asTYPEID_INT64:  out = *static_cast<asINT64*>(obj); return true;
        case asTYPEID_UINT8:  out = *static_cast<asBYTE*>(obj); return true;
        case asTYPEID_UINT16: out = *static_cast<asWORD*>(obj); return true;
        case asTYPEID_UINT32: out = *static_cast<asDWORD*>(obj); return true;
        case asTYPEID_UINT64: out = *static_cast<asQWORD*>(obj); return true;
        case asTYPEID_FLOAT:  out = *static_cast<float*>(obj); return true;
        case asTYPEID_DOUBLE: out = *static_cast<double*>(obj); return true;
        }
        if (typeId & asTYPEID_OBJHANDLE)
            obj = *static_cast<void**>(obj);
        auto type = GetASEngine()->GetTypeInfoById(typeId);
        if (!obj || !type)
            return false;
        JValue* value = new JValue();
        value->FillFromObject(obj, type);
        out = std::move(value->json);
        value->Release();
        return true;
    }

    std::string Dump(const nlohmann::json& value)
    {
        // replace invalid UTF-8 (player names) instead of throwing
        return value.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    }
}

WebSocketClient::WebSocketClient()
{
    Url.assign("", 0);
    EventKey.assign("event", 5);
    DataKey.assign("data", 4);
}

WebSocketClient::~WebSocketClient()
{
    ReleaseCallbacks();
    if (m_Connection)
    {
        m_Connection->Abort();
        g_Retired.push_back(std::move(m_Connection));
    }
    if (UserData)
    {
        auto engine = GetASEngine();
        engine->ReleaseScriptObject(UserData, engine->GetTypeInfoByName("any"));
    }
    Url.dtor();
    EventKey.dtor();
    DataKey.dtor();
}

WebSocketClient* WebSocketClient::Factory()
{
    WebSocketClient* obj = new WebSocketClient();
    asIScriptEngine* engine = ASEXT_GetServerManager()->scriptEngine;
    engine->NotifyGarbageCollectorOfNewObject(obj, engine->GetTypeInfoByName("WebSocketClient"));
    if (auto context = static_cast<asIScriptContext*>(ASEXT_GetCurrentContext()))
    {
        if (auto function = context->GetFunction())
            obj->m_Module = function->GetModule();
    }
    return obj;
}

WebSocketClient* WebSocketClient::FactoryUrl(const CString& url)
{
    WebSocketClient* obj = Factory();
    const std::string value = ToStd(url);
    obj->Url.assign(value.c_str(), value.size());
    return obj;
}

bool WebSocketClient::Connect()
{
    if (m_State != State::Closed)
        return false;
    // a call from the script starts over
    m_ClosedByUser = false;
    m_ReconnectScheduled = false;
    m_ReconnectAttempts = 0;
    return Open();
}

void WebSocketClient::ReconnectIfDue()
{
    if (!m_ReconnectScheduled)
        return;
    if (!AutoReconnect)
    {
        m_ReconnectScheduled = false;
        return;
    }
    if (std::chrono::steady_clock::now() < m_ReconnectAt)
        return;
    m_ReconnectScheduled = false;
    m_ReconnectAttempts++;
    Open(); // fails only for an invalid URL, which retrying would not fix
}

bool WebSocketClient::Open()
{
    if (m_State != State::Closed)
        return false;

    std::string url = ToStd(Url);
    url = url.substr(0, url.find('#'));
    if (!CurlFn._curl_easy_init || !CurlFn._curl_easy_send || !CurlFn._curl_easy_recv || !CurlFn._curl_easy_strerror)
        return false;
    // once, on the game thread, before any worker thread starts
    static const CURLcode globalInit = CurlFn._curl_global_init(CURL_GLOBAL_DEFAULT);
    CURL* curl = globalInit == CURLE_OK ? CurlFn._curl_easy_init() : nullptr;
    if (!curl)
        return false;
    for (const auto& [key, value] : m_QueryParams)
    {
        url += url.find('?') == std::string::npos ? "?" : "&";
        url += RestUtils::UrlEncode(curl, key) + "=" + RestUtils::UrlEncode(curl, value);
    }
    CurlFn._curl_easy_cleanup(curl);

    WsOptions options;
    if (!WsConnection::ParseUrl(url, options.CurlUrl, options.Host, options.Target))
        return false;
    for (const auto& [name, values] : m_Headers.GetAllData())
        for (const auto& value : values)
            options.Headers.emplace_back(name, value);
    options.ConnectTimeoutMs = static_cast<long>(ConnectionTimeoutMs);
    options.PingIntervalMs = static_cast<long>(PingIntervalMs);
    options.MaxMessageBytes = MaxMessageSize;
    options.VerifySsl = VerifySsl;

    m_Connection = WsConnection::Create(std::move(options), std::move(m_Pending));
    m_Pending.clear();
    m_State = State::Connecting;
    if (std::find(g_Active.begin(), g_Active.end(), this) == g_Active.end())
    {
        AddRef();
        g_Active.push_back(this);
    }
    return true;
}

void WebSocketClient::Close(int code, const CString& reason)
{
    // also cancels a reconnect that is still waiting
    m_ClosedByUser = true;
    m_ReconnectScheduled = false;
    if (m_State == State::Closed || m_State == State::Closing || !m_Connection)
        return;
    m_State = State::Closing;
    m_Connection->Close(code, ToStd(reason));
}

bool WebSocketClient::Queue(std::string message)
{
    if (m_Connection)
        return m_State != State::Closing && m_Connection->Send(std::move(message));
    if (m_Pending.size() >= WsConnection::MaxQueuedMessages)
        return false;
    m_Pending.push_back(std::move(message));
    return true;
}

bool WebSocketClient::Send(const CString& message)
{
    return Queue(ToStd(message));
}

bool WebSocketClient::AddJsonMessage(void* obj, int typeId)
{
    nlohmann::json value;
    return ToJson(obj, typeId, value) && Queue(Dump(value));
}

bool WebSocketClient::Emit(const CString& event, void* obj, int typeId)
{
    nlohmann::json data;
    if (!ToJson(obj, typeId, data))
        return false;
    nlohmann::json message = nlohmann::json::object();
    message[ToStd(EventKey)] = ToStd(event);
    message[ToStd(DataKey)] = std::move(data);
    return Queue(Dump(message));
}

WebSocketClient* WebSocketClient::AddHeader(const CString& key, const CString& value)
{
    AddRef();
    m_Headers.Add(ToStd(key), ToStd(value));
    return this;
}

WebSocketClient* WebSocketClient::AddQueryParam(const CString& key, const CString& value)
{
    AddRef();
    m_QueryParams.emplace_back(ToStd(key), ToStd(value));
    return this;
}

// The script engine hands over one reference with every callback handle.
void WebSocketClient::SetCallback(SEFunction*& slot, asIScriptFunction* callback)
{
    if (slot)
    {
        slot->Release();
        delete slot;
        slot = nullptr;
    }
    if (callback)
        slot = SEFunction::CreateFromFn(callback);
}

void WebSocketClient::OnEvent(const CString& event, asIScriptFunction* callback)
{
    const std::string name = ToStd(event);
    SetCallback(m_OnEvents[name], callback);
    if (!callback)
        m_OnEvents.erase(name);
}

void WebSocketClient::Off(const CString& event)
{
    OnEvent(event, nullptr);
}

void WebSocketClient::ReleaseCallbacks()
{
    SetCallback(m_OnOpen, nullptr);
    SetCallback(m_OnMessage, nullptr);
    SetCallback(m_OnClose, nullptr);
    SetCallback(m_OnError, nullptr);
    for (auto& [name, callback] : m_OnEvents)
        SetCallback(callback, nullptr);
    m_OnEvents.clear();
}

void WebSocketClient::DispatchMessage(const std::string& message)
{
    if (m_OnMessage)
    {
        ScriptString text(message);
        Invoke(m_OnMessage, [&](asIScriptContext* context) {
            context->SetArgObject(0, this);
            context->SetArgObject(1, &text.Value);
            });
    }

    if (m_OnEvents.empty())
        return;
    const nlohmann::json parsed = nlohmann::json::parse(message, nullptr, false);
    if (!parsed.is_object())
        return;
    const auto name = parsed.find(ToStd(EventKey));
    if (name == parsed.end() || !name->is_string())
        return;
    const auto handler = m_OnEvents.find(name->get<std::string>());
    if (handler == m_OnEvents.end())
        return;

    // without a data member the whole message is the data
    const auto data = parsed.find(ToStd(DataKey));
    JValue* value = new JValue();
    value->json = data != parsed.end() ? *data : parsed;
    Invoke(handler->second, [&](asIScriptContext* context) {
        context->SetArgObject(0, this);
        context->SetArgObject(1, value);
        });
    value->Release();
}

void WebSocketClient::DispatchPending()
{
    WsEvent event;
    for (int i = 0; i < MaxEventsPerFrame && m_Connection && m_Connection->Poll(event); i++)
    {
        switch (event.Kind)
        {
        case WsEvent::Type::Open:
            if (m_State != State::Connecting)
                break;
            m_State = State::Open;
            m_ReconnectAttempts = 0;
            Invoke(m_OnOpen, [&](asIScriptContext* context) {
                context->SetArgObject(0, this);
                });
            break;
        case WsEvent::Type::Message:
            DispatchMessage(event.Data);
            break;
        case WsEvent::Type::Error:
        {
            ScriptString text(event.Data);
            Invoke(m_OnError, [&](asIScriptContext* context) {
                context->SetArgObject(0, this);
                context->SetArgObject(1, &text.Value);
                });
            break;
        }
        case WsEvent::Type::Close:
        {
            g_Retired.push_back(std::move(m_Connection));
            m_State = State::Closed;
            // scheduled before OnClose, so the script can still cancel it with Close()
            if (AutoReconnect && !m_ClosedByUser &&
                (AutoReconnectCount == 0 || m_ReconnectAttempts < AutoReconnectCount))
            {
                m_ReconnectScheduled = true;
                m_ReconnectAt = std::chrono::steady_clock::now() +
                    std::chrono::milliseconds((std::max)(AutoReconnectTimeout, MinReconnectTimeoutMs));
            }
            ScriptString reason(event.Data);
            Invoke(m_OnClose, [&](asIScriptContext* context) {
                context->SetArgObject(0, this);
                context->SetArgDWord(1, static_cast<asDWORD>(event.Code));
                context->SetArgObject(2, &reason.Value);
                });
            return; // OnClose may already have reconnected
        }
        }
    }
}

void WebSocketClient::Frame()
{
    std::erase_if(g_Retired, [](const auto& connection) { return connection->Finished(); });
    if (g_Active.empty())
        return;

    // callbacks may connect other clients, so work on a copy
    const std::vector<WebSocketClient*> clients = g_Active;
    for (auto* client : clients)
        client->AddRef();
    for (auto* client : clients)
    {
        client->DispatchPending();
        client->ReconnectIfDue();
    }

    std::vector<WebSocketClient*> finished;
    std::erase_if(g_Active, [&](WebSocketClient* client) {
        if (client->m_State != State::Closed || client->m_ReconnectScheduled)
            return false;
        finished.push_back(client);
        return true;
        });
    for (auto* client : finished)
        client->Release();
    for (auto* client : clients)
        client->Release();
}

void WebSocketClient::OnModuleDiscard(asIScriptModule* module)
{
    std::vector<WebSocketClient*> discarded;
    std::erase_if(g_Active, [&](WebSocketClient* client) {
        if (client->m_Module != module)
            return false;
        discarded.push_back(client);
        return true;
        });
    for (auto* client : discarded)
    {
        client->ReleaseCallbacks();
        if (client->m_Connection)
        {
            client->m_Connection->Abort();
            g_Retired.push_back(std::move(client->m_Connection));
        }
        client->m_State = State::Closed;
        client->m_ReconnectScheduled = false;
        client->Release();
    }
}

void WebSocketClient::Shutdown()
{
    // no script calls here, only stop and join the threads
    for (auto* client : g_Active)
    {
        client->m_State = State::Closed;
        client->m_Connection.reset();
    }
    g_Active.clear();
    g_Retired.clear();
}

void WebSocketClient::RegisterAngelScript(CASDocumentation* pASDoc, asIScriptEngine* engine)
{
    int r = 0;
    r = RegisterObject<WebSocketClient>("WebSocketClient", engine, asOBJ_REF | asOBJ_GC); assert(r >= 0);

    ASEXT_RegisterFuncDef(pASDoc, "callback for WebSocketClient.OnOpen", "void WebSocketCallback(WebSocketClient@ ws)");
    ASEXT_RegisterFuncDef(pASDoc, "callback for WebSocketClient.OnMessage", "void WebSocketMessageCallback(WebSocketClient@ ws, const string&in message)");
    ASEXT_RegisterFuncDef(pASDoc, "callback for WebSocketClient.OnMessage(event)", "void WebSocketEventCallback(WebSocketClient@ ws, JValue@ data)");
    ASEXT_RegisterFuncDef(pASDoc, "callback for WebSocketClient.OnClose", "void WebSocketCloseCallback(WebSocketClient@ ws, int code, const string&in reason)");
    ASEXT_RegisterFuncDef(pASDoc, "callback for WebSocketClient.OnError", "void WebSocketErrorCallback(WebSocketClient@ ws, const string&in error)");

    r = engine->RegisterObjectBehaviour("WebSocketClient", asBEHAVE_FACTORY, "WebSocketClient@ WebSocketClient()", asFUNCTION(WebSocketClient::Factory), asCALL_CDECL); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("WebSocketClient", asBEHAVE_FACTORY, "WebSocketClient@ WebSocketClient(const string&in url)", asFUNCTION(WebSocketClient::FactoryUrl), asCALL_CDECL); assert(r >= 0);

    r = engine->RegisterObjectProperty("WebSocketClient", "string Url", asOFFSET(WebSocketClient, Url)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "string EventKey", asOFFSET(WebSocketClient, EventKey)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "string DataKey", asOFFSET(WebSocketClient, DataKey)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "any@ UserData", asOFFSET(WebSocketClient, UserData)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "uint ConnectionTimeoutMs", asOFFSET(WebSocketClient, ConnectionTimeoutMs)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "uint PingIntervalMs", asOFFSET(WebSocketClient, PingIntervalMs)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "uint MaxMessageSize", asOFFSET(WebSocketClient, MaxMessageSize)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "bool VerifySsl", asOFFSET(WebSocketClient, VerifySsl)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "bool AutoReconnect", asOFFSET(WebSocketClient, AutoReconnect)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "uint AutoReconnectTimeout", asOFFSET(WebSocketClient, AutoReconnectTimeout)); assert(r >= 0);
    r = engine->RegisterObjectProperty("WebSocketClient", "uint AutoReconnectCount", asOFFSET(WebSocketClient, AutoReconnectCount)); assert(r >= 0);

    r = engine->RegisterObjectMethod("WebSocketClient", "bool Connect()", asMETHOD(WebSocketClient, Connect), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "void Close(int code = 1000, const string&in reason = \"\")", asMETHOD(WebSocketClient, Close), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "bool Send(const string&in message)", asMETHOD(WebSocketClient, Send), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "bool AddJsonMessage(?&in obj)", asMETHOD(WebSocketClient, AddJsonMessage), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "bool Emit(const string&in event, ?&in data)", asMETHOD(WebSocketClient, Emit), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "WebSocketClient@ AddHeader(const string&in key, const string&in value)", asMETHOD(WebSocketClient, AddHeader), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "WebSocketClient@ AddQueryParam(const string&in key, const string&in value)", asMETHOD(WebSocketClient, AddQueryParam), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "void ClearHeaders()", asMETHOD(WebSocketClient, ClearHeaders), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "void ClearQueryParams()", asMETHOD(WebSocketClient, ClearQueryParams), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "bool IsConnected()", asMETHOD(WebSocketClient, IsConnected), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "bool IsConnecting()", asMETHOD(WebSocketClient, IsConnecting), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "void OnOpen(WebSocketCallback@ callback)", asMETHOD(WebSocketClient, OnOpen), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "void OnMessage(WebSocketMessageCallback@ callback)", asMETHOD(WebSocketClient, OnMessage), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "void OnMessage(const string&in event, WebSocketEventCallback@ callback)", asMETHOD(WebSocketClient, OnEvent), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "void OnClose(WebSocketCloseCallback@ callback)", asMETHOD(WebSocketClient, OnClose), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "void OnError(WebSocketErrorCallback@ callback)", asMETHOD(WebSocketClient, OnError), asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("WebSocketClient", "void Off(const string&in event)", asMETHOD(WebSocketClient, Off), asCALL_THISCALL); assert(r >= 0);
}
