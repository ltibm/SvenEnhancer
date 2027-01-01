// Cleaning of text that crosses between the game and Discord.
import { t } from './i18n.js';

/** One line for the game chat: no control characters or "%", at most maxBytes of UTF-8. */
export function toGameText(text, maxBytes) {
  const line = String(text).replace(/[\x00-\x1f\x7f]+/g, ' ').replace(/%/g, '').trim();
  let result = '';
  let bytes = 0;
  for (const char of line) {
    bytes += Buffer.byteLength(char);
    if (bytes > maxBytes) break;
    result += char;
  }
  return result;
}

export function escapeDiscord(text) {
  return String(text).replace(/[\\`*_~|>#\-\[\]()<:@]/g, '\\$&');
}

export function formatEvent(type, data, lang = 'tr') {
  const e = (value) => escapeDiscord(value ?? '?');
  switch (type) {
    case 'chat': return `**${e(data.name)}**: ${e(data.message)}`;
    case 'join': return t(lang, 'joined', { name: e(data.name), steamid: e(data.steamid), players: e(data.players) });
    case 'leave': return t(lang, 'left', { name: e(data.name), players: e(data.players) });
    case 'map': return t(lang, 'mapChanged', { map: e(data.map) });
    case 'death': return t(lang, 'died', { victim: e(data.victim), attacker: e(data.attacker) });
    case 'server': return `⚙️ ${e(data.message)}`;
    default: return null;
  }
}
