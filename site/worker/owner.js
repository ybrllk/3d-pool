// The owner's side. The password is a secret set in Cloudflare; without one nobody gets in.
import { answer, fail, fromHere, json, hex, seal, sent, visitor } from "./http.js";
import { paused, used } from "./wall.js";

const COOKIE = "__Host-owner", DAYS_30 = 30 * 86_400, WAIT = 15 * 60_000;

const same = (a, b) => a.length === b.length && crypto.subtle.timingSafeEqual(a, b);
const sealed = (env, until) => seal(env.OWNER_PASSWORD, `owner until ${until}`);

async function signIn(request, env) {
    const password = (await sent(request, 2000))?.password;
    if (!env.OWNER_PASSWORD || typeof password !== "string") return fail("password", 401);
    const who = await visitor(request, env), now = Date.now();
    try { // Counted before the password is looked at, so guesses sent together are counted too
        await env.DB.prepare("INSERT INTO tries VALUES (?1, ?2, (SELECT count(*) + 1 FROM tries WHERE who = ?1 AND at > ?3))").bind(who, now, now - WAIT).run();
    } catch (error) {
        if (/constraint failed: wait/.test(String(error))) return fail("wait", 429);
        throw error;
    }
    if (!same(await seal("password", password), await seal("password", env.OWNER_PASSWORD))) return fail("password", 401);
    await env.DB.prepare("DELETE FROM tries WHERE who = ?").bind(who).run();
    const until = now + DAYS_30 * 1000;
    return json({}, 200, { "Set-Cookie": `${COOKIE}=${until}.${hex(await sealed(env, until))}; HttpOnly; Secure; SameSite=Strict; Path=/; Max-Age=${DAYS_30}` });
}

async function signedIn(request, env) {
    const [, until, mark] = new RegExp(`(?:^|; )${COOKIE}=(\\d{13})\\.([0-9a-f]{64})(?:;|$)`).exec(request.headers.get("Cookie") ?? "") ?? [];
    return Boolean(env.OWNER_PASSWORD && until && Number(until) > Date.now() && same(new TextEncoder().encode(mark), new TextEncoder().encode(hex(await sealed(env, until)))));
}

export async function owner(request, env, path) {
    const { method } = request;
    if (method !== "GET" && !fromHere(request)) return fail("origin", 403);
    if (method === "POST" && path === "in") return signIn(request, env);
    if (!(await signedIn(request, env))) return fail("password", 401);

    if (method === "GET" && path === "state") {
        const { results, meta } = await env.DB.prepare("SELECT * FROM testers ORDER BY first, id").run();
        return json({ paused: await paused(env), used: used(env, meta), testers: results });
    }
    if (method === "POST" && path === "pause") {
        const stop = (await sent(request, 2000))?.paused === true;
        await env.DB.prepare(stop ? "INSERT OR REPLACE INTO notes VALUES ('paused', '1', 0)" : "DELETE FROM notes WHERE key = 'paused'").run();
        return json({ paused: stop });
    }
    const [, table, id] = /^(comments|testers)\/(\d{1,15})$/.exec(path) ?? [];
    if (method === "DELETE" && table) {
        await env.DB.batch([
            env.DB.prepare(`DELETE FROM ${table} WHERE id = ?`).bind(Number(id)),
            ...(table === "comments" ? [env.DB.prepare("DELETE FROM pictures WHERE id = ?").bind(Number(id))] : []),
        ]);
        return json({});
    }
    return answer("", 404);
}
