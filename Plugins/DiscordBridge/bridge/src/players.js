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

// "command" is the permission a role needs, the same names /komut uses
export const ACTIONS = {
  kick: { label: 'Kick', command: 'kick', action: 'kick' },
  kill: { label: 'Kill', command: 'kill', action: 'kill' },
  ban60: { label: 'Ban 1 saat', command: 'banid', action: 'ban', minutes: 60 },
  ban1440: { label: 'Ban 1 gün', command: 'banid', action: 'ban', minutes: 1440 },
  ban0: { label: 'Kalıcı ban', command: 'banid', action: 'ban', minutes: 0 },
};

export const isMapName = (name) => /^[\w+\-.]{1,64}$/.test(name);
