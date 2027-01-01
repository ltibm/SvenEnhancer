#include "curlfn.h"
#include "websocketconnection.h"
#include "base64.h"
#include <sha1.h>
#include <cctype>
#include <random>

namespace
{
    constexpr uint8_t OpContinuation = 0x0;
    constexpr uint8_t OpText = 0x1;
    constexpr uint8_t OpBinary = 0x2;
    constexpr uint8_t OpClose = 0x8;
    constexpr uint8_t OpPing = 0x9;
    constexpr uint8_t OpPong = 0xA;

    constexpr auto SendTimeout = std::chrono::seconds(10);
    constexpr auto CloseTimeout = std::chrono::seconds(2);
    constexpr size_t MaxPendingFrames = 16;
    constexpr int MaxReadsPerStep = 8; // a busy connection must not starve the others
    constexpr size_t EventBacklog = 1024;

    uint8_t RandomByte()
    {
        thread_local std::mt19937 generator{ std::random_device{}() };
        return static_cast<uint8_t>(generator() & 0xFF);
    }

    std::string Lower(std::string s)
    {
        for (char& c : s)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    std::string Strip(const std::string& s)
    {
        const size_t start = s.find_first_not_of(" \t\r\n");
        if (start == std::string::npos)
            return {};
        return s.substr(start, s.find_last_not_of(" \t\r\n") - start + 1);
    }

    std::string AcceptKey(const std::string& key)
    {
        const std::string input = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
        SHA1 sha1;
        sha1.add(input.data(), input.size());
        unsigned char digest[SHA1::HashBytes];
        sha1.getHash(digest);
        return base64_encode(std::string(reinterpret_cast<char*>(digest), SHA1::HashBytes));
    }
}

std::shared_ptr<WsConnection> WsConnection::Create(WsOptions options, std::deque<std::string> outgoing)
{
    auto connection = std::make_shared<WsConnection>(std::move(options), std::move(outgoing));
    NetThread::Submit(connection);
    return connection;
}

WsConnection::WsConnection(WsOptions options, std::deque<std::string> outgoing)
    : m_Options(std::move(options)), m_Outgoing(std::move(outgoing))
{
}

bool WsConnection::Send(std::string message)
{
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (m_Finished || m_CloseRequested || m_Outgoing.size() >= MaxQueuedMessages)
            return false;
        m_Outgoing.push_back(std::move(message));
    }
    NetThread::Wake();
    return true;
}

void WsConnection::Close(int code, std::string reason)
{
    // 1005, 1006 and 1015 are reserved and must never be sent.
    if (code < 1000 || code > 4999 || code == 1005 || code == 1006 || code == 1015)
        code = 1000;
    if (reason.size() > 123)
        reason.resize(123);
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (m_CloseRequested)
            return;
        m_RequestedCode = code;
        m_RequestedReason = std::move(reason);
        m_CloseRequested = true;
    }
    NetThread::Wake();
}

void WsConnection::Abort()
{
    m_Abort = true;
    NetThread::Wake();
}

bool WsConnection::Poll(WsEvent& out)
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (m_Events.empty())
        return false;
    out = std::move(m_Events.front());
    m_Events.pop_front();
    return true;
}

bool WsConnection::ParseUrl(const std::string& url, std::string& curlUrl, std::string& host, std::string& target)
{
    for (unsigned char c : url)
        if (c <= ' ' || c == 0x7F)
            return false;

    const std::string clean = url.substr(0, url.find('#'));
    const std::string lower = Lower(clean.substr(0, 6));
    std::string scheme;
    size_t start = 0;
    if (lower.rfind("ws://", 0) == 0) { scheme = "http://"; start = 5; }
    else if (lower.rfind("wss://", 0) == 0) { scheme = "https://"; start = 6; }
    else return false;

    const std::string rest = clean.substr(start);
    const size_t split = rest.find_first_of("/?");
    const std::string authority = rest.substr(0, split);
    if (authority.empty() || authority.find('@') != std::string::npos)
        return false;

    target = split == std::string::npos ? "/" : rest.substr(split);
    if (target[0] == '?')
        target.insert(0, "/");
    host = authority;
    curlUrl = scheme + authority + "/";
    return true;
}

void WsConnection::Push(WsEvent::Type type, std::string data, int code)
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    m_Events.push_back({ type, std::move(data), code });
}

void WsConnection::Fail(const std::string& error, int code)
{
    m_CloseCode = code;
    m_CloseReason = error;
    if (!m_Abort && !m_CloseRequested)
        Push(WsEvent::Type::Error, error);
}

bool WsConnection::Start(CURLM* multi)
{
    m_Curl = CurlFn._curl_easy_init ? CurlFn._curl_easy_init() : nullptr;
    if (m_Curl)
    {
        CurlFn._curl_easy_setopt(m_Curl, CURLOPT_URL, m_Options.CurlUrl.c_str());
        CurlFn._curl_easy_setopt(m_Curl, CURLOPT_CONNECT_ONLY, 1L);
        CurlFn._curl_easy_setopt(m_Curl, CURLOPT_HTTP_VERSION, static_cast<long>(CURL_HTTP_VERSION_1_1));
        CurlFn._curl_easy_setopt(m_Curl, CURLOPT_CONNECTTIMEOUT_MS, m_Options.ConnectTimeoutMs);
        CurlFn._curl_easy_setopt(m_Curl, CURLOPT_NOSIGNAL, 1L);
        CurlFn._curl_easy_setopt(m_Curl, CURLOPT_PRIVATE, static_cast<NetTask*>(this));
        if (!m_Options.VerifySsl)
        {
            CurlFn._curl_easy_setopt(m_Curl, CURLOPT_SSL_VERIFYPEER, 0L);
            CurlFn._curl_easy_setopt(m_Curl, CURLOPT_SSL_VERIFYHOST, 0L);
        }
        m_Added = CurlFn._curl_multi_add_handle(multi, m_Curl) == CURLM_OK;
    }
    if (m_Added)
        return true;
    Fail("libcurl is not available");
    Finish(multi);
    return false;
}

// TCP and TLS are up (or failed). The handle stays in the multi handle, which
// curl requires for as long as a connect-only connection is used.
void WsConnection::Done(CURLM* multi, CURLcode code)
{
    if (m_Finished || m_Stage != Stage::Connecting)
        return;
    if (code != CURLE_OK)
    {
        Fail(std::string("connect failed: ") + CurlFn._curl_easy_strerror(code));
        Finish(multi);
        return;
    }
    m_Stage = Stage::Handshake;
    m_Deadline = Clock::now() + std::chrono::milliseconds(m_Options.ConnectTimeoutMs);
    m_LastSent = Clock::now();
    QueueHandshake();
}

bool WsConnection::Tick(CURLM* multi)
{
    if (m_Finished)
        return false;
    try
    {
        if (m_Abort)
        {
            if (m_Stage == Stage::Open && !m_CloseSent)
            {
                QueueClose(1001, "going away");
                Flush();
            }
            m_Ending = false;
            Finish(multi);
            return false;
        }
        Step();
    }
    catch (const std::exception& e)
    {
        Fail(e.what());
        m_Ending = true;
        m_Tx.clear();
    }
    // the last bytes (close reply) get a moment to leave
    if (m_Ending && (m_Tx.empty() || Clock::now() > m_Deadline))
    {
        Finish(multi);
        return false;
    }
    return true;
}

void WsConnection::Cancel(CURLM* multi)
{
    if (!m_Finished)
        Finish(multi);
}

void WsConnection::Step()
{
    // closed by the script before the connection was open
    if (m_Stage != Stage::Open && m_CloseRequested)
    {
        m_Ending = true;
        m_Tx.clear();
        return;
    }
    if (m_Stage == Stage::Connecting)
        return; // curl enforces the connect timeout

    if (!Flush())
    {
        if (!m_CloseSent)
            Fail("send failed");
        m_Ending = true;
        m_Tx.clear();
        return;
    }
    if (m_Ending)
        return;
    if (m_Stage == Stage::Handshake)
        StepHandshake();
    else
        StepOpen();
}

void WsConnection::StepHandshake()
{
    size_t received = 0;
    const bool alive = Receive(received);
    if (m_Rx.find("\r\n\r\n") == std::string::npos)
    {
        if (!alive)
            Fail("connection closed during handshake");
        else if (m_Rx.size() > 16 * 1024)
            Fail("handshake response too large");
        else if (Clock::now() > m_Deadline)
            Fail("handshake timeout");
        else
            return;
        m_Ending = true;
        m_Tx.clear();
        return;
    }
    if (!ReadHandshake())
    {
        m_Ending = true;
        m_Tx.clear();
        return;
    }
    m_Stage = Stage::Open;
    m_LastSent = m_LastReceive = m_LastPing = Clock::now();
    Push(WsEvent::Type::Open);
    // the handshake response may already carry frames
    ProcessFrames();
}

void WsConnection::StepOpen()
{
    bool backlogged = false;
    while (true)
    {
        std::string message;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            backlogged = m_Events.size() >= EventBacklog;
            if (m_CloseSent || m_Outgoing.empty() || m_Tx.size() >= MaxPendingFrames)
                break;
            message = std::move(m_Outgoing.front());
            m_Outgoing.pop_front();
        }
        QueueFrame(OpText, message);
    }

    // queued messages are flushed before the close frame
    if (m_CloseRequested && !m_CloseSent)
    {
        int code = 0;
        std::string reason;
        bool drained = false;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            drained = m_Outgoing.empty();
            code = m_RequestedCode;
            reason = m_RequestedReason;
        }
        if (drained)
        {
            QueueClose(code, reason);
            m_CloseCode = code;
            m_CloseReason = reason;
            m_Deadline = Clock::now() + CloseTimeout;
        }
    }
    if (m_CloseSent && Clock::now() > m_Deadline)
    {
        m_Ending = true;
        return;
    }

    if (!backlogged || m_CloseSent)
    {
        size_t received = 0;
        const bool alive = Receive(received);
        if (received > 0)
        {
            m_LastReceive = Clock::now();
            ProcessFrames();
        }
        if (!alive && !m_Ending)
        {
            if (!m_CloseSent)
                Fail("connection lost");
            m_Ending = true;
            m_Tx.clear();
        }
    }
    else
    {
        m_LastReceive = Clock::now(); // not reading on purpose, do not time out
    }
    if (m_Ending)
        return;

    if (m_Options.PingIntervalMs > 0 && !m_CloseSent)
    {
        const auto interval = std::chrono::milliseconds(m_Options.PingIntervalMs);
        const auto now = Clock::now();
        if (now - m_LastReceive > interval * 2)
        {
            Fail("ping timeout");
            m_Ending = true;
            m_Tx.clear();
            return;
        }
        if (now - m_LastPing >= interval)
        {
            m_LastPing = now;
            QueueFrame(OpPing, {});
        }
    }
    Flush(); // a failure shows up again in the next step
}

bool WsConnection::Receive(size_t& received)
{
    char chunk[8192];
    for (int i = 0; i < MaxReadsPerStep; i++)
    {
        size_t length = 0;
        const CURLcode code = CurlFn._curl_easy_recv(m_Curl, chunk, sizeof(chunk), &length);
        if (code == CURLE_AGAIN)
            break;
        if (code != CURLE_OK || length == 0)
            return false;
        m_Rx.append(chunk, length);
        received += length;
    }
    return true;
}

bool WsConnection::Flush()
{
    while (!m_Tx.empty())
    {
        const std::string& front = m_Tx.front();
        size_t sent = 0;
        const CURLcode code = CurlFn._curl_easy_send(m_Curl, front.data() + m_TxOffset, front.size() - m_TxOffset, &sent);
        if (code != CURLE_OK && code != CURLE_AGAIN)
            return false;
        if (sent == 0)
            return Clock::now() - m_LastSent <= SendTimeout;
        m_LastSent = Clock::now();
        m_TxOffset += sent;
        if (m_TxOffset >= front.size())
        {
            m_Tx.pop_front();
            m_TxOffset = 0;
        }
    }
    m_LastSent = Clock::now(); // nothing is waiting
    return true;
}

void WsConnection::Finish(CURLM* multi)
{
    if (m_Curl)
    {
        if (m_Added)
            CurlFn._curl_multi_remove_handle(multi, m_Curl);
        CurlFn._curl_easy_cleanup(m_Curl);
        m_Curl = nullptr;
    }
    // closed by the script before the connection was open
    if (m_CloseRequested && !m_CloseSent && m_CloseCode == 1006)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_CloseCode = m_RequestedCode;
        m_CloseReason = m_RequestedReason;
    }
    Push(WsEvent::Type::Close, m_CloseReason, m_CloseCode);
    m_Finished = true;
}

void WsConnection::QueueHandshake()
{
    std::string nonce(16, '\0');
    for (char& c : nonce)
        c = static_cast<char>(RandomByte());
    m_Key = base64_encode(nonce);

    bool hasHost = false;
    std::string extra;
    for (const auto& [name, value] : m_Options.Headers)
    {
        const std::string lower = Lower(name);
        if (lower == "upgrade" || lower == "connection" || lower == "sec-websocket-key" ||
            lower == "sec-websocket-version" || lower == "sec-websocket-extensions" || lower == "content-length")
            continue;
        if (name.find_first_of("\r\n:") != std::string::npos || value.find_first_of("\r\n") != std::string::npos)
            continue; // header injection
        hasHost = hasHost || lower == "host";
        extra += name + ": " + value + "\r\n";
    }
    std::string request = "GET " + m_Options.Target + " HTTP/1.1\r\n";
    if (!hasHost)
        request += "Host: " + m_Options.Host + "\r\n";
    request += "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + m_Key + "\r\n";
    request += extra + "\r\n";
    m_Tx.push_back(std::move(request));
}

bool WsConnection::ReadHandshake()
{
    const size_t end = m_Rx.find("\r\n\r\n");
    const std::string response = m_Rx.substr(0, end + 2);
    m_Rx.erase(0, end + 4);

    const std::string status = response.substr(0, response.find("\r\n"));
    if (status.rfind("HTTP/1.1 101", 0) != 0)
    {
        Fail("handshake rejected: " + status);
        return false;
    }

    std::string accept;
    for (size_t line = response.find("\r\n") + 2; line < response.size();)
    {
        const size_t next = response.find("\r\n", line);
        const std::string header = response.substr(line, next - line);
        const size_t colon = header.find(':');
        if (colon != std::string::npos && Lower(header.substr(0, colon)) == "sec-websocket-accept")
            accept = Strip(header.substr(colon + 1));
        line = next + 2;
    }
    if (accept != AcceptKey(m_Key))
    {
        Fail("handshake rejected: bad Sec-WebSocket-Accept");
        return false;
    }
    return true;
}

void WsConnection::QueueFrame(uint8_t opcode, const std::string& payload)
{
    std::string frame;
    frame.reserve(payload.size() + 14);
    frame.push_back(static_cast<char>(0x80 | opcode));

    const uint64_t size = payload.size();
    if (size < 126)
    {
        frame.push_back(static_cast<char>(0x80 | size));
    }
    else if (size <= 0xFFFF)
    {
        frame.push_back(static_cast<char>(0x80 | 126));
        frame.push_back(static_cast<char>(size >> 8));
        frame.push_back(static_cast<char>(size & 0xFF));
    }
    else
    {
        frame.push_back(static_cast<char>(0x80 | 127));
        for (int shift = 56; shift >= 0; shift -= 8)
            frame.push_back(static_cast<char>((size >> shift) & 0xFF));
    }

    uint8_t mask[4];
    for (uint8_t& m : mask)
    {
        m = RandomByte();
        frame.push_back(static_cast<char>(m));
    }
    for (size_t i = 0; i < payload.size(); i++)
        frame.push_back(static_cast<char>(payload[i] ^ mask[i % 4]));

    m_Tx.push_back(std::move(frame));
}

void WsConnection::QueueClose(int code, const std::string& reason)
{
    std::string payload;
    if (code != 1005)
    {
        payload.push_back(static_cast<char>((code >> 8) & 0xFF));
        payload.push_back(static_cast<char>(code & 0xFF));
        payload += reason;
    }
    QueueFrame(OpClose, payload);
    m_CloseSent = true;
}

void WsConnection::ProcessFrames()
{
    // the session is over: send what is queued, then drop the connection
    auto end = [&]
        {
            m_Ending = true;
            m_Deadline = Clock::now() + CloseTimeout;
        };
    auto abortWith = [&](int code, const char* error)
        {
            if (!m_CloseSent)
                QueueClose(code, "");
            Fail(error, code);
            end();
        };

    size_t offset = 0;
    while (m_Rx.size() - offset >= 2)
    {
        const auto* bytes = reinterpret_cast<const uint8_t*>(m_Rx.data()) + offset;
        const size_t available = m_Rx.size() - offset;
        const bool fin = (bytes[0] & 0x80) != 0;
        const uint8_t opcode = bytes[0] & 0x0F;
        uint64_t length = bytes[1] & 0x7F;
        size_t header = 2;

        if ((bytes[0] & 0x70) != 0 || (bytes[1] & 0x80) != 0)
            return abortWith(1002, "protocol error");

        if (length == 126)
        {
            if (available < 4) break;
            length = (static_cast<uint64_t>(bytes[2]) << 8) | bytes[3];
            header = 4;
        }
        else if (length == 127)
        {
            if (available < 10) break;
            length = 0;
            for (int i = 0; i < 8; i++)
                length = (length << 8) | bytes[2 + i];
            header = 10;
        }

        const bool control = opcode >= 0x8;
        if (control && (!fin || length > 125))
            return abortWith(1002, "protocol error");
        if (!control && (length > m_Options.MaxMessageBytes || m_Fragment.size() + length > m_Options.MaxMessageBytes))
            return abortWith(1009, "message too big");
        if (available - header < length)
            break;

        std::string payload = m_Rx.substr(offset + header, static_cast<size_t>(length));
        offset += header + static_cast<size_t>(length);

        switch (opcode)
        {
        case OpText:
        case OpBinary:
            if (m_InFragment)
                return abortWith(1002, "protocol error");
            if (fin)
                Push(WsEvent::Type::Message, std::move(payload));
            else
            {
                m_Fragment = std::move(payload);
                m_InFragment = true;
            }
            break;
        case OpContinuation:
            if (!m_InFragment)
                return abortWith(1002, "protocol error");
            m_Fragment += payload;
            if (fin)
            {
                Push(WsEvent::Type::Message, std::move(m_Fragment));
                m_Fragment.clear();
                m_InFragment = false;
            }
            break;
        case OpPing:
            if (!m_CloseSent)
                QueueFrame(OpPong, payload);
            break;
        case OpPong:
            break;
        case OpClose:
        {
            int code = 1005;
            std::string reason;
            if (payload.size() >= 2)
            {
                code = (static_cast<uint8_t>(payload[0]) << 8) | static_cast<uint8_t>(payload[1]);
                reason = payload.substr(2);
            }
            m_CloseCode = code;
            m_CloseReason = reason;
            if (!m_CloseSent)
                QueueClose(code, "");
            end();
            return;
        }
        default:
            return abortWith(1002, "protocol error");
        }
    }
    m_Rx.erase(0, offset);
}
