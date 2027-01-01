// The player list of the game and what can be done to a player.

/** Parses the plugin's "userid\tsteamid\talive\tname" lines. */
export function parsePlayers(text) {
  const players = [];
  for (const line of String(text).split('\n')) {
    const [userId, steamId, alive, ...name] = line.split('\t');
    if (!/^\d+$/.test(userId) || !name.length) continue;
    players.push({ userId: Number(userId), steamId, alive: alive === '1', name: name.join(' ') });
  }
  return players;
}

// "command" is the permission a role needs, the same names /command uses. Labels are in i18n.js.
export const ACTIONS = {
  kick: { command: 'kick', action: 'kick' },
  kill: { command: 'kill', action: 'kill' },
  ban60: { command: 'banid', action: 'ban', minutes: 60 },
  ban1440: { command: 'banid', action: 'ban', minutes: 1440 },
  ban0: { command: 'banid', action: 'ban', minutes: 0 },
};

export const isMapName = (name) => /^[\w+\-.]{1,64}$/.test(name);

/** Parses the plugin's "players\tmax\tmap" status line, null when it is something else. */
export function parseInfo(text) {
  const [count, max, map] = String(text).split('\t');
  return /^\d+$/.test(count) && /^\d+$/.test(max) && map ? { count: Number(count), max: Number(max), map } : null;
}
