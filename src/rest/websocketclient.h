#pragma once
#include <svenenhancer.h>
#include <map>
#include <memory>
#include "websocketconnection.h"

// AngelScript side of the WebSocket support. Everything here runs on the game
// thread; callbacks are dispatched from Frame().
class WebSocketClient : public CASBaseGCObject
{
public:
    enum class State { Closed, Connecting, Open, Closing };

    static void RegisterAngelScript(CASDocumentation* pASDoc, asIScriptEngine* engine);
    static void Frame();
    static void OnModuleDiscard(asIScriptModule* module);
    static void Shutdown();
    static WebSocketClient* Factory();
    static WebSocketClient* FactoryUrl(const CString& url);

    WebSocketClient();
    ~WebSocketClient();

    bool Connect();
    void Close(int code, const CString& reason);
    bool Send(const CString& message);
    bool AddJsonMessage(void* obj, int typeId);
    bool Emit(const CString& event, void* obj, int typeId);

    WebSocketClient* AddHeader(const CString& key, const CString& value);
    WebSocketClient* AddQueryParam(const CString& key, const CString& value);
    void ClearHeaders() { m_Headers.Clear(); }
    void ClearQueryParams() { m_QueryParams.clear(); }

    bool IsConnected() const { return m_State == State::Open; }
    bool IsConnecting() const { return m_State == State::Connecting; }

    void OnOpen(asIScriptFunction* callback) { SetCallback(m_OnOpen, callback); }
    void OnMessage(asIScriptFunction* callback) { SetCallback(m_OnMessage, callback); }
    void OnEvent(const CString& event, asIScriptFunction* callback);
    void OnClose(asIScriptFunction* callback) { SetCallback(m_OnClose, callback); }
    void OnError(asIScriptFunction* callback) { SetCallback(m_OnError, callback); }
    void Off(const CString& event);

    // script properties
    CString Url{};
    CString EventKey{};
    CString DataKey{};
    void* UserData = nullptr; // any@
    unsigned int ConnectionTimeoutMs = 5000;
    unsigned int PingIntervalMs = 30000;
    unsigned int MaxMessageSize = 1024 * 1024;
    bool VerifySsl = true;
    bool AutoReconnect = false;                  // every close except Close() reconnects
    unsigned int AutoReconnectTimeout = 5000;    // ms to wait before each attempt
    unsigned int AutoReconnectCount = 0;         // max attempts in a row, 0 = unlimited

private:
    bool Open();
    void ReconnectIfDue();
    static void SetCallback(SEFunction*& slot, asIScriptFunction* callback);
    bool Queue(std::string message);
    void DispatchPending();
    void DispatchMessage(const std::string& message);
    void ReleaseCallbacks();

    State m_State = State::Closed;
    bool m_ClosedByUser = false;
    bool m_ReconnectScheduled = false;
    unsigned int m_ReconnectAttempts = 0;        // reset when a connection opens
    std::chrono::steady_clock::time_point m_ReconnectAt{};
    std::shared_ptr<WsConnection> m_Connection;
    std::deque<std::string> m_Pending; // sent once connected
    StringCollection m_Headers;
    std::vector<std::pair<std::string, std::string>> m_QueryParams;

    SEFunction* m_OnOpen = nullptr;
    SEFunction* m_OnMessage = nullptr;
    SEFunction* m_OnClose = nullptr;
    SEFunction* m_OnError = nullptr;
    std::map<std::string, SEFunction*> m_OnEvents;

    asIScriptModule* m_Module = nullptr; // plugin / map script that created it
};
