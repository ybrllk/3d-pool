import assert from "node:assert/strict";
import { createHmac } from "node:crypto";
import { after, before, beforeEach, test } from "node:test";
import { PASSWORD, post, start, webp } from "./setup.js";

let site;
before(async () => { site = await start(); });
after(() => site.stop());
beforeEach(() => site.db.batch(["comments", "pictures", "testers", "posts", "notes", "tries"].map((t) => site.db.prepare(`DELETE FROM ${t}`))));

const signIn = async (password = PASSWORD, more) => {
    const r = await site.send("/api/owner/in", { password }, more);
    return { status: r.status, error: (await r.json()).error, set: r.headers.get("set-cookie"), cookie: (r.headers.get("set-cookie") ?? "").split(";")[0] };
};
const routes = [["GET", "/api/owner/state"], ["POST", "/api/owner/pause"], ["DELETE", "/api/owner/comments/1"], ["DELETE", "/api/owner/testers/1"]];
const as = (cookie, method, path, body) => site.ask(path, { method, body, headers: { origin: site.url, cookie } });

test("every part is shut without the sign-in, with a changed one and with an old one", async () => {
    const { cookie } = await signIn();
    const [name, value] = cookie.split("="), [until, seal] = value.split(".");
    const over = Date.now() - 1, old = `${name}=${over}.${createHmac("sha256", PASSWORD).update(`owner until ${over}`).digest("hex")}`;
    for (const bad of ["", `${name}=`, `${name}=${+until + 1}.${seal}`, `${name}=${until}.${"0".repeat(seal.length)}`, old, `${name}=${until}`])
        for (const [method, path] of routes) assert.equal((await as(bad, method, path, method === "POST" ? "{}" : undefined)).status, 401, `${bad} ${path}`);
    assert.equal((await as(cookie, "GET", "/api/owner/state")).status, 200);
    assert.equal((await as(`other=1; ${cookie}; more=2`, "GET", "/api/owner/state")).status, 200);
});

test("the sign-in stays in that browser for 30 days, out of reach of page code", async () => {
    const { set } = await signIn();
    for (const part of [/^__Host-/, /HttpOnly/, /Secure/, /SameSite=Strict/, /Path=\//, /Max-Age=2592000/]) assert.match(set, part);
});

test("5 wrong passwords: wait 15 minutes, also with the right one", async () => {
    const all = await Promise.all(Array.from({ length: 8 }, () => signIn("wrong")));
    assert.deepEqual(all.map((a) => a.error).sort(), ["password", "password", "password", "password", "password", "wait", "wait", "wait"]);
    assert.deepEqual((({ status, error, set }) => ({ status, error, set }))(await signIn()), { status: 429, error: "wait", set: null });
    assert.equal((await signIn(PASSWORD, { from: "5.6.7.8" })).status, 200);
    await site.later(15 * 60_000 + 1);
    assert.equal((await signIn()).status, 200);
});

test("the right password clears the wrong ones", async () => {
    for (let i = 0; i < 4; ++i) await signIn("wrong");
    await signIn();
    for (let i = 0; i < 5; ++i) assert.equal((await signIn("wrong")).error, "password");
});

test("no password set: nobody gets in", async () => {
    for (const OWNER_PASSWORD of ["", null]) {
        const open = await start({ bindings: { OWNER_PASSWORD } });
        for (const password of ["", undefined, null, "undefined"]) assert.equal((await open.send("/api/owner/in", { password })).status, 401);
        assert.equal((await open.ask("/api/owner/state")).status, 401);
        await open.stop();
    }
});

test("a new password signs everyone out", async () => {
    const { cookie } = await signIn();
    const changed = await start({ bindings: { OWNER_PASSWORD: "another one" } });
    assert.equal((await changed.ask("/api/owner/state", { headers: { cookie } })).status, 401);
    await changed.stop();
});

test("another site's page cannot act for the owner", async () => {
    const { cookie } = await signIn();
    for (const [method, path] of routes.slice(1))
        assert.equal((await site.ask(path, { method, body: method === "POST" ? "{}" : undefined, headers: { origin: "https://elsewhere.example", cookie } })).status, 403);
});

test("the list of testers, pausing, how full it is", async () => {
    await site.send("/api/comments", post({ email: "one@example.com", name: "One" }));
    await site.send("/api/comments", post({ email: "two@example.com", name: "" }));
    await site.send("/api/comments", post({ email: "one@example.com", name: "" }));
    const { cookie } = await signIn();
    const state = async () => (await as(cookie, "GET", "/api/owner/state")).json();
    const now = await state();
    assert.equal(now.paused, false);
    assert.ok(now.used > 0 && now.used < 0.01);
    assert.deepEqual(now.testers.map((t) => [t.email, t.name, t.comments]), [["one@example.com", "One", 2], ["two@example.com", "", 1]]);
    assert.ok(now.testers[0].last >= now.testers[0].first && Date.now() - now.testers[0].first < 60_000);
    assert.equal((await as(cookie, "POST", "/api/owner/pause", '{"paused":true}')).status, 200);
    assert.equal((await state()).paused, true);
    assert.equal((await site.send("/api/comments", post())).status, 403);
    await as(cookie, "POST", "/api/owner/pause", '{"paused":false}');
    assert.equal((await site.send("/api/comments", post())).status, 201);
});

test("deleting a comment keeps the tester; deleting a tester keeps the comments", async () => {
    const { comment } = await (await site.send("/api/comments", post({ picture: { data: webp(), w: 4, h: 4 } }))).json();
    const { cookie } = await signIn();
    const testers = async () => (await (await as(cookie, "GET", "/api/owner/state")).json()).testers;
    assert.equal((await as(cookie, "DELETE", `/api/owner/comments/${comment.id}`)).status, 200);
    assert.equal((await site.ask(`/picture/${comment.id}`)).status, 404);
    assert.equal((await (await site.ask("/api/wall")).json()).comments.length, 0);
    const [tester] = await testers();
    assert.equal(tester.comments, 1);
    await site.send("/api/comments", post({ email: "stays@example.com" }));
    await as(cookie, "DELETE", `/api/owner/testers/${tester.id}`);
    assert.deepEqual((await testers()).map((t) => t.email), ["stays@example.com"]);
    assert.equal((await (await site.ask("/api/wall")).json()).comments.length, 1);
});
