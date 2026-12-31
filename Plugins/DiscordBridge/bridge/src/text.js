// Cleaning of text that crosses between the game and Discord.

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

export function formatEvent(type, data) {
  const e = (value) => escapeDiscord(value ?? '?');
  switch (type) {
    case 'chat': return `**${e(data.name)}**: ${e(data.message)}`;
    case 'join': return `🟢 **${e(data.name)}** katıldı (${e(data.steamid)}) — ${e(data.players)} oyuncu`;
    case 'leave': return `🔴 **${e(data.name)}** ayrıldı — ${e(data.players)} oyuncu`;
    case 'map': return `🗺️ Harita: **${e(data.map)}**`;
    case 'death': return `💀 **${e(data.victim)}** öldü (${e(data.attacker)})`;
    case 'server': return `⚙️ ${e(data.message)}`;
    default: return null;
  }
}
