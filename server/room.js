// Regras de uma sala. So apresenta quem transmite a quem ouve: o audio nunca
// passa por aqui. Nada e gravado; tudo some quando a sala fica parada.

const HOST_TIMEOUT = 12_000;
const WAITING_TIMEOUT = 20_000;
const CONNECTED_TIMEOUT = 90_000;
const MAX_LISTENERS = 8;
const MAX_SDP = 32_000;

const reply = (body, status = 200) => ({ status, body });

async function roomFromKey(key) {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(key));
  return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, "0")).join("").slice(0, 24);
}

export class Room {
  constructor(now = Date.now) {
    this.now = now;
    this.session = null;
    this.hostSeen = 0;
    this.offerCount = 0;
    this.title = "";
    this.artist = "";
    this.peers = new Map();
  }

  online() {
    return this.session !== null && this.now() - this.hostSeen < HOST_TIMEOUT;
  }

  info() {
    const online = this.online();
    return { online, title: online ? this.title : "", artist: online ? this.artist : "" };
  }

  sweep() {
    for (const [id, p] of this.peers) {
      const limit = p.answer ? CONNECTED_TIMEOUT : WAITING_TIMEOUT;
      if (this.now() - p.seen > limit) this.peers.delete(id);
    }
  }

  async handle(room, action, body) {
    this.sweep();
    if (action === "host") return this.host(room, body);
    if (action === "join") return this.join();
    if (action === "info") return reply(this.info());

    const peer = this.peers.get(String(body.id));
    if (!peer) return reply({ error: "unknown" }, 404);
    peer.seen = this.now();

    if (action === "poll") return reply({ ...this.info(), n: peer.n, offer: peer.answer ? null : peer.offer });
    if (action === "answer") {
      if (typeof body.sdp !== "string" || body.sdp.length > MAX_SDP) return reply({ error: "sdp" }, 400);
      if (body.n !== peer.n) return reply({ error: "stale" }, 409);
      peer.answer = body.sdp;
      return reply({});
    }
    if (action === "leave") {
      this.peers.delete(String(body.id));
      return reply({});
    }
    return reply({ error: "action" }, 404);
  }

  join() {
    if (this.peers.size >= MAX_LISTENERS) return reply({ error: "full" }, 429);
    const id = crypto.randomUUID();
    this.peers.set(id, { seen: this.now(), n: 0, offer: null, answer: null });
    return reply({ id, online: this.online() });
  }

  async host(room, body) {
    if (typeof body.key !== "string" || (await roomFromKey(body.key)) !== room) return reply({ error: "key" }, 403);

    if (body.stop) {
      if (body.session === this.session) this.session = null;
      return reply({});
    }
    if (body.start && body.session !== this.session) {
      // Transmissao nova: quem estava na sala recebe um convite novo.
      this.session = body.session;
      for (const p of this.peers.values()) p.offer = p.answer = null;
    }
    if (this.session === null) this.session = body.session; // o servidor reiniciou
    if (body.session !== this.session) return reply({ error: "replaced" }, 409);

    this.hostSeen = this.now();
    if (typeof body.title === "string") this.title = body.title.slice(0, 80);
    if (typeof body.artist === "string") this.artist = body.artist.slice(0, 80);
    for (const o of Array.isArray(body.offers) ? body.offers : []) {
      const p = this.peers.get(String(o?.id));
      if (p && typeof o.sdp === "string" && o.sdp.length <= MAX_SDP) {
        p.offer = o.sdp;
        p.answer = null;
        p.n = ++this.offerCount;
      }
    }
    return reply({ peers: [...this.peers].map(([id, p]) => ({ id, ...(p.answer ? { answer: p.answer } : {}) })) });
  }
}

const PATH = /^\/api\/room\/([0-9a-f]{24})\/(host|info|join|poll|answer|leave)$/;

export function parsePath(pathname) {
  const m = PATH.exec(pathname);
  return m && { room: m[1], action: m[2] };
}
