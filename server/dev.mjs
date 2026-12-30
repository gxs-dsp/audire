// Servidor local para testar sem Cloudflare:  node server/dev.mjs
import { createServer } from "node:http";
import { readFile } from "node:fs/promises";
import { Room, parsePath } from "./room.js";

const rooms = new Map();
const port = Number(process.env.PORT || 8787);

createServer(async (req, res) => {
  const send = (status, type, data) =>
    res.writeHead(status, { "Content-Type": type, "Cache-Control": "no-store" }).end(data);
  const { pathname } = new URL(req.url, "http://x");
  if (req.method === "GET" && pathname === "/")
    return send(200, "text/html; charset=utf-8", await readFile(new URL("./public/index.html", import.meta.url)));
  const font = /^\/fonts\/([\w-]+\.woff2)$/.exec(pathname);
  if (req.method === "GET" && font) {
    const data = await readFile(new URL(`./public/fonts/${font[1]}`, import.meta.url)).catch(() => null);
    return data ? send(200, "font/woff2", data) : send(404, "text/plain", "");
  }
  const path = parsePath(pathname);
  if (!path || req.method !== "POST") return send(404, "application/json", "{}");
  let text = "";
  for await (const chunk of req) text += chunk;
  try {
    if (!rooms.has(path.room)) rooms.set(path.room, new Room());
    const r = await rooms.get(path.room).handle(path.room, path.action, JSON.parse(text || "{}"));
    send(r.status, "application/json", JSON.stringify(r.body));
  } catch {
    send(400, "application/json", "{}");
  }
}).listen(port, () => console.log(`http://localhost:${port}`));
