import assert from "node:assert/strict";
import { after, before, beforeEach, test } from "node:test";
import { madeUpGithub, start, version } from "./setup.js";

let site;
before(async () => { site = await start(); });
after(() => site.stop());
beforeEach(async () => {
    await site.db.exec("DELETE FROM notes");
    Object.assign(site.github, { newest: version(12), down: false, asked: [] });
});

test("the newest version's three values", async () => {
    const r = await site.ask("/version");
    assert.equal(r.status, 200);
    assert.deepEqual(await r.json(), version(12));
    assert.equal(r.headers.get("cache-control"), "no-store");
});

test("GitHub is asked once a minute", async () => {
    await site.ask("/version");
    site.github.newest = version(13);
    assert.equal((await (await site.ask("/version")).json()).number, 12);
    assert.equal(site.github.asked.length, 1);
    await site.later(61_000);
    assert.equal((await (await site.ask("/version")).json()).number, 13);
});

test("GitHub does not answer: the last one known, and no rush of questions", async () => {
    await site.ask("/version");
    await site.later(61_000);
    Object.assign(site.github, { down: true, asked: [] });
    for (let i = 0; i < 3; ++i) assert.deepEqual(await (await site.ask("/version")).json(), version(12));
    assert.equal(site.github.asked.length, 1);
});

test("none known yet", async () => {
    site.github.newest = null;
    assert.equal((await site.ask("/version")).status, 503);
    const page = await site.ask("/download");
    assert.equal(page.status, 503);
    assert.match(await page.text(), /Try again in a minute/);
});

test("nonsense is not passed on", async () => {
    for (const bad of ["<html>", "[]", "null", '{"number":13}', JSON.stringify({ ...version(13), number: "13" }), JSON.stringify({ ...version(13), sha256: "x" }),
        JSON.stringify({ ...version(13), size: 0 }), JSON.stringify(version(1_000_000)), `{"x":"${"y".repeat(2000)}"}`]) {
        await site.db.exec("DELETE FROM notes");
        site.github.newest = bad;
        assert.equal((await site.ask("/version")).status, 503, bad.slice(0, 40));
    }
});

test("the download leads to the newest number, and the file comes under its own name", async () => {
    const go = await site.ask("/download");
    assert.equal(go.status, 302);
    assert.equal(go.headers.get("location"), "/download/12");
    assert.equal(go.headers.get("cache-control"), "no-store");
    const file = await site.ask("/download/12");
    assert.equal(file.status, 200);
    assert.equal(file.headers.get("content-disposition"), 'attachment; filename="Black Eight.exe"');
    assert.equal(file.headers.get("content-length"), "3");
    assert.equal(file.headers.get("set-cookie"), null);
    assert.equal(await file.text(), "abc");
});

test("a file that cannot be had says so, in the visitor's language", async () => {
    const en = await site.ask("/download/11");
    assert.equal(en.status, 503);
    assert.match(await en.text(), /Try again in a minute/);
    assert.match(await (await site.ask("/download/11", { headers: { "accept-language": "zh-CN,zh;q=0.9" } })).text(), /请稍后再试/);
    site.github.down = true;
    assert.equal((await site.ask("/download/12")).status, 503);
});

test("only numbers are asked for", async () => {
    for (const bad of ["0", "012", "1000000", "x", "12/..", "-1", "1e3"]) assert.equal((await site.ask(`/download/${bad}`)).status, 404, bad);
    assert.equal(site.github.asked.length, 0);
});

test("a wrong page, a wrong way of asking", async () => {
    assert.equal((await site.ask("/nothing")).status, 404);
    assert.equal((await site.ask("/version", { method: "POST" })).status, 404);
    assert.equal((await site.ask("/version", { method: "HEAD" })).status, 200);
});

test("every answer keeps search engines away and loads nothing from elsewhere", async () => {
    for (const path of ["/", "/owner", "/site.css", "/version", "/download", "/download/12", "/download/5", "/api/wall", "/picture/9", "/nothing"]) {
        const r = await site.ask(path);
        await r.arrayBuffer();
        assert.match(r.headers.get("x-robots-tag") ?? "", /noindex/, path);
        assert.match(r.headers.get("content-security-policy") ?? "", /^default-src 'none'/, path);
        assert.doesNotMatch(r.headers.get("content-security-policy"), /unsafe|http|\*/, path);
        assert.equal(r.headers.get("x-content-type-options"), "nosniff", path);
        assert.equal(r.headers.get("referrer-policy"), "same-origin", path);
    }
});

test("the site still answers when its tables do not", async () => {
    const lost = await start({ github: madeUpGithub() });
    await lost.db.exec("DROP TABLE notes");
    assert.equal((await lost.ask("/version")).status, 200);
    assert.equal((await lost.ask("/api/wall")).status, 500);
    await lost.stop();
});

test("the browser is told to use the secure address only, by pages and answers alike", async () => {
    for (const path of ["/", "/owner", "/version", "/api/wall"]) assert.match((await site.ask(path)).headers.get("strict-transport-security") ?? "", /max-age=31536000/, path);
});
