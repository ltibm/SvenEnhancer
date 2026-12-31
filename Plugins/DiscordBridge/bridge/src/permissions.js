// Who may do what. Everything is denied unless a role of the member allows it.
export const MAX_COMMAND_LENGTH = 200;

export function grantsFor(config, roleIds) {
  const commands = new Set();
  let say = false;
  for (const role of config.roles) {
    if (!roleIds.includes(role.id)) continue;
    say ||= role.say;
    for (const command of role.commands) commands.add(command);
  }
  return { say, commands };
}

export function checkCommand(config, roleIds, text) {
  const command = String(text).trim();
  if (!command) return { ok: false, reason: 'Komut boş.' };
  if (command.length > MAX_COMMAND_LENGTH) return { ok: false, reason: 'Komut çok uzun.' };
  if (/[\x00-\x1f\x7f]/.test(command)) return { ok: false, reason: 'Komut satır sonu veya kontrol karakteri içeremez.' };

  const { commands } = grantsFor(config, roleIds);
  if (commands.has('*')) return { ok: true, command };

  // ";" would chain a second command past the allow list
  if (command.includes(';')) return { ok: false, reason: '";" yalnızca tam yetkili roller için.' };
  const name = command.split(/\s+/)[0].toLowerCase();
  if (!commands.has(name)) return { ok: false, reason: `"${name}" komutu için yetkiniz yok.` };
  return { ok: true, command };
}
