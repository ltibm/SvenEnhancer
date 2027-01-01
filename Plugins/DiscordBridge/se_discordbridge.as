//Discord bridge: connects to Plugins/DiscordBridge/bridge over WebSocket.
//WARNING: needs SvenEnhancer 1.27 or later (SE.GetRawSayText).
//Settings: scripts/plugins/store/discordbridge.json
const string CONFIG_FILE = "scripts/plugins/store/discordbridge.json";

WebSocketClient@ g_Socket;
string g_ServerName = "Sven Co-op";
//color of the "[Discord] name" heading, the team ids of the scoreboard colors
int g_NameColor = 19;
//players already announced, so a map change does not repeat every join
dictionary g_Known;

void PluginInit()
{
	g_Module.ScriptInfo.SetAuthor("SvenEnhancer");
	g_Module.ScriptInfo.SetContactInfo("https://github.com/ltibm/SvenEnhancer");

	JValue@ config = SE.JsonParseFromFile(CONFIG_FILE);
	if (config is null || config.GetString("url").IsEmpty() || config.GetString("token").IsEmpty())
	{
		Log("missing or invalid " + CONFIG_FILE);
		return;
	}
	if (!config.GetString("serverName").IsEmpty())
		g_ServerName = config.GetString("serverName");
	string color = config.GetString("nameColor").ToLowercase();
	if (color == "blue")
		g_NameColor = 16;
	else if (color == "red")
		g_NameColor = 17;
	else if (color == "yellow")
		g_NameColor = 18;

	g_Hooks.RegisterHook(Hooks::Player::ClientSay, @ClientSay);
	g_Hooks.RegisterHook(Hooks::Player::ClientPutInServer, @ClientPutInServer);
	g_Hooks.RegisterHook(Hooks::Player::ClientDisconnect, @ClientDisconnect);
	g_Hooks.RegisterHook(Hooks::Player::PlayerKilled, @PlayerKilled);

	@g_Socket = WebSocketClient(config.GetString("url"));
	g_Socket.AddHeader("Authorization", "Bearer " + config.GetString("token"));
	g_Socket.AutoReconnect = true;
	g_Socket.AutoReconnectTimeout = 5000;

	g_Socket.OnOpen(function(ws) {
		Log("connected");
		ws.Emit("hello", dictionary = {{"server", g_ServerName}, {"map", string(g_Engine.mapname)}});
	});
	g_Socket.OnMessage("say", function(ws, data) {
		SayFromDiscord(data.GetString("user"), data.GetString("message"));
	});
	g_Socket.OnMessage("cmd", @OnCommand);
	g_Socket.OnMessage("status", @OnStatus);
	g_Socket.OnMessage("info", @OnInfo);
	g_Socket.OnMessage("players", @OnPlayers);
	g_Socket.OnMessage("action", @OnAction);
	g_Socket.OnClose(function(ws, code, reason) {
		Log("closed: " + code + " " + reason);
	});

	g_Socket.Connect();
}

//The client colors a chat name only if it belongs to the sending player slot. So an empty
//slot gets the Discord name for the moment of this one message and is cleared again.
void SayFromDiscord(const string&in user, const string&in message)
{
	string name = "[Discord] " + user;
	name.Replace("\\", "");
	name.Replace("\"", "");
	if (name.Length() > 31)
		name = name.SubString(0, 31);

	//from the top, joining players take the lowest free slot
	int slot = g_Engine.maxClients;
	while (slot > 0)
	{
		CBasePlayer@ pPlayer = g_PlayerFuncs.FindPlayerByIndex(slot);
		if (pPlayer is null || !pPlayer.IsConnected())
			break;
		slot--;
	}
	if (slot == 0)
	{
		g_PlayerFuncs.ClientPrintAll(HUD_PRINTTALK, name + ": " + message + "\n");
		return;
	}

	SendUserInfo(slot, 1, "\\name\\" + name + "\\model\\gordon");
	SendTeam(slot, g_NameColor);

	NetworkMessage say(MSG_ALL, NetworkMessages::SayText);
	say.WriteByte(slot);
	say.WriteByte(2);
	say.WriteString(name + ": " + message + "\n");
	say.End();

	SendTeam(slot, 0);
	SendUserInfo(slot, 0, "");
}

//svc_updateuserinfo, as the engine sends it
void SendUserInfo(int slot, int userId, const string&in info)
{
	NetworkMessage msg(MSG_ALL, NetworkMessages::NetworkMessageType(13));
	msg.WriteByte(slot - 1);
	msg.WriteLong(userId);
	msg.WriteString(info);
	for (int i = 0; i < 16; i++)
		msg.WriteByte(0);
	msg.End();
}

void SendTeam(int slot, int team)
{
	NetworkMessage msg(MSG_ALL, NetworkMessages::ScoreInfo);
	msg.WriteByte(slot);
	msg.WriteFloat(0);
	msg.WriteLong(0);
	msg.WriteFloat(0);
	msg.WriteFloat(0);
	msg.WriteByte(team);
	msg.WriteByte(0);
	msg.WriteByte(0);
	msg.End();
}

void MapStart()
{
	Send("map", dictionary = {{"map", string(g_Engine.mapname)}});
}

void Log(const string&in text)
{
	g_EngineFuncs.ServerPrint("[Discord] " + text + "\n");
}

//events are dropped while offline instead of arriving late
void Send(const string&in event, dictionary@ data)
{
	if (g_Socket !is null && g_Socket.IsConnected())
		g_Socket.Emit(event, data);
}

//The bridge has already checked the Discord role of the sender
void OnCommand(WebSocketClient@ ws, JValue@ data)
{
	string command = data.GetString("command");
	command.Replace("\n", " ");
	command.Replace("\r", " ");
	Log("command from " + data.GetString("user"));
	g_EngineFuncs.ServerCommand(command + "\n");
	Reply(ws, data, Msg(data, "Komut sunucu konsoluna iletildi.", "Command sent to the server console."));
}

void OnStatus(WebSocketClient@ ws, JValue@ data)
{
	string list;
	int count = 0;
	for (int i = 1; i <= g_Engine.maxClients; i++)
	{
		CBasePlayer@ pPlayer = g_PlayerFuncs.FindPlayerByIndex(i);
		if (pPlayer is null || !pPlayer.IsConnected())
			continue;
		count++;
		list += "\n#" + g_EngineFuncs.GetPlayerUserId(pPlayer.edict()) + " " + string(pPlayer.pev.netname)
			+ " " + g_EngineFuncs.GetPlayerAuthId(pPlayer.edict());
	}
	Reply(ws, data, g_ServerName + " | " + string(g_Engine.mapname) + " | " + count + "/" + g_Engine.maxClients + list);
}

void Reply(WebSocketClient@ ws, JValue@ request, const string&in text, bool ok = true)
{
	ws.Emit("result", dictionary = {{"id", request.GetString("id")}, {"ok", ok}, {"text", text}});
}

//reply texts follow the language the bridge asks for
string Msg(JValue@ data, const string&in tr, const string&in en)
{
	return data.GetString("lang") == "en" ? en : tr;
}

//"players<TAB>max<TAB>map" for the bot status
void OnInfo(WebSocketClient@ ws, JValue@ data)
{
	Reply(ws, data, "" + CountPlayers() + "\t" + g_Engine.maxClients + "\t" + string(g_Engine.mapname));
}

//one "userid<TAB>steamid<TAB>alive<TAB>name" line per player
void OnPlayers(WebSocketClient@ ws, JValue@ data)
{
	string list;
	for (int i = 1; i <= g_Engine.maxClients; i++)
	{
		CBasePlayer@ pPlayer = g_PlayerFuncs.FindPlayerByIndex(i);
		if (pPlayer is null || !pPlayer.IsConnected())
			continue;
		string name = string(pPlayer.pev.netname);
		name.Replace("\t", " ");
		name.Replace("\n", " ");
		list += "" + g_EngineFuncs.GetPlayerUserId(pPlayer.edict()) + "\t" + g_EngineFuncs.GetPlayerAuthId(pPlayer.edict())
			+ "\t" + (pPlayer.IsAlive() ? "1" : "0") + "\t" + name + "\n";
	}
	Reply(ws, data, list);
}

CBasePlayer@ FindByUserId(int userId)
{
	for (int i = 1; i <= g_Engine.maxClients; i++)
	{
		CBasePlayer@ pPlayer = g_PlayerFuncs.FindPlayerByIndex(i);
		if (pPlayer !is null && pPlayer.IsConnected() && g_EngineFuncs.GetPlayerUserId(pPlayer.edict()) == userId)
			return pPlayer;
	}
	return null;
}

//map, kick, ban and kill. The bridge has already checked the Discord role.
void OnAction(WebSocketClient@ ws, JValue@ data)
{
	string action = data.GetString("action");
	Log(action + " from " + data.GetString("user"));

	if (action == "map")
	{
		string map = data.GetString("map");
		if (!g_EngineFuncs.IsMapValid(map))
		{
			Reply(ws, data, Msg(data, "Harita sunucuda yok: ", "Map is not on the server: ") + map, false);
			return;
		}
		g_EngineFuncs.ServerCommand("changelevel " + map + "\n");
		Reply(ws, data, Msg(data, "Harita değiştiriliyor: ", "Changing map: ") + map);
		return;
	}

	int userId = data.GetInt("userid");
	CBasePlayer@ pPlayer = FindByUserId(userId);
	if (pPlayer is null)
	{
		Reply(ws, data, Msg(data, "Oyuncu sunucuda değil.", "The player is not on the server."), false);
		return;
	}
	string name = string(pPlayer.pev.netname);

	if (action == "kill")
	{
		if (!pPlayer.IsAlive())
		{
			Reply(ws, data, name + Msg(data, " zaten ölü.", " is already dead."), false);
			return;
		}
		pPlayer.Killed(pPlayer.pev, GIB_NORMAL);
		Reply(ws, data, name + Msg(data, " öldürüldü.", " was killed."));
	}
	else if (action == "kick")
	{
		string reason = data.GetString("reason");
		reason.Replace(";", " ");
		reason.Replace("\"", " ");
		reason.Replace("\n", " ");
		g_EngineFuncs.ServerCommand("kick #" + userId + " \"" + reason + "\"\n");
		Reply(ws, data, Msg(data, name + " için kick komutu iletildi.", "Kick sent for " + name + "."));
	}
	else if (action == "ban")
	{
		int minutes = data.GetInt("minutes");
		g_EngineFuncs.ServerCommand("banid " + minutes + " #" + userId + " kick\n");
		//permanent bans are kept in banned.cfg
		if (minutes == 0)
			g_EngineFuncs.ServerCommand("writeid\n");
		string duration = minutes == 0 ? Msg(data, "kalıcı", "permanent") : "" + minutes + Msg(data, " dakika", " minutes");
		Reply(ws, data, Msg(data, name + " için ban komutu iletildi", "Ban sent for " + name) + " (" + duration + ").");
	}
	else
		Reply(ws, data, Msg(data, "Bilinmeyen işlem.", "Unknown action."), false);
}

int CountPlayers()
{
	int count = 0;
	for (int i = 1; i <= g_Engine.maxClients; i++)
	{
		CBasePlayer@ pPlayer = g_PlayerFuncs.FindPlayerByIndex(i);
		if (pPlayer !is null && pPlayer.IsConnected())
			count++;
	}
	return count;
}

HookReturnCode ClientSay(SayParameters@ pParams)
{
	CBasePlayer@ pPlayer = pParams.GetPlayer();
	const CCommand@ args = pParams.GetArguments();
	//team chat stays in the game
	if (pPlayer is null || args.ArgC() == 0 || pParams.GetSayType() != CLIENTSAY_SAY)
		return HOOK_CONTINUE;

	//SE.GetRawSayText: SvenEnhancer 1.27 and later.
	//the raw text first: the arguments can lose trailing non ASCII letters such as "ı"
	string text = SE.GetRawSayText();
	if (text.IsEmpty())
	{
		text = args[0];
		for (int i = 1; i < args.ArgC(); i++)
			text += " " + args[i];
	}
	//"/..." lines are commands of other plugins and may hold secrets
	if (text.IsEmpty() || text.StartsWith("/"))
		return HOOK_CONTINUE;

	Send("chat", dictionary = {{"name", string(pPlayer.pev.netname)}, {"message", text}});
	return HOOK_CONTINUE;
}

HookReturnCode ClientPutInServer(CBasePlayer@ pPlayer)
{
	string key = "" + g_EngineFuncs.GetPlayerUserId(pPlayer.edict());
	if (!g_Known.exists(key))
	{
		g_Known.set(key, true);
		Send("join", dictionary = {{"name", string(pPlayer.pev.netname)},
			{"steamid", g_EngineFuncs.GetPlayerAuthId(pPlayer.edict())}, {"players", CountPlayers()}});
	}
	return HOOK_CONTINUE;
}

HookReturnCode ClientDisconnect(CBasePlayer@ pPlayer)
{
	g_Known.delete("" + g_EngineFuncs.GetPlayerUserId(pPlayer.edict()));
	//the leaving player is still counted here
	Send("leave", dictionary = {{"name", string(pPlayer.pev.netname)}, {"players", CountPlayers() - 1}});
	return HOOK_CONTINUE;
}

HookReturnCode PlayerKilled(CBasePlayer@ pPlayer, CBaseEntity@ pAttacker, int iGib)
{
	string attacker = "?";
	if (pAttacker !is null)
		attacker = pAttacker.IsPlayer() ? string(pAttacker.pev.netname) : string(pAttacker.pev.classname);
	Send("death", dictionary = {{"victim", string(pPlayer.pev.netname)}, {"attacker", attacker}});
	return HOOK_CONTINUE;
}
