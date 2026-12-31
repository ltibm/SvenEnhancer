// Small password protected settings panel.
import { createServer } from 'node:http';
import { randomBytes } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { safeEqual } from './gameserver.js';

const PAGE = new URL('./panel.html', import.meta.url);
const SESSION_MS = 12 * 60 * 60 * 1000;

export function createPanel({ password, store, game, bot }) {
  if (!password || password.length < 8) throw new Error('PANEL_PASSWORD must be at least 8 characters (npm run setup)');
  const sessions = new Map();
  let failures = 0;
  setInterval(() => { failures = 0; }, 60_000).unref();

  const json = (res, status, body, headers = {}) => {
    res.writeHead(status, { 'Content-Type': 'application/json; charset=utf-8', 'Cache-Control': 'no-store', ...headers });
    res.end(JSON.stringify(body));
  };

  const readBody = async (req) => {
    let text = '';
    for await (const chunk of req) {
      text += chunk;
      if (text.length > 64 * 1024) throw new Error('body too large');
    }
    return JSON.parse(text);
  };

  const loggedIn = (req) => {
    const id = /(?:^|;\s*)session=([\w-]+)/.exec(req.headers.cookie ?? '')?.[1];
    return (sessions.get(id) ?? 0) > Date.now();
  };

  return createServer(async (req, res) => {
    try {
      if (req.method === 'GET' && req.url === '/') {
        res.writeHead(200, {
          'Content-Type': 'text/html; charset=utf-8',
          'X-Frame-Options': 'DENY',
          'Content-Security-Policy': "default-src 'self'; script-src 'unsafe-inline'; style-src 'unsafe-inline'",
        });
        return res.end(readFileSync(PAGE));
      }
      // a JSON content type cannot be sent cross-site without a CORS preflight
      if (req.method === 'POST' && !req.headers['content-type']?.startsWith('application/json')) {
        return json(res, 415, { error: 'JSON gerekli' });
      }

      if (req.method === 'POST' && req.url === '/api/login') {
        if (failures >= 10) return json(res, 429, { error: 'Çok fazla deneme, bir dakika bekleyin.' });
        const body = await readBody(req);
        if (!safeEqual(body?.password ?? '', password)) {
          failures++;
          return json(res, 401, { error: 'Parola yanlış.' });
        }
        const id = randomBytes(32).toString('base64url');
        sessions.set(id, Date.now() + SESSION_MS);
        return json(res, 200, {}, { 'Set-Cookie': `session=${id}; HttpOnly; SameSite=Strict; Path=/` });
      }

      if (!loggedIn(req)) return json(res, 401, { error: 'Giriş gerekli.' });

      if (req.method === 'GET' && req.url === '/api/state') {
        return json(res, 200, {
          config: store.value,
          discord: bot.describe(),
          game: { connected: game.connected, info: game.info },
        });
      }
      if (req.method === 'POST' && req.url === '/api/config') {
        return json(res, 200, { config: store.save(await readBody(req)) });
      }
      return json(res, 404, { error: 'Bulunamadı.' });
    } catch (error) {
      console.error(`[panel] ${error.message}`);
      if (!res.headersSent) json(res, 400, { error: 'Geçersiz istek.' });
    }
  });
}
