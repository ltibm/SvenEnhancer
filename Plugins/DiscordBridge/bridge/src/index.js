import { ConfigStore } from './config.js';
import { GameServer } from './gameserver.js';
import { DiscordBot } from './discordbot.js';
import { createPanel } from './panel.js';

try {
  process.loadEnvFile(new URL('../.env', import.meta.url));
} catch (error) {
  if (error.code !== 'ENOENT') throw error;
}

const env = process.env;
const store = new ConfigStore(new URL('../config.json', import.meta.url));
const game = new GameServer({ token: env.GAME_TOKEN });
const bot = new DiscordBot({ store, game });
const panel = createPanel({ password: env.PANEL_PASSWORD, store, game, bot });

const gameHost = env.GAME_HOST || '127.0.0.1';
const panelHost = env.PANEL_HOST || '127.0.0.1';
const gamePort = await game.listen(Number(env.GAME_PORT || 8765), gameHost);
console.log(`[game] listening on ws://${gameHost}:${gamePort}/game`);
const panelPort = Number(env.PANEL_PORT || 8766);
panel.listen(panelPort, panelHost, () => console.log(`[panel] http://${panelHost}:${panelPort}/`));

if (!env.DISCORD_TOKEN) {
  console.warn('[discord] DISCORD_TOKEN is empty, the bot is not started');
} else {
  bot.login(env.DISCORD_TOKEN).catch((error) => {
    console.error(`[discord] login failed: ${error.message}`);
    if (/disallowed intents/i.test(error.message)) {
      console.error('[discord] enable "Message Content Intent" in the Developer Portal > Bot page');
    }
  });
}

for (const signal of ['SIGINT', 'SIGTERM']) {
  process.on(signal, async () => {
    game.close();
    panel.close();
    await bot.stop();
    process.exit(0);
  });
}
