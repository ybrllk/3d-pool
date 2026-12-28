// The wall: comments with their pictures, and posting. An email goes to the testers' table and is never read here again.
import { answer, fail, fromHere, json, sent, visitor } from "./http.js";
import { newest } from "./release.js";

const AT_ONCE = 24;
const PICTURE = 400 * 1024, SIDE = 1600;
const HOUR = 3_600_000, DAY = 24 * HOUR;
const EMAIL = /^[^\s@<>()[\],;:"\\]+@[^\s@<>()[\],;:"\\.]+(\.[^\s@<>()[\],;:"\\.]+)+$/;
const ANY_EMAIL = /[\w.+%'-]+@[\w-]+(\.[\w-]+)+/g; // Only the letters of an address: Chinese puts no space around it

/** How full the free 500 MB are, 0 to 1. Pictures are taken up to 0.9. */
export const used = (env, meta) => meta.size_after / (env.ROOM ?? 500_000_000);

export const paused = async (env) => Boolean(await env.DB.prepare("SELECT 1 FROM notes WHERE key = 'paused'").first());

const shown = (c) => ({ id: c.id, name: c.name, text: c.text, version: c.version, picture: c.width ? [c.width, c.height] : null });

export async function wall(url, env) {
    const before = Number(url.searchParams.get("before")) || Number.MAX_SAFE_INTEGER;
    const { results, meta } = await env.DB.prepare("SELECT * FROM comments WHERE id < ? ORDER BY id DESC LIMIT ?").bind(before, AT_ONCE + 1).run();
    return json({ paused: await paused(env), pictures: used(env, meta) < 0.9, more: results.length > AT_ONCE, comments: results.slice(0, AT_ONCE).map(shown) });
}

export async function picture(id, env) {
    const p = await env.DB.prepare("SELECT type, data FROM pictures WHERE id = ?").bind(id).first();
    if (!p) return answer("", 404);
    return answer(Uint8Array.fromBase64(p.data), 200, {
        "Content-Type": p.type,
        "Cache-Control": "private, max-age=86400",
        "Content-Security-Policy": "default-src 'none'; sandbox",
    });
}

/** Without characters that turn the line round, hide, or pile up over the lines above. */
const plain = (x) => (typeof x === "string" ? x : "").replace(/\r\n?/g, "\n")
    .replace(/[\0-\x08\x0b-\x1f\x7f-\x9f\u200e\u200f\u202a-\u202e\u2060-\u2069\ufeff]/g, "").replace(/(\p{M}{3})\p{M}+/gu, "$1");

/** {type, data} of a WebP or JPEG, by what is in it; else the name of what is wrong. */
function readPicture({ data, w, h }) {
    if (typeof data !== "string" || data.length % 4 || !/^[A-Za-z0-9+/]{32,}={0,2}$/.test(data)) return "picture";
    if ((data.length / 4) * 3 - (data.match(/=*$/)[0].length) > PICTURE) return "big";
    if (![w, h].every((x) => Number.isInteger(x) && x >= 1 && x <= SIDE)) return "picture";
    const start = atob(data.slice(0, 16));
    if (start.startsWith("\xff\xd8\xff")) return { type: "image/jpeg", data };
    if (start.startsWith("RIFF") && start.slice(8) === "WEBP") return { type: "image/webp", data };
    return "picture";
}

export async function comment(request, env) {
    if (!fromHere(request)) return fail("origin", 403);
    const form = await sent(request);
    if (form === "big") return fail("big");
    if (!form) return fail("text");
    if (form.site) return json({ comment: null }, 201); // The field that people never see

    const text = plain(form.text).trim().replace(/\n{3,}/g, "\n\n");
    if (!text || [...text].length > 500 || typeof form.key !== "string" || !/^[\w-]{16,64}$/.test(form.key)) return fail("text");
    const email = typeof form.email === "string" ? form.email.trim() : "";
    if (email.length > 254 || !EMAIL.test(email)) return fail("email");
    const typed = plain(form.name).replace(/\s+/g, " ").trim();
    const name = typed.includes("@") ? "" : [...typed].slice(0, 24).join("").trim(); // Browsers like to fill in the address here
    const safe = text.replaceAll(email, "•••").replace(ANY_EMAIL, "•••");
    const image = form.picture ? readPicture(form.picture) : form.picture === undefined ? null : "picture";
    if (typeof image === "string") return fail(image);

    const { results, meta } = await env.DB.prepare("SELECT 1 FROM notes WHERE key = 'paused'").run();
    if (results.length) return fail("paused", 403);
    if (image && used(env, meta) >= 0.9) return fail("room", 507);

    const [who, version, now] = [await visitor(request, env), (await newest(env))?.number ?? 0, Date.now()];
    const { w = null, h = null } = image ? form.picture : {};
    try {
        const done = await env.DB.batch([ // All of it or nothing; the table itself refuses the 6th in an hour and the 201st in a day
            env.DB.prepare(
                `INSERT INTO posts (form, who, at, in_hour, in_day) VALUES (?1, ?2, ?3,
                    (SELECT count(*) + 1 FROM posts WHERE who = ?2 AND at > ?4), (SELECT count(*) + 1 FROM posts WHERE at > ?5))`,
            ).bind(form.key, who, now, now - HOUR, now - DAY),
            env.DB.prepare("INSERT INTO comments (at, name, text, version, width, height) VALUES (?, ?, ?, ?, ?, ?) RETURNING *").bind(now, name, safe, version, w, h),
            env.DB.prepare("UPDATE posts SET comment = last_insert_rowid() WHERE form = ?").bind(form.key),
            ...(image ? [env.DB.prepare("INSERT INTO pictures (id, type, data) VALUES (last_insert_rowid(), ?, ?)").bind(image.type, image.data)] : []),
            env.DB.prepare(
                `INSERT INTO testers (email, name, comments, first, last) VALUES (?1, ?2, 1, ?3, ?3)
                    ON CONFLICT (email) DO UPDATE SET comments = comments + 1, last = ?3, name = CASE ?2 WHEN '' THEN name ELSE ?2 END`,
            ).bind(email, name, now),
        ]);
        return json({ comment: shown(done[1].results[0]) }, 201);
    } catch (error) {
        const same = await env.DB.prepare("SELECT c.* FROM posts p LEFT JOIN comments c ON c.id = p.comment WHERE p.form = ?").bind(form.key).first();
        if (same) return json({ comment: same.id ? shown(same) : null }, 201);
        const limit = /constraint failed: (hour|day)\b/.exec(String(error));
        if (limit) return fail(limit[1], 429);
        throw error;
    }
}

/** Every hour: forget who posted what, a day later. */
export const tidy = (env) => env.DB.batch([
    env.DB.prepare("DELETE FROM posts WHERE at < ?").bind(Date.now() - DAY),
    env.DB.prepare("DELETE FROM tries WHERE at < ?").bind(Date.now() - DAY),
]);
