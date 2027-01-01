// Who may do what. Everything is denied unless a role of the member allows it.
export const MAX_COMMAND_LENGTH = 200;

export function grantsFor(config, roleIds) {
  const commands = new Set();
  let say = false;
  let matched = false;
  for (const role of config.roles) {
    if (!roleIds.includes(role.id)) continue;
    matched = true;
    say ||= role.say;
    for (const command of role.commands) commands.add(command);
  }
  return { say, commands, matched };
}

/** A refusal carries a text key of i18n.js and its variables. */
export function checkCommand(config, roleIds, text) {
  const command = String(text).trim();
  const refuse = (key, vars = {}) => ({ ok: false, key, vars });
  if (!command) return refuse('emptyCommand');
  if (command.length > MAX_COMMAND_LENGTH) return refuse('longCommand');
  if (/[\x00-\x1f\x7f]/.test(command)) return refuse('controlCharacter');

  const { commands, matched } = grantsFor(config, roleIds);
  if (commands.has('*')) return { ok: true, command };
  if (!matched) return refuse('noRole');

  // ";" would chain a second command past the allow list
  if (command.includes(';')) return refuse('semicolon');
  const name = command.split(/\s+/)[0].toLowerCase();
  if (!commands.has(name)) return refuse('needsPermission', { name, granted: [...commands].join(', ') });
  return { ok: true, command };
}
