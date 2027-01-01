# Discord Bridge

Two-way connection between a Sven Co-op server and Discord, using the SvenEnhancer
`WebSocketClient`.

> **Warning:** needs SvenEnhancer **1.27 or later** (`SE.GetRawSayText`). On older versions the
> script does not compile.

```
se_discordbridge.as  <-- WebSocket -->  bridge (Node.js)  <-->  Discord
                                          └─ settings panel
```

- Game chat ↔ Discord channel
- Join, leave, map change, (optional) death and connection logs
- Slash commands: `/status`, `/players` (pick a player, then kick, kill or ban), `/map`, `/kick`,
  `/command` (console command), `/say` (message to the game, also shown in the chat channel).
  Turkish Discord clients see `/durum`, `/oyuncular`, `/komut` and `/soyle`.
- Map and player count in the bot's status
- Turkish and English bot texts and panel
- Command names a role needs: `changelevel` for `/map`, `kick`, `banid` for the ban buttons, `kill`
- Per role permissions; command attempts are written to an audit channel

## 1. Discord application

1. [Developer Portal](https://discord.com/developers/applications) → your application → **Bot**:
   enable **Message Content Intent**.
2. **OAuth2 → URL Generator**: scopes `bot` and `applications.commands`, permissions
   *View Channels*, *Send Messages*. Open the URL and invite the bot.

## 2. Bridge (Node.js 22 or newer)

```
cd bridge
npm install
npm run setup     # creates .env and ../config/discordbridge.json
```

Paste the bot token after `DISCORD_TOKEN=` in `bridge/.env`, then:

```
npm start
```

## 3. Game server

1. Copy `se_discordbridge.as` to `svencoop/scripts/plugins/`.
2. Copy `config/discordbridge.json` to `svencoop/scripts/plugins/store/`.
3. Add to `svencoop/default_plugins.txt`:

```
"plugin"
{
	"name" "DiscordBridge"
	"script" "se_discordbridge"
}
```

4. Restart the server, or run `as_reloadplugins`.

`nameColor` in `discordbridge.json` sets the color of the `[Discord] name` heading in the game
chat: `green` (default), `blue`, `red` or `yellow`.

## 4. Panel

Open <http://127.0.0.1:8766/> and log in with `PANEL_PASSWORD` from `.env`. Select the Discord
server, the channels, what is forwarded, the bot language and which role may run which command
(one tab per role). Nothing is allowed until a role is added.

Bot language "auto" answers each user in their Discord language and writes channel messages and the
bot status in Turkish.

## Security

- `.env`, `config.json` and `discordbridge.json` hold secrets or local settings and are not committed.
- A role with `*` controls the whole server (including `rcon_password`, `quit`).
- The command allow list checks the command name only; arguments are not restricted.
- Both ports listen on `127.0.0.1`. If the bridge runs on another machine, do not expose the plain
  ports: put a TLS reverse proxy in front and use a `wss://` url in `discordbridge.json`.
  To reach the panel remotely, use an SSH tunnel.
- Team chat and lines starting with `/` are never forwarded.

## Limits

- Console output of a command is not returned; Discord only learns that it was sent to the server.
- Events that happen while the bridge is not connected are dropped.
- One game server per bridge.

## Tests

```
cd bridge
npm test
```
