import assert from "node:assert/strict";
import { after, before, beforeEach, test } from "node:test";
import { jpeg, post, start, version, webp } from "./setup.js";

let site;
before(async () => { site = await start(); });
after(() => site.stop());
beforeEach(() => site.db.batch(["comments", "pictures", "testers", "posts", "notes"].map((t) => site.db.prepare(`DELETE FROM ${t}`))));

const wall = async (query = "") => (await site.ask("/api/wall" + query)).json();
const fails = async (body, error, status = 400, more) => {
    const r = await site.send("/api/comments", body, more);
    assert.deepEqual(await r.json(), { error });
    assert.equal(r.status, status, error);
};
const rows = async (table) => (await site.db.prepare(`SELECT count(*) n FROM ${table}`).first()).n;

test("a comment is on the wall at once, newest first, with the version it was written about", async () => {
    const r = await site.send("/api/comments", post({ picture: { data: webp(), w: 1600, h: 900 } }));
    assert.equal(r.status, 201);
    const { comment } = await r.json();
    assert.deepEqual(comment, { id: comment.id, name: "Side spin", text: "Nice break", version: 12, picture: [1600, 900] });
    await site.send("/api/comments", post({ text: "Second", name: " " }));
    assert.deepEqual(await wall(), { paused: false, pictures: true, more: false, comments: [{ id: comment.id + 1, name: "", text: "Second", version: 12, picture: null }, comment] });
    const picture = await site.ask(`/picture/${comment.id}`);
    assert.equal(picture.headers.get("content-type"), "image/webp");
    assert.match(picture.headers.get("content-security-policy"), /sandbox/);
    assert.equal(Buffer.from(await picture.arrayBuffer()).toString("base64"), webp());
    assert.equal((await site.ask(`/picture/${comment.id + 1}`)).status, 404);
});

test("no version out yet, or GitHub away: comments still work", async () => {
    site.github.newest = null;
    assert.equal((await (await site.send("/api/comments", post())).json()).comment.version, 0);
    site.github.newest = version(12);
});

test("24 at a time", async () => {
    await site.db.batch(Array.from({ length: 50 }, (_, i) => site.db.prepare("INSERT INTO comments (at, name, text, version) VALUES (0, '', ?, 1)").bind(`c${i}`)));
    const first = await wall(), second = await wall(`?before=${first.comments.at(-1).id}`), third = await wall(`?before=${second.comments.at(-1).id}`);
    assert.deepEqual([first, second, third].map((w) => [w.comments.length, w.more]), [[24, true], [24, true], [2, false]]);
    assert.equal(new Set([first, second, third].flatMap((w) => w.comments.map((c) => c.id))).size, 50);
    assert.equal((await wall("?before=abc")).comments.length, 24);
});

test("what is needed, and how long it may be", async () => {
    const ok = async (more) => { // From a new address each time, so only the length counts
        const r = await site.send("/api/comments", post(more), { from: `9.9.9.${Math.floor(Math.random() * 250)}` });
        assert.equal(r.status, 201, JSON.stringify(more).slice(0, 60));
        return (await r.json()).comment;
    };
    assert.equal((await ok({ text: "🎱".repeat(500) })).text, "🎱".repeat(500));
    assert.equal((await ok({ name: "球".repeat(24) })).name, "球".repeat(24));
    await ok({ email: `${"a".repeat(64)}@${"b".repeat(185)}.com` });
    await fails(post({ text: "x".repeat(501) }), "text");
    await fails(post({ text: " \n " }), "text");
    await fails(post({ text: undefined }), "text");
    await fails(post({ text: ["x"] }), "text");
    for (const email of ["", "x", "x@y", "x y@z.com", "x@@z.com", "x@z..com", "<x@z.com>", "a@b.com,c@d.com", `${"a".repeat(251)}@b.com`, null, {}]) await fails(post({ email }), "email");
    assert.equal((await ok({ name: "n".repeat(30) })).name, "n".repeat(24));
    assert.equal((await ok({ name: 5 })).name, "");
});

test("page code stays text, and characters that would upset the page are taken out", async () => {
    const text = "<script>alert(1)</script> & \"quotes\" https://example.com";
    assert.equal((await (await site.send("/api/comments", post({ text }))).json()).comment.text, text);
    const odd = (await (await site.send("/api/comments", post({ text: "a\0b\u202Ec\n\n\n\n\nd z" + "\u0301".repeat(40), name: "x\ny" }))).json()).comment;
    assert.equal(odd.text, "abc\n\nd z" + "\u0301".repeat(3));
    assert.equal(odd.name, "x y");
});

test("an address is never in anything the public can load", async () => {
    const all = [];
    const keep = async (r) => all.push(await r.text(), JSON.stringify([...r.headers]));
    await keep(await site.send("/api/comments", post({ email: "secret.person@example.com", name: "secret.person@example.com", text: "Mail Secret.Person@example.com please" })));
    await keep(await site.send("/api/comments", post({ email: "secret.person@example.com" })));
    await keep(await site.ask("/api/wall"));
    await keep(await site.ask("/picture/1"));
    await keep(await site.ask("/api/owner/state"));
    await keep(await site.ask("/"));
    assert.doesNotMatch(all.join(), /secret\.person|example\.com/i);
    assert.deepEqual(await site.db.prepare("SELECT email, name, comments FROM testers").first(), { email: "secret.person@example.com", name: "Side spin", comments: 2 });
});

test("only the address goes from a comment, whatever stands around it", async () => {
    for (const [text, left, email] of [
        ["开球很棒，但是白球太快。联系我barry@qq.com，谢谢大家", "开球很棒，但是白球太快。联系我•••，谢谢大家"],
        ["Mail x.y+z@mail.example.co.uk!", "Mail •••!"],
        ["我是李雷@例子.中国。球很好", "我是•••。球很好", "李雷@例子.中国"],
        ["See you @home, 5@7", "See you @home, 5@7"],
    ]) {
        const { comment } = await (await site.send("/api/comments", post({ text, ...(email && { email }) }))).json();
        assert.equal(comment.text, left);
    }
});

test("one tester, however the address is written", async () => {
    for (const email of ["A.b@Example.com", " a.B@example.com "]) await site.send("/api/comments", post({ email }));
    assert.equal(await rows("testers"), 1);
});

test("the same form twice is one comment, also at the same time", async () => {
    const form = post();
    const both = await Promise.all([site.send("/api/comments", form), site.send("/api/comments", form)]);
    const [a, b] = await Promise.all(both.map((r) => r.json()));
    assert.deepEqual(both.map((r) => r.status), [201, 201]);
    assert.deepEqual(a, b);
    assert.equal(await rows("comments"), 1);
    assert.equal((await site.db.prepare("SELECT comments FROM testers").first()).comments, 1);
    await fails(post({ key: "short" }), "text");
});

test("pictures: WebP or JPEG by what is in them, up to 400 KB", async () => {
    const picture = (data, w = 10, h = 10) => post({ picture: { data, w, h } });
    assert.equal((await site.send("/api/comments", picture(jpeg()))).status, 201);
    assert.equal((await site.send("/api/comments", picture(webp(400 * 1024), 1600, 1600))).status, 201);
    await fails(picture(webp(400 * 1024 + 1)), "big");
    await fails(picture("A".repeat(3_000_000)), "big");
    const png = Buffer.from("\x89PNG\r\n\x1a\n0000000000", "latin1").toString("base64"), page = Buffer.from("<html><script>alert(1)</script>").toString("base64");
    for (const data of [png, page, "", "!!!!", webp() + "=x", 5, null]) await fails(picture(data), "picture");
    for (const [w, h] of [[0, 10], [1601, 10], [10, 1.5], ["10", 10], [10, null]]) await fails(picture(webp(), w, h), "picture");
    assert.equal(await rows("comments"), 2);
    assert.equal(await rows("pictures"), 2);
});

test("5 in an hour from one visitor, also when they come together", async () => {
    const many = await Promise.all(Array.from({ length: 9 }, () => site.send("/api/comments", post())));
    assert.deepEqual(many.map((r) => r.status).sort(), [201, 201, 201, 201, 201, 429, 429, 429, 429]);
    await fails(post(), "hour", 429);
    assert.equal((await site.send("/api/comments", post(), { from: "5.6.7.8" })).status, 201);
    await site.later(3_600_001);
    assert.equal((await site.send("/api/comments", post())).status, 201);
});

test("one home on the newer kind of address is one visitor", async () => {
    for (let i = 1; i <= 5; ++i) await site.send("/api/comments", post(), { from: `2001:db8:1:2::${i}` });
    await fails(post(), "hour", 429, { from: "2001:db8:1:2:ffff::9" });
    assert.equal((await site.send("/api/comments", post(), { from: "2001:db8:1:3::1" })).status, 201);
});

test("200 a day in all", async () => {
    const now = Date.now();
    await site.db.batch(Array.from({ length: 199 }, (_, i) => site.db.prepare("INSERT INTO posts VALUES (?, ?, ?, 1, 1, 1)").bind(`old${i}`, `w${i}`, now - 7_200_000)));
    assert.equal((await site.send("/api/comments", post())).status, 201);
    await fails(post(), "day", 429);
    await site.later(86_400_000 - 7_000_000);
    assert.equal((await site.send("/api/comments", post())).status, 201);
});

test("the hourly tidy-up forgets addresses after a day, and only then", async () => {
    await site.send("/api/comments", post());
    assert.doesNotMatch(JSON.stringify((await site.db.prepare("SELECT * FROM posts").all()).results), /1\.2\.3\.4/);
    const tidy = async () => (await site.mf.getWorker()).scheduled({ cron: "7 * * * *" });
    await site.later(86_000_000);
    await tidy();
    assert.equal(await rows("posts"), 1);
    await site.later(500_000);
    await tidy();
    assert.equal(await rows("posts"), 0);
    assert.equal(await rows("comments"), 1);
});

test("a robot that fills in everything believes it worked", async () => {
    const r = await site.send("/api/comments", post({ site: "http://spam.example" }));
    assert.equal(r.status, 201);
    assert.deepEqual([await rows("comments"), await rows("testers")], [0, 0]);
});

test("only this site's own page can post", async () => {
    for (const origin of ["https://elsewhere.example", "null", ""]) await fails(post(), "origin", 403, { headers: { origin } });
    assert.equal((await site.ask("/api/comments", { method: "POST", body: "{}" })).status, 403);
    assert.equal((await site.send("/api/comments", null)).status, 400);
    assert.equal((await site.ask("/api/comments", { method: "POST", body: "{", headers: { origin: site.url } })).status, 400);
});

test("while paused nothing is taken", async () => {
    await site.db.prepare("INSERT INTO notes VALUES ('paused', '1', 0)").run();
    await fails(post(), "paused", 403);
    assert.equal((await wall()).paused, true);
});

test("nearly full: words still, pictures no more", async () => {
    const full = await start({ bindings: { ROOM: 1000 } });
    assert.equal((await (await full.ask("/api/wall")).json()).pictures, false);
    const r = await full.send("/api/comments", post({ picture: { data: webp(), w: 1, h: 1 } }));
    assert.deepEqual([r.status, await r.json()], [507, { error: "room" }]);
    assert.equal((await full.send("/api/comments", post())).status, 201);
    await full.stop();
});
