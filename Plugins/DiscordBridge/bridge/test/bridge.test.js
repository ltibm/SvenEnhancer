import { test } from 'node:test';
import assert from 'node:assert/strict';
import { rmSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import WebSocket from 'ws';
import { ConfigStore, sanitizeConfig } from '../src/config.js';
import { checkCommand } from '../src/permissions.js';
import { toGameText, formatEvent } from '../src/text.js';
import { GameServer } from '../src/gameserver.js';
import { createPanel } from '../src/panel.js';
import { ACTIONS, isMapName, parseInfo, parsePlayers } from '../src/players.js';
import { replyLanguage, t } from '../src/i18n.js';

const TOKEN = 'test-token-0123456789';
const config = sanitizeConfig({ roles: [
  { id: '111111', commands: ['changelevel', 'Kick'] },
  { id: '222222', commands: ['*'] },
] });

test('commands are denied unless a role allows them', () => {
  assert.equal(checkCommand(config, [], 'changelevel x').ok, false);
  assert.equal(checkCommand(config, ['111111'], 'CHANGELEVEL x').ok, true);
  assert.equal(checkCommand(config, ['111111'], 'kick #3').ok, true);
  assert.equal(checkCommand(config, ['111111'], 'quit').ok, false);
  assert.equal(checkCommand(config, ['111111'], 'changelevel x; quit').ok, false);
  assert.equal(checkCommand(config, ['111111'], 'changelevel x\nquit').ok, false);
  assert.equal(checkCommand(config, ['222222'], 'sv_gravity 1; quit').ok, true);
  assert.equal(checkCommand(config, ['222222'], 'say a\nquit').ok, false);
});

test('text is cleaned for both sides', () => {
  assert.equal(toGameText('a\nb %s', 100), 'a b s');
  assert.equal(toGameText('ğğğ', 5), 'ğğ');
  assert.ok(!formatEvent('chat', { name: '**x**', message: '<@1> @everyone' }).includes(' @everyone'));
});

test('game connection needs the token and answers requests', async (t) => {
  const game = new GameServer({ token: TOKEN, requestTimeoutMs: 200 });
  const port = await game.listen(0, '127.0.0.1');
  t.after(() => game.close());
  const url = `ws://127.0.0.1:${port}/game`;

  const refused = new WebSocket(url, { headers: { Authorization: 'Bearer wrong' } });
  await new Promise((resolve) => refused.on('error', resolve));
  assert.equal(game.connected, false);

  const plugin = new WebSocket(url, { headers: { Authorization: `Bearer ${TOKEN}` } });
  plugin.on('message', (raw) => {
    const { event, data } = JSON.parse(raw);
    if (event === 'status') plugin.send(JSON.stringify({ event: 'result', data: { id: data.id, ok: true, text: 'map' } }));
  });
  await new Promise((resolve) => plugin.on('open', resolve));
  assert.deepEqual(await game.request('status'), { ok: true, text: 'map' });
  assert.equal((await game.request('cmd', { command: 'x' })).ok, false); // no answer
});

test('panel requires login and saves sanitized settings', async (t) => {
  const file = pathToFileURL(join(tmpdir(), `bridge-test-${process.pid}.json`));
  t.after(() => rmSync(file, { force: true }));
  const store = new ConfigStore(file);
  const panel = createPanel({ password: 'secret-password', store, game: { connected: false, info: null }, bot: { describe: () => ({ ready: false, guilds: [] }) } });
  await new Promise((resolve) => panel.listen(0, '127.0.0.1', resolve));
  t.after(() => panel.close());
  const base = `http://127.0.0.1:${panel.address().port}`;
  const post = (path, body, headers = {}) => fetch(base + path, { method: 'POST', headers: { 'Content-Type': 'application/json', ...headers }, body: JSON.stringify(body) });

  assert.equal((await fetch(`${base}/api/state`)).status, 401);
  assert.equal((await post('/api/config', {})).status, 401);
  assert.equal((await post('/api/login', { password: 'nope' })).status, 401);
  const cookie = (await post('/api/login', { password: 'secret-password' })).headers.get('set-cookie').split(';')[0];
  const saved = await (await post('/api/config', { chatChannelId: '123456', logChannelId: '<x>' }, { cookie })).json();
  assert.equal(saved.config.chatChannelId, '123456');
  assert.equal(saved.config.logChannelId, '');
  assert.equal(new ConfigStore(file).value.chatChannelId, '123456');
});

test('player lines are parsed and actions need their permission', () => {
  assert.deepEqual(parsePlayers('3\tSTEAM_0:1:5\t1\tgordon f\nbad line\n4\tBOT\t0\tx\n'), [
    { userId: 3, steamId: 'STEAM_0:1:5', alive: true, name: 'gordon f' },
    { userId: 4, steamId: 'BOT', alive: false, name: 'x' },
  ]);
  assert.equal(checkCommand(config, ['111111'], `${ACTIONS.ban0.command} #3`).ok, false);
  assert.equal(checkCommand(config, ['111111'], `${ACTIONS.kick.command} #3`).ok, true);
  assert.equal(isMapName('svencoop1'), true);
  assert.equal(isMapName('a; quit'), false);
});

test('typed permissions are normalized and refusals say what is missing', () => {
  const typed = sanitizeConfig({ roles: [{ id: '333333', commands: ['changelevel kick', '/Kill;banid'] }] });
  assert.deepEqual(typed.roles[0].commands, ['changelevel', 'kick', 'kill', 'banid']);
  assert.deepEqual(checkCommand(config, ['999999'], 'kick #1'), { ok: false, key: 'noRole', vars: {} });
  const refused = checkCommand(config, ['111111'], 'kill #1');
  assert.match(t('en', refused.key, refused.vars), /"kill".*changelevel, kick/);
});

test('both languages have the same texts', () => {
  for (const key of ['joined', 'noPermission', 'presence', 'ban0']) assert.notEqual(t('en', key), t('tr', key));
  assert.equal(replyLanguage('auto', 'tr'), 'tr');
  assert.equal(replyLanguage('auto', 'de'), 'en');
  assert.equal(replyLanguage('en', 'tr'), 'en');
  assert.match(formatEvent('join', { name: 'a', steamid: 'b', players: 2 }, 'en'), /joined.*2 players/);
  assert.deepEqual(parseInfo('3\t32\tstadium4'), { count: 3, max: 32, map: 'stadium4' });
  assert.equal(parseInfo('Unknown'), null);
});
