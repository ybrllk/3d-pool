// The newest version of the game, passed on from the public files of its GitHub release: testers need no account there.
import { answer, json } from "./http.js";

const FILES = "https://github.com/ybrllk/3d-pool/releases";
const FRESH = 60_000; // GitHub is asked at most once a minute

/** The same rules as the game's own (src/app/update/release.cpp). */
function read(text) {
    try {
        if (text.length > 1024) return null;
        const { number, size, sha256 } = JSON.parse(text);
        const whole = (x, most) => Number.isInteger(x) && x >= 1 && x <= most;
        return whole(number, 999_999) && whole(size, 300 * 1024 * 1024) && /^[0-9a-f]{64}$/.test(sha256) ? { number, size, sha256 } : null;
    } catch {
        return null;
    }
}

/** {number, size, sha256}; the last one known when GitHub does not answer; null when none ever was. */
export async function newest(env) {
    const now = Date.now();
    const known = await env.DB.prepare("SELECT value, at FROM notes WHERE key = 'version'").first().catch(() => null);
    if (known && now - known.at < FRESH) return read(known.value);
    let text = "";
    try { // The game waits 5 seconds in all
        const r = await fetch(`${FILES}/latest/download/version.json`, { signal: AbortSignal.timeout(3500) });
        if (r.ok) text = await r.text();
    } catch {}
    const value = read(text) ? text : (known?.value ?? "");
    await env.DB.prepare("INSERT OR REPLACE INTO notes VALUES ('version', ?, ?)").bind(value, now).run().catch(() => {});
    return read(value);
}

export async function version(env) {
    const v = await newest(env);
    return v ? json(v) : json({ error: "again" }, 503);
}

export async function download(request, env, number) {
    if (!number) {
        const v = await newest(env);
        return v ? answer(null, 302, { Location: `/download/${v.number}` }) : again(request);
    }
    const file = await fetch(`${FILES}/download/playtest-${number}/Black.Eight.exe`, { method: request.method }).catch(() => null);
    if (!file?.ok) return again(request);
    const length = file.headers.get("Content-Length");
    return answer(file.body, 200, {
        "Content-Type": "application/octet-stream",
        "Content-Disposition": 'attachment; filename="Black Eight.exe"',
        ...(length && { "Content-Length": length }),
    });
}

function again(request) {
    const zh = /^zh/i.test(request.headers.get("Accept-Language") ?? "");
    const [lang, words] = zh ? ["zh-CN", "请稍后再试"] : ["en", "Try again in a minute"];
    return answer(
        `<!doctype html><html lang="${lang}"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Black Eight</title>` +
            `<link rel="icon" href="/icon.svg"><link rel="stylesheet" href="/site.css"><body class="again"><a class="white" href="/download">${words}</a>`,
        503,
        { "Content-Type": "text/html; charset=utf-8" },
    );
}
