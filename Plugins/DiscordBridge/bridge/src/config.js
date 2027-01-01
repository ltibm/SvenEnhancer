// Settings edited from the panel, stored in config.json.
import { readFileSync, renameSync, writeFileSync } from 'node:fs';
import { EventEmitter } from 'node:events';
import { LANGUAGES } from './i18n.js';

export const EVENT_NAMES = ['chat', 'join', 'leave', 'map', 'death', 'server'];

const snowflake = (value) => (typeof value === 'string' && /^\d{5,25}$/.test(value) ? value : '');

export function sanitizeConfig(input = {}) {
  const events = {};
  for (const name of EVENT_NAMES) {
    events[name] = typeof input.events?.[name] === 'boolean' ? input.events[name] : name !== 'death';
  }

  const roles = [];
  for (const role of Array.isArray(input.roles) ? input.roles : []) {
    const id = snowflake(role?.id);
    if (!id || roles.some((r) => r.id === id)) continue;
    const commands = (Array.isArray(role.commands) ? role.commands : [])
      // "changelevel kick" or "/map" typed in the panel must not silently grant nothing
      .flatMap((c) => String(c).toLowerCase().split(/[\s,;]+/))
      .map((c) => c.replace(/^\/+/, ''))
      .filter((c) => c && !c.includes('"'));
    roles.push({ id, commands: [...new Set(commands)], say: role.say === true });
  }

  return {
    language: LANGUAGES.includes(input.language) ? input.language : 'auto',
    guildId: snowflake(input.guildId),
    chatChannelId: snowflake(input.chatChannelId),
    logChannelId: snowflake(input.logChannelId),
    auditChannelId: snowflake(input.auditChannelId),
    commandChannelId: snowflake(input.commandChannelId),
    relayToGame: input.relayToGame !== false,
    publicStatus: input.publicStatus !== false,
    events,
    roles,
  };
}

export class ConfigStore extends EventEmitter {
  constructor(file) {
    super();
    this.file = file;
    let stored = {};
    try {
      stored = JSON.parse(readFileSync(file, 'utf8'));
    } catch (error) {
      // a broken file must not be silently replaced by defaults
      if (error.code !== 'ENOENT') throw error;
    }
    this.value = sanitizeConfig(stored);
  }

  save(input) {
    const next = sanitizeConfig(input);
    const temporary = new URL(`${this.file.href}.tmp`);
    writeFileSync(temporary, `${JSON.stringify(next, null, 2)}\n`);
    renameSync(temporary, this.file);
    this.value = next;
    this.emit('change', next);
    return next;
  }
}
