// Bot texts in Turkish and English. {name} placeholders are filled from vars.
export const LANGUAGES = ['auto', 'tr', 'en'];

const TEXT = {
  tr: {
    wrongGuild: 'Bu sunucu panelde seçili değil.',
    wrongChannel: 'Komutlar yalnızca <#{channel}> kanalında kullanılabilir.',
    noPermission: 'Yetkiniz yok.',
    noSayPermission: 'Mesaj gönderme yetkiniz yok.',
    noRole: 'Yetkiniz yok: rollerinizden hiçbiri panelde ekli değil.',
    needsPermission: '"{name}" izni gerekli. Rollerinize tanımlı izinler: {granted}',
    none: 'yok',
    emptyCommand: 'Komut boş.',
    longCommand: 'Komut çok uzun.',
    controlCharacter: 'Komut satır sonu veya kontrol karakteri içeremez.',
    semicolon: '";" yalnızca tam yetkili roller için.',
    invalidMap: 'Geçersiz harita adı.',
    pickFromList: 'Oyuncuyu listeden seçin.',
    offline: 'Oyun sunucusu bağlı değil.',
    timeout: 'Oyun sunucusu yanıt vermedi (harita değişiyor olabilir).',
    emptyReply: 'Boş yanıt.',
    sent: 'Gönderildi.',
    notSent: 'Gönderilemedi (oyun sunucusu bağlı değil).',
    noPlayers: 'Sunucuda oyuncu yok.',
    playerCount: '**{count}** oyuncu',
    pickPlayer: 'Oyuncu seçin',
    dead: 'ölü',
    playerGone: 'Oyuncu artık sunucuda değil.',
    noPlayerAction: 'Bu oyuncu için işlem yetkiniz yok.',
    kick: 'Kick',
    kill: 'Öldür (kill)',
    ban60: 'Ban 1 saat',
    ban1440: 'Ban 1 gün',
    ban0: 'Kalıcı ban',
    rejected: 'reddedildi: {reason}',
    delivered: 'iletildi',
    joined: '🟢 **{name}** katıldı ({steamid}) — {players} oyuncu',
    left: '🔴 **{name}** ayrıldı — {players} oyuncu',
    mapChanged: '🗺️ Harita: **{map}**',
    died: '💀 **{victim}** öldü ({attacker})',
    gameConnected: 'Oyun sunucusu bağlandı.',
    gameDisconnected: 'Oyun sunucusu bağlantısı koptu.',
    waiting: 'sunucu bekleniyor',
    presence: '{map} · {count}/{max} oyuncu',
  },
  en: {
    wrongGuild: 'This server is not the one selected in the panel.',
    wrongChannel: 'Commands can only be used in <#{channel}>.',
    noPermission: 'You do not have permission.',
    noSayPermission: 'You are not allowed to send messages.',
    noRole: 'No permission: none of your roles is added in the panel.',
    needsPermission: 'The "{name}" permission is required. Your roles have: {granted}',
    none: 'none',
    emptyCommand: 'The command is empty.',
    longCommand: 'The command is too long.',
    controlCharacter: 'The command cannot contain line breaks or control characters.',
    semicolon: '";" is only for roles with full access.',
    invalidMap: 'Invalid map name.',
    pickFromList: 'Pick the player from the list.',
    offline: 'The game server is not connected.',
    timeout: 'The game server did not answer (it may be changing map).',
    emptyReply: 'Empty reply.',
    sent: 'Sent.',
    notSent: 'Not sent (the game server is not connected).',
    noPlayers: 'No players on the server.',
    playerCount: '**{count}** players',
    pickPlayer: 'Pick a player',
    dead: 'dead',
    playerGone: 'The player is no longer on the server.',
    noPlayerAction: 'You have no actions for this player.',
    kick: 'Kick',
    kill: 'Kill',
    ban60: 'Ban 1 hour',
    ban1440: 'Ban 1 day',
    ban0: 'Permanent ban',
    rejected: 'rejected: {reason}',
    delivered: 'sent',
    joined: '🟢 **{name}** joined ({steamid}) — {players} players',
    left: '🔴 **{name}** left — {players} players',
    mapChanged: '🗺️ Map: **{map}**',
    died: '💀 **{victim}** died ({attacker})',
    gameConnected: 'Game server connected.',
    gameDisconnected: 'Game server connection lost.',
    waiting: 'waiting for server',
    presence: '{map} · {count}/{max} players',
  },
};

export function t(lang, key, vars = {}) {
  const text = TEXT[lang]?.[key] ?? TEXT.tr[key] ?? key;
  return text.replace(/\{(\w+)\}/g, (match, name) => String(vars[name] ?? match));
}

/** Language of a private reply: the panel setting, or with "auto" the user's Discord language. */
export function replyLanguage(setting, locale) {
  if (setting === 'tr' || setting === 'en') return setting;
  return String(locale ?? '').startsWith('tr') ? 'tr' : 'en';
}

/** Language of channel messages and the bot status, which everyone sees. */
export const channelLanguage = (setting) => (setting === 'en' ? 'en' : 'tr');
