//WebSocket test plugin, uses a public echo server: everything sent comes back.
//Do not send real tokens, passwords or player data to it.
//Chat: "!mesaj some text" sends the text, "!wsclose" closes, "!wsopen" connects again.
WebSocketClient@ g_Socket;

void PluginInit()
{
	g_Module.ScriptInfo.SetAuthor( "Test" );
	g_Module.ScriptInfo.SetContactInfo( "test" );
	g_Hooks.RegisterHook(Hooks::Player::ClientSay, @ClientSay);

	@g_Socket = WebSocketClient("wss://echo.websocket.org/");

	g_Socket.OnOpen(function(ws) {
		Print("connected");
		ws.Send("plain text");
		ws.AddJsonMessage(dictionary = {{"user", "admin"}});
		//comes back from the echo server and triggers OnMessage("f", ...)
		ws.Emit("f", dictionary = {{"name", "gordon"}, {"score", 10}});
	});

	//Every message, including the greeting the server sends by itself
	g_Socket.OnMessage(function(ws, message) {
		Print("message: " + message);
		//show it in the game chat too, chat lines are short
		g_PlayerFuncs.ClientPrintAll(HUD_PRINTTALK, "[WS] " + message.SubString(0, 100) + "\n");
	});

	//Only messages like {"event":"f","data":{...}}
	g_Socket.OnMessage("f", function(ws, data) {
		Print("event f -> name: " + data.Path("/name").GetString() + ", score: " + data.Path("/score").GetInt());
	});

	g_Socket.OnError(function(ws, error) {
		Print("error: " + error);
	});

	g_Socket.OnClose(function(ws, code, reason) {
		Print("closed: " + code + " " + reason);
	});

	//reconnect unless the script itself calls Close()
	g_Socket.AutoReconnect = true;
	g_Socket.AutoReconnectTimeout = 5000; //ms
	g_Socket.AutoReconnectCount = 0;      //0 = unlimited

	Connect();
}

void Connect()
{
	//false if it is already connecting or connected
	if (g_Socket.Connect())
		Print("connecting...");
}

void Print(const string&in text)
{
	g_EngineFuncs.ServerPrint("[WS] " + text + "\n");
}

HookReturnCode ClientSay(SayParameters@ pParams)
{
	const CCommand@ args = pParams.GetArguments();
	if (args.ArgC() == 0)
		return HOOK_CONTINUE;

	if (args[0] == "!wsopen")
		Connect();
	else if (args[0] == "!wsclose")
		g_Socket.Close(1000, "closed from chat");
	else if (args[0] == "!mesaj" && args.ArgC() > 1)
	{
		string text = args[1];
		for (int i = 2; i < args.ArgC(); i++)
			text += " " + args[i];
		if (!g_Socket.Send(text))
			Print("could not send");
	}
	return HOOK_CONTINUE;
}
