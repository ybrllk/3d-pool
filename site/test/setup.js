// The whole site on this computer: the real worker, database and page files, with a made-up GitHub.
import { readFile } from "node:fs/promises";
import { convertV4MiniflareOptions, Miniflare, Response } from "miniflare";

const root = new URL("..", import.meta.url).pathname;
export const PASSWORD = "a long password for tests";
export const version = (number, size = 3) => ({ number, size, sha256: "ab".repeat(32) });

/** Answers as GitHub does: the newest version, and its files by number. `github.down`: no answer at all. */
export function madeUpGithub(newest = version(12), file = "abc") {
    const github = { newest, file, down: false, asked: [] };
    github.answer = async (request) => {
        const path = new URL(request.url).pathname;
        github.asked.push(request.url);
        if (github.down) return new Response("no", { status: 502 });
        if (path === "/ybrllk/3d-pool/releases/latest/download/version.json" && github.newest)
            return new Response(typeof github.newest === "string" ? github.newest : JSON.stringify(github.newest));
        if (path === `/ybrllk/3d-pool/releases/download/playtest-${github.newest?.number}/Black.Eight.exe`)
            return new Response(github.file, { headers: { "content-type": "application/octet-stream", "content-length": String(github.file.length), "set-cookie": "a=b" } });
        return new Response("Not Found", { status: 404 });
    };
    return github;
}

export async function start({ github = madeUpGithub(), port = 0, bindings = {} } = {}) {
    const lines = (await readFile(root + "public/_headers", "utf8")).split("\n").slice(1).filter((l) => l.trim());
    const set = Object.fromEntries(lines.map((l) => [l.slice(0, l.indexOf(":")).trim(), l.slice(l.indexOf(":") + 1).trim()]));
    const mf = new Miniflare(convertV4MiniflareOptions({
        port,
        modulesRoot: root + "worker",
        modules: ["index", "http", "owner", "release", "wall"].map((name) => ({ type: "ESModule", path: `${root}worker/${name}.js` })), // The first one is the entry
        compatibilityDate: "2026-12-01",
        d1Databases: ["DB"],
        bindings: { OWNER_PASSWORD: PASSWORD, ...bindings },
        outboundService: github.answer,
        assets: { directory: root + "public", routerConfig: { has_user_worker: true }, assetConfig: { headers: { version: 2, rules: { "/*": { set } } } } },
    }));
    const db = await mf.getD1Database("DB");
    const schema = (await readFile(root + "schema.sql", "utf8")).replace(/--.*$/gm, "");
    await db.batch(schema.split(";").filter((s) => s.trim()).map((s) => db.prepare(s)));
    const url = (await mf.ready).origin;
    const ask = (path, { from = "1.2.3.4", ...init } = {}) =>
        mf.dispatchFetch(url + path, { redirect: "manual", ...init, headers: { "cf-connecting-ip": from, ...init.headers } });
    const send = (path, body, more = {}) =>
        ask(path, { method: "POST", ...more, body: JSON.stringify(body), headers: { origin: url, "content-type": "application/json", ...more.headers } });
    const later = (ms) => // Time passes: every date in the tables moves back
        db.batch(["posts", "tries", "notes"].map((t) => db.prepare(`UPDATE ${t} SET at = at - ?`).bind(ms)));
    return { mf, db, url, ask, send, later, github, stop: () => mf.dispose() };
}

let forms = 0;
export const post = (more = {}) => ({ key: `form-${String(++forms).padStart(12, "0")}`, text: "Nice break", name: "Side spin", email: "tester@example.com", site: "", ...more });

export const webp = (bytes = 40) => Buffer.concat([Buffer.from("RIFF\x20\0\0\0WEBPVP8 ", "latin1"), Buffer.alloc(bytes - 16)]).toString("base64");
export const jpeg = (bytes = 40) => Buffer.concat([Buffer.from([0xff, 0xd8, 0xff, 0xe0]), Buffer.alloc(bytes - 4)]).toString("base64");
