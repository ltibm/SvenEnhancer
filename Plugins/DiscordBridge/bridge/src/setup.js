// Creates .env and the game plugin config with a shared random token. Existing files are kept.
import { randomBytes } from 'node:crypto';
import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { parseEnv } from 'node:util';

const envFile = new URL('../.env', import.meta.url);
const pluginConfig = new URL('../../config/discordbridge.json', import.meta.url);

if (!existsSync(envFile)) {
  const text = readFileSync(new URL('../.env.example', import.meta.url), 'utf8')
    .replace('GAME_TOKEN=', `GAME_TOKEN=${randomBytes(24).toString('hex')}`)
    .replace('PANEL_PASSWORD=', `PANEL_PASSWORD=${randomBytes(9).toString('base64url')}`);
  writeFileSync(envFile, text, { mode: 0o600 });
  console.log('.env created. Paste your bot token after DISCORD_TOKEN=');
} else {
  console.log('.env already exists, kept.');
}

const env = parseEnv(readFileSync(envFile, 'utf8'));
if (!existsSync(pluginConfig)) {
  const config = { url: `ws://127.0.0.1:${env.GAME_PORT || 8765}/game`, token: env.GAME_TOKEN, serverName: 'Sven Co-op', nameColor: 'green' };
  writeFileSync(pluginConfig, `${JSON.stringify(config, null, 2)}\n`);
  console.log('config/discordbridge.json created. Copy it to svencoop/scripts/plugins/store/');
} else {
  console.log('config/discordbridge.json already exists, kept.');
}
