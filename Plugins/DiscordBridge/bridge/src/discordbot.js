// The Discord side: slash commands, chat relay and log channels.
import {
  ActionRowBuilder, ActivityType, ButtonBuilder, ButtonStyle, Client, Events, GatewayIntentBits, MessageFlags,
  SlashCommandBuilder, StringSelectMenuBuilder,
} from 'discord.js';
import { checkCommand, grantsFor, MAX_COMMAND_LENGTH } from './permissions.js';
import { escapeDiscord, formatEvent, toGameText } from './text.js';
import { ACTIONS, isMapName, parsePlayers } from './players.js';

const COMMANDS = [
  new SlashCommandBuilder().setName('durum').setDescription('Sunucu, harita ve oyuncu listesi'),
  new SlashCommandBuilder().setName('komut').setDescription('Sunucu konsol komutu çalıştır')
    .addStringOption((o) => o.setName('komut').setDescription('Örn: changelevel stadium4')
      .setRequired(true).setMaxLength(MAX_COMMAND_LENGTH)),
  new SlashCommandBuilder().setName('soyle').setDescription('Oyun sohbetine mesaj gönder')
    .addStringOption((o) => o.setName('mesaj').setDescription('Mesaj').setRequired(true).setMaxLength(150)),
  new SlashCommandBuilder().setName('oyuncular').setDescription('Oyuncu listesi ve oyuncu işlemleri'),
  new SlashCommandBuilder().setName('map').setDescription('Haritayı değiştir')
    .addStringOption((o) => o.setName('harita').setDescription('Örn: svencoop1').setRequired(true).setMaxLength(64)),
  new SlashCommandBuilder().setName('kick').setDescription('Oyuncuyu sunucudan at')
    .addStringOption((o) => o.setName('oyuncu').setDescription('Oyuncu').setRequired(true).setAutocomplete(true))
    .addStringOption((o) => o.setName('sebep').setDescription('Sebep').setMaxLength(60)),
].map((command) => command.toJSON());

export class DiscordBot {
  #queues = new Map();
  #flushTimer = null;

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
    game.on('connect', () => this.#announce('Oyun sunucusu bağlandı.'));
    game.on('disconnect', () => { this.#announce('Oyun sunucusu bağlantısı koptu.'); this.#updatePresence(); });
  }

  async login(token) {
    await this.client.login(token);
    this.#flushTimer = setInterval(() => this.#flush(), 1200);
  }

  stop() {
    clearInterval(this.#flushTimer);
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

  #updatePresence() {
    if (!this.client.isReady()) return;
    const text = this.game.connected && this.game.info?.map ? String(this.game.info.map) : 'sunucu bekleniyor';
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

  #announce(message) {
    const config = this.store.value;
    if (config.events.server) this.#queue(config.logChannelId, formatEvent('server', { message }));
  }

  #onGameEvent(type, data) {
    const config = this.store.value;
    if (type === 'hello' || type === 'map') this.#updatePresence();
    if (!config.events[type]) return;
    const channelId = type === 'chat' ? config.chatChannelId : config.logChannelId;
    this.#queue(channelId, formatEvent(type, data));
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

    if (!config.guildId || interaction.guildId !== config.guildId) return reply('Bu sunucu panelde seçili değil.');
    if (config.commandChannelId && interaction.channelId !== config.commandChannelId) {
      return reply(`Komutlar yalnızca <#${config.commandChannelId}> kanalında kullanılabilir.`);
    }

    const roleIds = [...interaction.member.roles.cache.keys()];
    const grants = grantsFor(config, roleIds);
    const who = toGameText(interaction.member.displayName, 20);

    if (interaction.isStringSelectMenu() || interaction.isButton()) return this.#onComponent(interaction, roleIds, who);

    const mayLook = config.publicStatus || grants.say || grants.commands.size > 0;

    if (interaction.commandName === 'oyuncular') {
      if (!mayLook) return reply('Yetkiniz yok.');
      await interaction.deferReply({ flags: MessageFlags.Ephemeral });
      return interaction.editReply(await this.#playerList());
    }

    if (interaction.commandName === 'map') {
      const map = interaction.options.getString('harita', true).trim();
      if (!isMapName(map)) return reply('Geçersiz harita adı.');
      return this.#act(interaction, roleIds, `changelevel ${map}`, { action: 'map', map, user: who });
    }

    if (interaction.commandName === 'kick') {
      const userId = Number(interaction.options.getString('oyuncu', true));
      if (!Number.isInteger(userId) || userId <= 0) return reply('Oyuncuyu listeden seçin.');
      const reason = toGameText(interaction.options.getString('sebep') ?? '', 60);
      return this.#act(interaction, roleIds, `kick #${userId}`, { action: 'kick', userid: userId, reason, user: who });
    }

    if (interaction.commandName === 'durum') {
      if (!mayLook) return reply('Yetkiniz yok.');
      await interaction.deferReply({ flags: MessageFlags.Ephemeral });
      const result = await this.game.request('status');
      return interaction.editReply(escapeDiscord(result.text).slice(0, 2000) || 'Boş yanıt.');
    }

    if (interaction.commandName === 'soyle') {
      if (!grants.say) return reply('Mesaj gönderme yetkiniz yok.');
      const message = toGameText(interaction.options.getString('mesaj', true), 150);
      const sent = message && this.game.send('say', { user: who, message });
      // shown in the channel too, so everyone sees who answered what
      if (sent) {
        this.#queue(config.chatChannelId || interaction.channelId,
          `💬 **${escapeDiscord(who)}** (Discord): ${escapeDiscord(message)}`);
      }
      return reply(sent ? 'Gönderildi.' : 'Gönderilemedi (oyun sunucusu bağlı değil).');
    }

    if (interaction.commandName === 'komut') {
      const text = interaction.options.getString('komut', true);
      const check = checkCommand(config, roleIds, text);
      if (!check.ok) {
        this.#audit(interaction.user, text, `reddedildi: ${check.reason}`);
        return reply(check.reason);
      }
      await interaction.deferReply({ flags: MessageFlags.Ephemeral });
      const result = await this.game.request('cmd', { command: check.command, user: who });
      this.#audit(interaction.user, check.command, result.ok ? 'iletildi' : result.text);
      return interaction.editReply(escapeDiscord(result.text).slice(0, 2000));
    }
  }

  /** Checks the permission, sends a player or map action to the game and records it. */
  async #act(interaction, roleIds, command, data) {
    const check = checkCommand(this.store.value, roleIds, command);
    if (!check.ok) {
      this.#audit(interaction.user, command, `reddedildi: ${check.reason}`);
      return interaction.reply({ content: check.reason, flags: MessageFlags.Ephemeral });
    }
    await interaction.deferReply({ flags: MessageFlags.Ephemeral });
    const result = await this.game.request('action', data);
    this.#audit(interaction.user, command, result.text);
    return interaction.editReply(escapeDiscord(result.text).slice(0, 2000));
  }

  async #players(timeoutMs) {
    const result = await this.game.request('players', {}, timeoutMs);
    return result.ok ? { players: parsePlayers(result.text) } : { error: result.text };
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

  async #playerList(note = '') {
    const { players, error } = await this.#players();
    const content = (text) => ({ content: [note, text].filter(Boolean).join('\n').slice(0, 2000), components: [] });
    if (error) return content(escapeDiscord(error));
    if (!players.length) return content('Sunucuda oyuncu yok.');

    // a select menu holds at most 25 entries
    const menu = new StringSelectMenuBuilder().setCustomId('player').setPlaceholder('Oyuncu seçin')
      .addOptions(players.slice(0, 25).map((p) => ({
        label: p.name.slice(0, 100) || '?',
        description: `#${p.userId} · ${p.steamId}${p.alive ? '' : ' · ölü'}`.slice(0, 100),
        value: String(p.userId),
      })));
    return { ...content(`**${players.length}** oyuncu`), components: [new ActionRowBuilder().addComponents(menu)] };
  }

  async #onComponent(interaction, roleIds, who) {
    const config = this.store.value;

    if (interaction.customId === 'player') {
      await interaction.deferUpdate();
      const userId = Number(interaction.values[0]);
      const { players = [] } = await this.#players();
      const player = players.find((p) => p.userId === userId);
      if (!player) return interaction.editReply(await this.#playerList('Oyuncu artık sunucuda değil.'));

      const buttons = Object.entries(ACTIONS)
        .filter(([, a]) => checkCommand(config, roleIds, `${a.command} x`).ok)
        .map(([key, a]) => new ButtonBuilder().setCustomId(`act:${key}:${userId}`).setLabel(a.label)
          .setStyle(a.action === 'ban' ? ButtonStyle.Danger : ButtonStyle.Secondary));
      return interaction.editReply({
        content: `**${escapeDiscord(player.name)}** (${escapeDiscord(player.steamId)})`
          + (buttons.length ? '' : '\nBu oyuncu için işlem yetkiniz yok.'),
        components: buttons.length ? [new ActionRowBuilder().addComponents(buttons)] : [],
      });
    }

    const [kind, key, id] = interaction.customId.split(':');
    const chosen = kind === 'act' && ACTIONS[key];
    if (!chosen) return;
    // checked again: roles or settings may have changed since the buttons were shown
    const command = `${chosen.command} #${Number(id)}${chosen.minutes === undefined ? '' : ` (${chosen.label})`}`;
    const check = checkCommand(config, roleIds, command);
    if (!check.ok) {
      this.#audit(interaction.user, command, `reddedildi: ${check.reason}`);
      return interaction.reply({ content: check.reason, flags: MessageFlags.Ephemeral });
    }
    await interaction.deferUpdate();
    const result = await this.game.request('action',
      { action: chosen.action, userid: Number(id), minutes: chosen.minutes ?? 0, reason: '', user: who });
    this.#audit(interaction.user, command, result.text);
    return interaction.editReply({ content: escapeDiscord(result.text).slice(0, 2000), components: [] });
  }

  #audit(user, command, outcome) {
    // rcon and server passwords must not end up in a channel
    const shown = /password|passwd/i.test(command) ? `${command.split(/\s+/)[0]} ***` : command;
    console.log(`[audit] ${user.tag} (${user.id}): ${shown} -> ${outcome}`);
    this.#queue(this.store.value.auditChannelId,
      `🛠️ <@${user.id}>: \`${shown.replace(/`/g, "'")}\` → ${escapeDiscord(outcome)}`);
  }
}

function logError(error) {
  console.error(`[discord] ${error.message}`);
}
