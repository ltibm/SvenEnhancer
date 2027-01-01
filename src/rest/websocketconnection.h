#pragma once
// WebSocket (RFC 6455) transport. Has no AngelScript / HLSDK dependency.
// libcurl is only used for TCP + TLS (CURLOPT_CONNECT_ONLY), so it works even
// if the loaded libcurl was built without WebSocket support.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include "netthread.h"

struct WsOptions
{
    std::string CurlUrl;      // http(s)://host:port/ , see ParseUrl
    std::string Host;         // Host header
    std::string Target;       // path + query
    std::vector<std::pair<std::string, std::string>> Headers;
    long ConnectTimeoutMs = 5000;
    long PingIntervalMs = 30000; // 0 disables
    size_t MaxMessageBytes = 1024 * 1024;
    bool VerifySsl = true;
};

struct WsEvent
{
    enum class Type { Open, Message, Error, Close };
    Type Kind = Type::Error;
    std::string Data; // message, error text or close reason
    int Code = 0;     // close code
};

// One connection attempt, driven step by step by the network thread. Every
// public method is non-blocking.
class WsConnection : public NetTask
{
public:
    static constexpr size_t MaxQueuedMessages = 1024;

    static std::shared_ptr<WsConnection> Create(WsOptions options, std::deque<std::string> outgoing);
    WsConnection(WsOptions options, std::deque<std::string> outgoing);
    WsConnection(const WsConnection&) = delete;
    WsConnection& operator=(const WsConnection&) = delete;

    bool Send(std::string message);             // false if closing or the queue is full
    void Close(int code, std::string reason);   // graceful close
    void Abort();                               // drop as soon as possible
    bool Poll(WsEvent& out);                    // Close is always the last event
    bool Finished() const { return m_Finished; }

    static bool ParseUrl(const std::string& url, std::string& curlUrl, std::string& host, std::string& target);

private:
    using Clock = std::chrono::steady_clock;
    enum class Stage { Connecting, Handshake, Open };

    // network thread
    bool Start(CURLM* multi) override;
    void Done(CURLM* multi, CURLcode code) override;
    bool Tick(CURLM* multi) override;
    void Cancel(CURLM* multi) override;

    void Step();
    void StepHandshake();
    void StepOpen();
    bool Receive(size_t& received);             // false when the connection is lost
    bool Flush();                               // false when the connection is lost
    bool ReadHandshake();                       // true once the upgrade is accepted
    void QueueHandshake();
    void QueueFrame(uint8_t opcode, const std::string& payload);
    void QueueClose(int code, const std::string& reason);
    void ProcessFrames();
    void Finish(CURLM* multi);
    void Push(WsEvent::Type type, std::string data = {}, int code = 0);
    void Fail(const std::string& error, int code = 1006);

    WsOptions m_Options;

    std::mutex m_Mutex; // guards the four members below
    std::deque<std::string> m_Outgoing;
    std::deque<WsEvent> m_Events;
    int m_RequestedCode = 1000;
    std::string m_RequestedReason;

    std::atomic<bool> m_CloseRequested{ false };
    std::atomic<bool> m_Abort{ false };
    std::atomic<bool> m_Finished{ false };

    // network thread only
    CURL* m_Curl = nullptr;
    bool m_Added = false;
    Stage m_Stage = Stage::Connecting;
    bool m_Ending = false;                      // only the last bytes remain
    std::deque<std::string> m_Tx;               // waiting for the socket
    size_t m_TxOffset = 0;                      // sent part of m_Tx.front()
    std::string m_Rx;
    std::string m_Key;
    std::string m_Fragment;
    bool m_InFragment = false;
    bool m_CloseSent = false;
    int m_CloseCode = 1006;
    std::string m_CloseReason;
    Clock::time_point m_Deadline{};             // handshake, close or ending
    Clock::time_point m_LastSent{};
    Clock::time_point m_LastReceive{};
    Clock::time_point m_LastPing{};
};
