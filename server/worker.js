import { DurableObject } from "cloudflare:workers";
import { Room, parsePath } from "./room.js";

const json = (body, status = 200) =>
  Response.json(body, { status, headers: { "Cache-Control": "no-store" } });

export class RoomObject extends DurableObject {
  room = new Room();

  async fetch(request) {
    const { room, action } = parsePath(new URL(request.url).pathname);
    const text = await request.text();
    if (text.length > 400_000) return json({ error: "size" }, 413);
    let body;
    try {
      body = JSON.parse(text || "{}");
    } catch {
      body = null;
    }
    if (body === null || typeof body !== "object") return json({ error: "json" }, 400);
    const r = await this.room.handle(room, action, body);
    return json(r.body, r.status);
  }
}

export default {
  async fetch(request, env) {
    const path = parsePath(new URL(request.url).pathname);
    if (!path) return json({ error: "not found" }, 404);
    if (request.method !== "POST") return json({ error: "method" }, 405);
    return env.ROOMS.get(env.ROOMS.idFromName(path.room)).fetch(request);
  },
};
