// WebSocket endpoint the game plugin connects to. Messages are {"event": name, "data": {...}}.
import { EventEmitter } from 'node:events';
import { createHash, randomUUID, timingSafeEqual } from 'node:crypto';
import { createServer } from 'node:http';
import { WebSocketServer } from 'ws';

export function safeEqual(a, b) {
  const hash = (value) => createHash('sha256').update(String(value)).digest();
  return timingSafeEqual(hash(a), hash(b));
}

export class GameServer extends EventEmitter {
  #socket = null;
  #pending = new Map();

  constructor({ token, requestTimeoutMs = 8000 }) {
    super();
    if (!token || token.length < 16) throw new Error('GAME_TOKEN must be at least 16 characters (npm run setup)');
    this.requestTimeoutMs = requestTimeoutMs;
    this.info = null;
    this.http = createServer((req, res) => res.writeHead(404).end());
    this.wss = new WebSocketServer({ noServer: true, maxPayload: 64 * 1024 });
    this.http.on('upgrade', (req, socket, head) => {
      if (req.url !== '/game' || !safeEqual(req.headers.authorization ?? '', `Bearer ${token}`)) {
        console.warn(`[game] rejected connection from ${req.socket.remoteAddress}`);
        socket.end('HTTP/1.1 401 Unauthorized\r\nConnection: close\r\n\r\n');
        return;
      }
      this.wss.handleUpgrade(req, socket, head, (ws) => this.#accept(ws));
    });
  }

  get connected() {
    return this.#socket !== null;
  }

  listen(port, host) {
    return new Promise((resolve, reject) => {
      this.http.once('error', reject);
      this.http.listen(port, host, () => resolve(this.http.address().port));
    });
  }

  close() {
    for (const client of this.wss.clients) client.terminate();
    this.wss.close();
    this.http.close();
  }

  #accept(ws) {
    // one game server: a new connection replaces a stale one
    this.#socket?.terminate();
    this.#socket = ws;
    console.log('[game] plugin connected');

    ws.on('message', (raw) => this.#receive(raw.toString()));
    ws.on('error', (error) => console.warn(`[game] ${error.message}`));
    ws.on('close', () => {
      if (this.#socket !== ws) return;
      this.#socket = null;
      console.log('[game] plugin disconnected');
      this.emit('disconnect');
    });
    this.emit('connect');
  }

  #receive(text) {
    let message;
    try {
      message = JSON.parse(text);
    } catch {
      return;
    }
    const { event, data } = message ?? {};
    if (typeof event !== 'string' || !data || typeof data !== 'object') return;

    if (event === 'result') {
      this.#pending.get(data.id)?.({ ok: data.ok === true, text: String(data.text ?? '') });
      return;
    }
    if (event === 'hello') this.info = data;
    if (event === 'map' && this.info) this.info.map = data.map;
    this.emit('game', event, data);
  }

  send(event, data) {
    if (!this.#socket) return false;
    this.#socket.send(JSON.stringify({ event, data }));
    return true;
  }

  /** Sends an event and waits for the "result" with the same id. */
  request(event, data = {}, timeoutMs = this.requestTimeoutMs) {
    const id = randomUUID();
    return new Promise((resolve) => {
      if (!this.send(event, { ...data, id })) {
        resolve({ ok: false, text: 'Oyun sunucusu bağlı değil.' });
        return;
      }
      const done = (result) => {
        clearTimeout(timer);
        this.#pending.delete(id);
        resolve(result);
      };
      const timer = setTimeout(
        () => done({ ok: false, text: 'Oyun sunucusu yanıt vermedi (harita değişiyor olabilir).' }),
        timeoutMs,
      );
      this.#pending.set(id, done);
    });
  }
}
