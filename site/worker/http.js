// What every answer has in common. public/_headers says the same for the page files.
const SAFE = {
    "Content-Security-Policy":
        "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' blob: data:; font-src 'self'; connect-src 'self'; form-action 'self'; base-uri 'none'; frame-ancestors 'none'",
    "X-Robots-Tag": "noindex, nofollow",
    "Strict-Transport-Security": "max-age=31536000",
    "X-Content-Type-Options": "nosniff",
    "Referrer-Policy": "same-origin",
    "Cache-Control": "no-store",
};

export const answer = (body, status = 200, headers = {}) => new Response(body, { status, headers: { ...SAFE, ...headers } });
export const json = (data, status = 200, headers = {}) => answer(JSON.stringify(data), status, { "Content-Type": "application/json", ...headers });
export const fail = (error, status = 400) => json({ error }, status);

/** Only a page of this site may change anything. */
export const fromHere = (request) => request.headers.get("Origin") === new URL(request.url).origin;

/** What was sent, as an object; null when it is not one. "big": more than a comment with its picture can be. */
export async function sent(request, most = 700_000) {
    if (Number(request.headers.get("Content-Length")) > 5_000_000) return "big"; // Not even read
    const text = await request.text();
    if (text.length > most) return "big";
    try {
        const data = JSON.parse(text);
        return data && typeof data === "object" ? data : null;
    } catch {
        return null;
    }
}

export async function seal(secret, text) {
    const key = await crypto.subtle.importKey("raw", new TextEncoder().encode(secret), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
    return new Uint8Array(await crypto.subtle.sign("HMAC", key, new TextEncoder().encode(text)));
}
export const hex = (bytes) => [...bytes].map((b) => b.toString(16).padStart(2, "0")).join("");

/** The visitor, scrambled, so that the tables never hold an address. One home with the newer kind of address is one visitor. */
export async function visitor(request, env) {
    let from = request.headers.get("CF-Connecting-IP") ?? "";
    if (from.includes(":")) {
        const [left, right = ""] = from.split("::").map((half) => half.split(":").filter(Boolean));
        from = [...left, ...Array(Math.max(0, 8 - left.length - right.length)).fill("0"), ...right].slice(0, 4).join(":");
    }
    const [, salt] = await env.DB.batch([
        env.DB.prepare("INSERT OR IGNORE INTO notes VALUES ('salt', ?, 0)").bind(hex(crypto.getRandomValues(new Uint8Array(32)))),
        env.DB.prepare("SELECT value FROM notes WHERE key = 'salt'"),
    ]);
    return hex(await seal(salt.results[0].value, from));
}
