# SvenEnhancer WebSocket Support
`WebSocketClient` is a two-way, fully asynchronous WebSocket client (`ws://` and `wss://`).
Network I/O of all WebSocket and REST transfers runs on one shared background thread, so they do
not wait for each other; callbacks are invoked on the game thread. Only the synchronous
`RestClient.Execute()` makes the game wait for its answer.

# WebSocketClient Features
```angelscript
  //Callbacks
  void WebSocketCallback(WebSocketClient@ ws);
  void WebSocketMessageCallback(WebSocketClient@ ws, const string&in message);
  void WebSocketEventCallback(WebSocketClient@ ws, JValue@ data);
  void WebSocketCloseCallback(WebSocketClient@ ws, int code, const string&in reason);
  void WebSocketErrorCallback(WebSocketClient@ ws, const string&in error);

  WebSocketClient@ WebSocketClient();
  WebSocketClient@ WebSocketClient(const string&in url);

  string Url;                 //ws://host[:port]/path or wss://...
  uint ConnectionTimeoutMs;   //Default 5000
  uint PingIntervalMs;        //Default 30000, 0 disables
  uint MaxMessageSize;        //Default 1048576 (incoming)
  bool VerifySsl;             //Default true
  string EventKey;            //Default "event"
  string DataKey;             //Default "data"
  any@ UserData;
  bool AutoReconnect;         //Default false
  uint AutoReconnectTimeout;  //Default 5000, ms to wait before each attempt (at least 1000)
  uint AutoReconnectCount;    //Default 0 (unlimited), max attempts in a row

  bool Connect();                                        //Returns false if already in use or the URL is invalid
  void Close(int code = 1000, const string&in reason = "");
  bool IsConnected();
  bool IsConnecting();

  bool Send(const string&in message);                    //Plain text
  bool AddJsonMessage(?&in obj);                         //Object to JSON, like RestRequest.AddJsonBody
  bool Emit(const string&in event, ?&in data);           //Sends {"event": event, "data": data}

  void OnOpen(WebSocketCallback@ callback);
  void OnMessage(WebSocketMessageCallback@ callback);                      //Every message, as text
  void OnMessage(const string&in event, WebSocketEventCallback@ callback); //Only that event, as JValue
  void Off(const string&in event);
  void OnClose(WebSocketCloseCallback@ callback);
  void OnError(WebSocketErrorCallback@ callback);

  WebSocketClient@ AddHeader(const string&in key, const string&in value);
  WebSocketClient@ AddQueryParam(const string&in key, const string&in value);
  void ClearHeaders();
  void ClearQueryParams();
```

# Notes
- Messages sent before the connection is open are queued (up to 1024) and sent once it opens.
- `OnMessage("f", ...)` matches JSON messages such as `{"event":"f","data":{...}}`.
  If there is no `data` member, the callback receives the whole object.
- `OnClose` is always called once for every `Connect()`, also after a failure (code 1006).
- With `AutoReconnect = true` the client reconnects after every close except the script's own
  `Close()`, including a close started by the server. `Close()` also cancels a waiting attempt.
- The attempt counter goes back to zero once a connection opens, and on a manual `Connect()`.
- `OnClose` and `OnError` also run for every failed attempt. Messages sent while waiting are
  queued and sent after the connection opens.
- A connected client stays alive even if the script drops its handle. It is closed when
  the plugin or map script that created it is unloaded.

# Sample
[Sample Plugin](SamplePlugin/test_websocket.as)
