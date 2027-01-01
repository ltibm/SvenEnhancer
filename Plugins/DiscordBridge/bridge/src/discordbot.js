// The Discord side: slash commands, chat relay and log channels.
import {
  ActionRowBuilder, ActivityType, ButtonBuilder, ButtonStyle, Client, Events, GatewayIntentBits, MessageFlags,
  SlashCommandBuilder, StringSelectMenuBuilder,
} from 'discord.js';
import { checkCommand, grantsFor, MAX_COMMAND_LENGTH } from './permissions.js';
import { escapeDiscord, formatEvent, toGameText } from './text.js';
import { ACTIONS, isMapName, parseInfo, parsePlayers } from './players.js';
import { channelLanguage, replyLanguage, t } from './i18n.js';

// English names, Discord shows the Turkish ones to users whose client is in Turkish.
const named = (builder, name, trName, description, trDescription) => builder
  .setName(name).setNameLocalizations({ tr: trName })
  .setDescription(description).setDescriptionLocalizations({ tr: trDescription });
const command = (...texts) => named(new SlashCommandBuilder(), ...texts);

const COMMANDS = [
  command('status', 'durum', 'Server, map and player list', 'Sunucu, harita ve oyuncu listesi'),
  command('command', 'komut', 'Run a server console command', 'Sunucu konsol komutu çalıştır')
    .addStringOption((o) => named(o, 'command', 'komut', 'E.g. changelevel stadium4', 'Örn: changelevel stadium4')
      .setRequired(true).setMaxLength(MAX_COMMAND_LENGTH)),
  command('say', 'soyle', 'Send a message to the game chat', 'Oyun sohbetine mesaj gönder')
    .addStringOption((o) => named(o, 'message', 'mesaj', 'Message', 'Mesaj').setRequired(true).setMaxLength(150)),
  command('players', 'oyuncular', 'Player list and player actions', 'Oyuncu listesi ve oyuncu işlemleri'),
  command('map', 'map', 'Change the map', 'Haritayı değiştir')
    .addStringOption((o) => named(o, 'map', 'harita', 'E.g. svencoop1', 'Örn: svencoop1').setRequired(true).setMaxLength(64)),
  command('kick', 'kick', 'Kick a player', 'Oyuncuyu sunucudan at')
    .addStringOption((o) => named(o, 'player', 'oyuncu', 'Player', 'Oyuncu').setRequired(true).setAutocomplete(true))
    .addStringOption((o) => named(o, 'reason', 'sebep', 'Reason', 'Sebep').setMaxLength(60)),
].map((builder) => builder.toJSON());

const PRESENCE_MS = 20_000;

export class DiscordBot {
  #queues = new Map();
  #flushTimer = null;
  #presenceTimer = null;
  #presence = '';

  constructor({ store, game }) {
    this.store = store;
    this.game = game;
    this.client = new Client({
      intents: [GatewayIntentBits.Guilds, GatewayIntentBits.GuildMessages, GatewayIntentBits.MessageContent],
      allowedMentions: { parse: [] }, // player names and chat must never ping anyone
    });

    this.client.once(Events.ClientReady, () => {
      console.log(`[discord] logged in as ${this.client.user.tag}`);
      this.#registerCommands();
      this.#updatePresence();
    });
    this.client.on(Events.GuildCreate, () => this.#registerCommands());
    this.client.on(Events.InteractionCreate, (i) => this.#onInteraction(i).catch(logError));
    this.client.on(Events.MessageCreate, (m) => this.#onMessage(m));
    this.client.on(Events.Error, logError);

    store.on('change', () => this.#registerCommands());
    game.on('game', (type, data) => this.#onGameEvent(type, data));
    game.on('connect', () => this.#announce('gameConnected'));
    game.on('disconnect', () => { this.#announce('gameDisconnected'); this.#updatePresence(); });
  }

  async login(token) {
    await this.client.login(token);
    this.#flushTimer = setInterval(() => this.#flush(), 1200);
    this.#presenceTimer = setInterval(() => this.#updatePresence(), PRESENCE_MS);
  }

  stop() {
    clearInterval(this.#flushTimer);
    clearInterval(this.#presenceTimer);
    return this.client.destroy();
  }

  /** Data for the panel dropdowns. */
  describe() {
    if (!this.client.isReady()) return { ready: false, guilds: [] };
    const guilds = [...this.client.guilds.cache.values()].map((guild) => ({
      id: guild.id,
      name: guild.name,
      channels: [...guild.channels.cache.values()]
        .filter((c) => c.isTextBased() && !c.isThread() && !c.isVoiceBased())
        .sort((a, b) => a.rawPosition - b.rawPosition)
        .map((c) => ({ id: c.id, name: c.name })),
      roles: [...guild.roles.cache.values()]
        .sort((a, b) => b.position - a.position)
        .map((r) => ({ id: r.id, name: r.name })),
    }));
    return { ready: true, tag: this.client.user.tag, guilds };
  }

  #registerCommands() {
    if (!this.client.isReady()) return;
    const guild = this.client.guilds.cache.get(this.store.value.guildId);
    guild?.commands.set(COMMANDS).catch(logError);
  }

  /** Map and player count under the bot's name. */
  async #updatePresence() {
    if (!this.client.isReady()) return;
    const lang = channelLanguage(this.store.value.language);
    let text = t(lang, 'waiting');
    if (this.game.connected) {
      const result = await this.game.request('info', { lang }, 3000);
      const info = result.ok ? parseInfo(result.text) : null;
      if (info) text = t(lang, 'presence', info);
      // an older plugin has no "info", and no answer comes while the map loads
      else if (this.game.info?.map) text = String(this.game.info.map);
    }
    // Discord limits how often the status may change
    if (text === this.#presence) return;
    this.#presence = text;
    this.client.user.setActivity(text, { type: ActivityType.Watching });
  }

  #queue(channelId, line) {
    if (!channelId || !line) return;
    const queue = this.#queues.get(channelId) ?? [];
    queue.push(line.slice(0, 1900));
    // bounded, so a flood or an outage cannot grow without limit
    if (queue.length > 200) queue.shift();
    this.#queues.set(channelId, queue);
  }

  // lines are batched to stay within Discord rate limits
  #flush() {
    if (!this.client.isReady()) return;
    for (const [channelId, queue] of this.#queues) {
      let content = '';
      while (queue.length && content.length + queue[0].length < 1990) content += `${queue.shift()}\n`;
      if (!queue.length) this.#queues.delete(channelId);
      const channel = this.client.channels.cache.get(channelId);
      if (content && channel?.guildId === this.store.value.guildId) channel.send({ content }).catch(logError);
    }
  }

  #announce(key) {
    const config = this.store.value;
    const message = t(channelLanguage(config.language), key);
    if (config.events.server) this.#queue(config.logChannelId, formatEvent('server', { message }));
  }

  #onGameEvent(type, data) {
    const config = this.store.value;
    if (['hello', 'map', 'join', 'leave'].includes(type)) this.#updatePresence().catch(logError);
    if (!config.events[type]) return;
    const channelId = type === 'chat' ? config.chatChannelId : config.logChannelId;
    this.#queue(channelId, formatEvent(type, data, channelLanguage(config.language)));
  }

  #onMessage(message) {
    const config = this.store.value;
    if (!config.relayToGame || message.author.bot || message.webhookId) return;
    if (message.guildId !== config.guildId || message.channelId !== config.chatChannelId) return;
    const text = toGameText(message.cleanContent, 150);
    const user = toGameText(message.member?.displayName ?? message.author.username, 20);
    if (text) this.game.send('say', { user, message: text });
  }

  async #onInteraction(interaction) {
    const config = this.store.value;
    if (interaction.isAutocomplete()) return this.#suggestPlayers(interaction);
    if (!interaction.isChatInputCommand() && !interaction.isStringSelectMenu() && !interaction.isButton()) return;
    const reply = (content) => interaction.reply({ content, flags: MessageFlags.Ephemeral });
    const lang = replyLanguage(config.language, interaction.locale);

    if (!config.guildId || interaction.guildId !== config.guildId) return reply(t(lang, 'wrongGuild'));
    if (config.commandChannelId && interaction.channelId !== config.commandChannelId) {
      return reply(t(lang, 'wrongChannel', { channel: config.commandChannelId }));
    }

    const roleIds = [...interaction.member.roles.cache.keys()];
    const grants = grantsFor(config, roleIds);
    const who = toGameText(interaction.member.displayName, 20);

    if (interaction.isStringSelectMenu() || interaction.isButton()) {
      return this.#onComponent(interaction, roleIds, who, lang);
    }

    const mayLook = config.publicStatus || grants.say || grants.commands.size > 0;

    if (interaction.commandName === 'players') {
      if (!mayLook) return reply(t(lang, 'noPermission'));
      await interaction.deferReply({ flags: MessageFlags.Ephemeral });
      return interaction.editReply(await this.#playerList(lang));
    }

    if (interaction.commandName === 'map') {
      const map = interaction.options.getString('map', true).trim();
      if (!isMapName(map)) return reply(t(lang, 'invalidMap'));
      return this.#act(interaction, lang, roleIds, `changelevel ${map}`, { action: 'map', map, user: who });
    }

    if (interaction.commandName === 'kick') {
      const userId = Number(interaction.options.getString('player', true));
      if (!Number.isInteger(userId) || userId <= 0) return reply(t(lang, 'pickFromList'));
      const reason = toGameText(interaction.options.getString('reason') ?? '', 60);
      return this.#act(interaction, lang, roleIds, `kick #${userId}`,
        { action: 'kick', userid: userId, reason, user: who });
    }

    if (interaction.commandName === 'status') {
      if (!mayLook) return reply(t(lang, 'noPermission'));
      await interaction.deferReply({ flags: MessageFlags.Ephemeral });
      const result = await this.game.request('status', { lang });
      return interaction.editReply(shown(lang, result) || t(lang, 'emptyReply'));
    }

    if (interaction.commandName === 'say') {
      if (!grants.say) return reply(t(lang, 'noSayPermission'));
      const message = toGameText(interaction.options.getString('message', true), 150);
      const sent = message && this.game.send('say', { user: who, message });
      // shown in the channel too, so everyone sees who answered what
      if (sent) {
        this.#queue(config.chatChannelId || interaction.channelId,
          `💬 **${escapeDiscord(who)}** (Discord): ${escapeDiscord(message)}`);
      }
      return reply(t(lang, sent ? 'sent' : 'notSent'));
    }

    if (interaction.commandName === 'command') {
      const text = interaction.options.getString('command', true);
      const check = checkCommand(config, roleIds, text);
      if (!check.ok) return this.#refuse(interaction, lang, text, check);
      await interaction.deferReply({ flags: MessageFlags.Ephemeral });
      const result = await this.game.request('cmd', { command: check.command, user: who, lang });
      this.#audit(interaction.user, check.command, outcome(this.store.value, result, 'delivered'));
      return interaction.editReply(shown(lang, result));
    }
  }

  #refuse(interaction, lang, command, check) {
    const channel = channelLanguage(this.store.value.language);
    this.#audit(interaction.user, command, t(channel, 'rejected', { reason: t(channel, check.key, check.vars) }));
    return interaction.reply({ content: t(lang, check.key, check.vars), flags: MessageFlags.Ephemeral });
  }

  /** Checks the permission, sends a player or map action to the game and records it. */
  async #act(interaction, lang, roleIds, command, data) {
    const check = checkCommand(this.store.value, roleIds, command);
    if (!check.ok) return this.#refuse(interaction, lang, command, check);
    await interaction.deferReply({ flags: MessageFlags.Ephemeral });
    const result = await this.game.request('action', { ...data, lang });
    this.#audit(interaction.user, command, outcome(this.store.value, result));
    return interaction.editReply(shown(lang, result));
  }

  async #players(timeoutMs) {
    const result = await this.game.request('players', {}, timeoutMs);
    return result.ok ? { players: parsePlayers(result.text) } : { error: result };
  }

  async #suggestPlayers(interaction) {
    const config = this.store.value;
    const roleIds = [...(interaction.member?.roles.cache.keys() ?? [])];
    if (interaction.guildId !== config.guildId || !checkCommand(config, roleIds, 'kick x').ok) {
      return interaction.respond([]);
    }
    const typed = interaction.options.getFocused().toLowerCase();
    // Discord waits only 3 seconds for suggestions
    const { players = [] } = await this.#players(2000);
    return interaction.respond(players
      .filter((p) => p.name.toLowerCase().includes(typed))
      .slice(0, 25)
      .map((p) => ({ name: `${p.name} (${p.steamId})`.slice(0, 100), value: String(p.userId) })));
  }

  async #playerList(lang, note = '') {
    const { players, error } = await this.#players();
    const content = (text) => ({ content: [note, text].filter(Boolean).join('\n').slice(0, 2000), components: [] });
    if (error) return content(shown(lang, error));
    if (!players.length) return content(t(lang, 'noPlayers'));

    // a select menu holds at most 25 entries
    const menu = new StringSelectMenuBuilder().setCustomId('player').setPlaceholder(t(lang, 'pickPlayer'))
      .addOptions(players.slice(0, 25).map((p) => ({
        label: p.name.slice(0, 100) || '?',
        description: `#${p.userId} · ${p.steamId}${p.alive ? '' : ` · ${t(lang, 'dead')}`}`.slice(0, 100),
        value: String(p.userId),
      })));
    return { ...content(t(lang, 'playerCount', { count: players.length })), components: [new ActionRowBuilder().addComponents(menu)] };
  }

  async #onComponent(interaction, roleIds, who, lang) {
    const config = this.store.value;

    if (interaction.customId === 'player') {
      await interaction.deferUpdate();
      const userId = Number(interaction.values[0]);
      const { players = [] } = await this.#players();
      const player = players.find((p) => p.userId === userId);
      if (!player) return interaction.editReply(await this.#playerList(lang, t(lang, 'playerGone')));

      const buttons = Object.entries(ACTIONS)
        .filter(([, a]) => checkCommand(config, roleIds, `${a.command} x`).ok)
        .map(([key, a]) => new ButtonBuilder().setCustomId(`act:${key}:${userId}`).setLabel(t(lang, key))
          .setStyle(a.action === 'ban' ? ButtonStyle.Danger : ButtonStyle.Secondary));
      return interaction.editReply({
        content: `**${escapeDiscord(player.name)}** (${escapeDiscord(player.steamId)})`
          + (buttons.length ? '' : `\n${t(lang, 'noPlayerAction')}`),
        components: buttons.length ? [new ActionRowBuilder().addComponents(buttons)] : [],
      });
    }

    const [kind, key, id] = interaction.customId.split(':');
    const chosen = kind === 'act' && ACTIONS[key];
    if (!chosen) return;
    // checked again: roles or settings may have changed since the buttons were shown
    const label = chosen.minutes === undefined ? '' : ` (${t(channelLanguage(config.language), key)})`;
    const command = `${chosen.command} #${Number(id)}${label}`;
    const check = checkCommand(config, roleIds, command);
    if (!check.ok) return this.#refuse(interaction, lang, command, check);
    await interaction.deferUpdate();
    const result = await this.game.request('action',
      { action: chosen.action, userid: Number(id), minutes: chosen.minutes ?? 0, reason: '', user: who, lang });
    this.#audit(interaction.user, command, outcome(config, result));
    return interaction.editReply({ content: shown(lang, result), components: [] });
  }

  #audit(user, command, outcome) {
    // rcon and server passwords must not end up in a channel
    const shown = /password|passwd/i.test(command) ? `${command.split(/\s+/)[0]} ***` : command;
    console.log(`[audit] ${user.tag} (${user.id}): ${shown} -> ${outcome}`);
    this.#queue(this.store.value.auditChannelId,
      `🛠️ <@${user.id}>: \`${shown.replace(/`/g, "'")}\` → ${escapeDiscord(outcome)}`);
  }
}

/** The game's answer for Discord, or why there is none. */
function shown(lang, result) {
  return (result.code ? t(lang, result.code) : escapeDiscord(result.text)).slice(0, 2000);
}

/** The audit log entry of a game request. */
function outcome(config, result, success) {
  const lang = channelLanguage(config.language);
  if (result.code) return t(lang, result.code);
  return result.ok && success ? t(lang, success) : result.text;
}

function logError(error) {
  console.error(`[discord] ${error.message}`);
}
