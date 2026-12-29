// The pages in a real browser, against the real worker: node --test test/page.test.js
import assert from "node:assert/strict";
import { after, before, beforeEach, test } from "node:test";
import { readFile } from "node:fs/promises";
import { chromium, devices } from "playwright";
import { asFile } from "../public/js/list.js";
import { PASSWORD, post, start, version } from "./setup.js";

const DESKTOP = { viewport: { width: 1280, height: 800 } }, PHONE = { ...devices["iPhone 13"], defaultBrowserType: undefined };
let site, browser, trouble, contexts;
before(async () => {
    site = await start();
    browser = await chromium.launch(process.env.CHROMIUM ? { executablePath: process.env.CHROMIUM } : {});
});
after(async () => { await browser?.close(); await site?.stop(); });
beforeEach(async () => {
    for (const c of contexts ?? []) await c.close();
    [trouble, contexts] = [[], []];
    await site.db.batch(["comments", "pictures", "testers", "posts", "notes", "tries"].map((t) => site.db.prepare(`DELETE FROM ${t}`)));
    Object.assign(site.github, { newest: version(12), down: false });
});

/** A visitor who has seen the invitation, unless told otherwise. Whatever goes wrong in the page lands in `trouble`. */
async function visit(options = DESKTOP, { path = "/", invited = true, setUp } = {}) {
    const context = await browser.newContext({ locale: "en-GB", ...options });
    contexts.push(context);
    if (invited) await context.addInitScript(() => localStorage.setItem("invited", "1"));
    if (setUp) await context.addInitScript(setUp);
    const page = await context.newPage();
    page.on("pageerror", (e) => trouble.push(String(e)));
    page.on("console", (m) => /Content Security|Refused|violat/i.test(m.text()) && trouble.push(m.text()));
    page.on("request", (r) => /^(blob|data):/.test(r.url()) || new URL(r.url()).origin === site.url || trouble.push(`asked elsewhere: ${r.url()}`));
    await page.goto(site.url + path);
    await page.waitForSelector("html.ready");
    return page;
}
const fill = async (page, { text = "Nice break", email = "tester@example.com", name = "Side spin" } = {}) => {
    await page.fill("[name=text]", text);
    await page.fill("[name=email]", email);
    await page.fill("[name=name]", name);
};
const wrong = (page) => page.locator("form .wrong:visible").textContent();
/** A picture as a phone's camera makes it: large, and too busy to shrink well. */
const photo = (page, w, h, type = "image/jpeg") => page.evaluate(async ([w, h, type]) => {
    const c = new OffscreenCanvas(w, h), pen = c.getContext("2d"), noise = new ImageData(512, 512);
    for (let i = 0; i < noise.data.length; i += 65536) crypto.getRandomValues(noise.data.subarray(i, i + 65536));
    const tile = new OffscreenCanvas(512, 512);
    tile.getContext("2d").putImageData(noise, 0, 0);
    pen.fillStyle = pen.createPattern(tile, "repeat");
    pen.fillRect(0, 0, w, h);
    const bytes = new Uint8Array(await (await c.convertToBlob({ type, quality: 0.9 })).arrayBuffer());
    let text = "";
    for (let i = 0; i < bytes.length; i += 32768) text += String.fromCharCode(...bytes.subarray(i, i + 32768));
    return btoa(text);
}, [w, h, type]).then((x) => Buffer.from(x, "base64"));
const fine = () => assert.deepEqual(trouble, []);

test("the invitation comes on the first visit only", async () => {
    const page = await visit(DESKTOP, { invited: false });
    assert.equal(await page.locator(".invite").count(), 1);
    await page.waitForFunction(() => [...document.querySelectorAll(".lines span")].every((s) => s.style.opacity === "1"));
    assert.deepEqual(await page.locator(".lines span").allTextContents(), ["You are", "invited to", "the playtest"]);
    await page.waitForSelector(".invite", { state: "detached", timeout: 7000 });
    await page.reload();
    await page.waitForSelector("html.ready");
    assert.equal(await page.locator(".invite").count(), 0);
    fine();
});

for (const [how, press] of [["key", (p) => p.keyboard.press("Space")], ["click", (p) => p.mouse.click(30, 30)]])
    test(`any ${how} skips the invitation, and does nothing else`, async () => {
        const page = await visit(DESKTOP, { invited: false });
        await page.waitForTimeout(200);
        await press(page);
        await page.waitForSelector(".invite", { state: "detached", timeout: 2000 });
        assert.equal(await page.evaluate(() => scrollY), 0);
        assert.equal(await page.locator(".hero.breaking, .hero.broken").count(), 0);
        fine();
    });

test("with reduced motion the invitation stands still until a click, and nothing flies", async () => {
    const page = await visit({ ...DESKTOP, reducedMotion: "reduce" }, { invited: false });
    await page.waitForTimeout(600);
    assert.deepEqual(await page.locator(".lines span").evaluateAll((all) => all.map((s) => s.style.opacity)), ["1", "1", "1"]);
    await page.mouse.click(30, 30);
    assert.equal(await page.locator(".invite").count(), 0);
    await Promise.all([page.waitForEvent("download"), page.click(".white")]);
    assert.equal(await page.locator(".hero.broken").count(), 1);
    assert.ok(await page.getByText("Run anyway").isVisible());
    fine();
});

test("the white ball downloads the game, breaks the rack, and the photos show the way", async () => {
    const page = await visit();
    await page.waitForSelector(".version .ball");
    assert.equal(await page.locator(".version text").textContent(), "12");
    const home = await page.locator(".white").boundingBox();
    const [download] = await Promise.all([page.waitForEvent("download"), page.click(".white")]);
    assert.equal(download.suggestedFilename(), "Black Eight.exe");
    assert.equal(await readFile(await download.path(), "utf8"), "abc");
    await page.waitForFunction(() => document.querySelector(".white").style.translate.length > 5);
    await page.waitForSelector(".hero.broken", { timeout: 8000 });
    assert.equal(await page.locator(".win").count(), 2);
    await page.mouse.move(5, 5);
    await page.waitForTimeout(250);
    const now = await page.locator(".white").boundingBox();
    for (const side of ["x", "y", "width"]) assert.ok(Math.abs(home[side] - now[side]) < 1, side);
    await Promise.all([page.waitForEvent("download"), page.click(".white")]); // And again, without the rack
    await page.reload();
    assert.ok(await page.locator(".eight").isVisible());
    fine();
});

test("in Edge a third photo comes first", async () => {
    const page = await visit({ ...DESKTOP, userAgent: "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36 Edg/140.0.0.0" });
    await page.click(".white");
    assert.equal(await page.locator(".win").count(), 3);
    assert.ok(await page.getByText("Keep", { exact: true }).isVisible());
    fine();
});

test("in Chrome a photo of its own warning comes first", async () => {
    const chrome = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/158.0.0.0 Safari/537.36";
    for (const [locale, blocked, through] of [["en-US", "Suspicious download blocked", "Download suspicious file"], ["zh-CN", "已阻止可疑下载操作", "下载可疑文件"]]) {
        const page = await visit({ ...DESKTOP, locale, userAgent: chrome });
        await page.click(".white");
        assert.equal(await page.locator(".win").count(), 3);
        const first = page.locator(".win").first();
        assert.ok(await first.getByText(blocked).isVisible());
        const button = first.getByText(through);
        assert.ok(await button.isVisible());
        const [photo, inside] = [await first.boundingBox(), await button.boundingBox()];
        assert.ok(inside.x >= photo.x && inside.x + inside.width <= photo.x + photo.width, "the button's words are cut off");
        fine();
    }
});

test("in a narrow window the ball covers none of the photos", async () => {
    const start = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/158.0.0.0 Safari/537.36";
    for (const userAgent of [start, `${start} Edg/158.0.0.0`]) {
        const page = await visit({ viewport: { width: 520, height: 900 }, userAgent });
        await page.click(".white");
        await page.waitForSelector(".hero.broken", { timeout: 8000 });
        const last = await page.locator(".win").last().boundingBox();
        assert.ok(last.y + last.height <= (await page.locator(".white").boundingBox()).y);
        const title = await page.locator("h1").boundingBox();
        assert.ok((await page.locator(".win").first().boundingBox()).y >= title.y + title.height * 0.9, "over the title");
        fine();
    }
});

test("no version to be had: the page works without its number", async () => {
    site.github.newest = null;
    const page = await visit();
    await page.waitForTimeout(300);
    assert.equal(await page.locator(".version .ball").count(), 0);
    await page.click(".white");
    await page.getByText("Try again in a minute").waitFor();
    fine();
});

test("a phone sends the address to the PC", async () => {
    const page = await visit(PHONE, { setUp: () => { navigator.share = async (x) => { window.shared = x; }; } });
    assert.match(await page.locator(".white .words").textContent(), /Send to.*my PC/);
    await page.tap(".white");
    assert.deepEqual(await page.evaluate(() => window.shared), { title: "Black Eight", url: `${site.url}/` });
    assert.equal(await page.locator(".hero.breaking").count(), 0);
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), "nothing sticks out at the side");
    fine();
});

test("a phone without a share menu copies the address and says so", async () => {
    const page = await visit(PHONE, { setUp: () => {
        Object.defineProperty(navigator, "share", { value: undefined });
        Object.defineProperty(navigator, "clipboard", { value: { writeText: async (x) => { window.copied = x; } } });
    } });
    await page.tap(".white");
    await page.locator(".white .words", { hasText: "copied" }).waitFor();
    assert.equal(await page.evaluate(() => window.copied), `${site.url}/`);
    await page.locator(".white .words", { hasText: "Send to" }).waitFor({ timeout: 4000 });
    fine();
});

test("posting: a click, a 12-megapixel photo, first place on the wall, large and back", async () => {
    await site.send("/api/comments", post({ text: "An older one" }));
    const page = await visit();
    await page.getByText("An older one").waitFor();
    await page.setInputFiles("[type=file]", { name: "IMG.jpg", mimeType: "image/jpeg", buffer: await photo(page, 4000, 3000) });
    await page.waitForSelector(".drop.full", { timeout: 15000 });
    await fill(page);
    await page.click(".post");
    const first = page.locator(".tile", { hasText: "Nice break" });
    await first.waitFor();
    await page.waitForTimeout(800);
    const [form, tile, older] = await Promise.all([page.locator("form.new"), first, page.locator(".tile", { hasText: "An older one" })].map((l) => l.boundingBox()));
    assert.ok(tile.x > form.x && Math.abs(tile.y - form.y) < 2 && older.x > tile.x, "beside the form, before the older one");
    const row = await site.db.prepare("SELECT c.width, c.height, length(p.data) * 3 / 4 AS size FROM comments c JOIN pictures p ON p.id = c.id").first();
    assert.ok(Math.max(row.width, row.height) <= 1600 && Math.abs(row.width / row.height - 4 / 3) < 0.01 && row.size <= 400 * 1024, JSON.stringify(row));
    assert.equal(await page.inputValue("[name=text]"), "");
    assert.equal(await page.locator(".drop.full").count(), 0);

    await page.reload();
    for (const close of [() => page.keyboard.press("Escape"), () => page.click("dialog img"), () => page.goBack()]) {
        await page.click(".tile .open");
        await page.waitForSelector("dialog[open]");
        assert.ok(await page.waitForFunction(() => document.querySelector("dialog img").naturalWidth > 0));
        await close();
        await page.waitForSelector("dialog[open]", { state: "detached" });
        await page.waitForFunction(() => !history.state?.large);
    }
    assert.equal(new URL(page.url()).pathname, "/");
    assert.equal(await page.inputValue("[name=email]"), "tester@example.com");
    assert.equal(await page.inputValue("[name=name]"), "Side spin");
    fine();
});

test("a plain screenshot is made smaller too, a small one stays as it is", async () => {
    const page = await visit();
    const size = (w, h) => page.evaluate(async ([w, h]) => {
        const c = new OffscreenCanvas(w, h);
        c.getContext("2d").fillRect(0, 0, w, h);
        const { shrink } = await import("/js/picture.js"), small = await shrink(await c.convertToBlob());
        return [small.w, small.h];
    }, [w, h]);
    assert.deepEqual(await size(3840, 2160), [1600, 900]);
    assert.deepEqual(await size(800, 450), [800, 450]);
});

test("a picture dropped anywhere, or pasted, or taken away again", async () => {
    const page = await visit();
    const png = [...(await photo(page, 300, 200, "image/png"))];
    const give = (kind) => page.evaluate(([bytes, kind]) => {
        const data = new DataTransfer();
        data.items.add(new File([new Uint8Array(bytes)], "x.png", { type: "image/png" }));
        const event = kind === "paste" ? new ClipboardEvent("paste", { clipboardData: data, bubbles: true, cancelable: true }) : new DragEvent("drop", { dataTransfer: data, bubbles: true, cancelable: true });
        document.querySelector(kind === "paste" ? "[name=text]" : "h1").dispatchEvent(event);
        return event.defaultPrevented;
    }, [png, kind]);
    for (const kind of ["drop", "paste"]) {
        assert.equal(await give(kind), true);
        await page.waitForSelector(".drop.full");
        await page.click(".away");
        assert.equal(await page.locator(".drop.full").count(), 0);
    }
    fine();
});

test("words copied from a table program stay words, though a picture comes with them", async () => {
    const page = await visit();
    const stopped = await page.evaluate(() => {
        const data = new DataTransfer();
        data.items.add(new File([new Uint8Array(9)], "x.png", { type: "image/png" }));
        data.setData("text/plain", "Nice break");
        const event = new ClipboardEvent("paste", { clipboardData: data, bubbles: true, cancelable: true });
        document.querySelector("[name=text]").dispatchEvent(event);
        return event.defaultPrevented;
    });
    assert.equal(stopped, false);
});

test("while a picture is being read, Post waits", async () => {
    const page = await visit(DESKTOP, { setUp: () => { const real = createImageBitmap; window.createImageBitmap = async (f) => { await new Promise((go) => { window.go = go; }); return real(f); }; } });
    await page.setInputFiles("[type=file]", { name: "x.png", mimeType: "image/png", buffer: await photo(page, 300, 200, "image/png") });
    assert.equal(await page.isDisabled(".post"), true);
    await page.evaluate(() => window.go());
    await page.waitForSelector(".drop.full");
    assert.equal(await page.isDisabled(".post"), false);
});

test("words when something is missing or wrong, and nothing typed is lost", async () => {
    const page = await visit();
    await page.click(".post");
    assert.equal(await wrong(page), "Write how it played first");
    await page.fill("[name=text]", "Nice");
    await page.fill("[name=email]", "not an address");
    await page.click(".post");
    assert.equal(await wrong(page), "Check the email address");
    assert.equal(await page.evaluate(() => document.activeElement.name), "email");
    await page.setInputFiles("[type=file]", { name: "x.png", mimeType: "image/png", buffer: Buffer.from("not a picture") });
    await page.locator(".wrong", { hasText: "not a picture" }).waitFor();
    await fill(page);
    await page.context().setOffline(true);
    await page.click(".post");
    await page.locator(".wrong", { hasText: "No connection" }).waitFor();
    assert.equal(await page.inputValue("[name=text]"), "Nice break");
    await page.context().setOffline(false);
    for (let i = 0; i < 5; ++i) await site.db.prepare("INSERT INTO posts VALUES (?, (SELECT 'x'), ?, 1, 1, 200)").bind(`full${i}`, Date.now()).run();
    await site.db.batch(Array.from({ length: 200 }, (_, i) => site.db.prepare("INSERT INTO posts VALUES (?, 'y', ?, 1, 1, 1)").bind(`day${i}`, Date.now())));
    await page.click(".post");
    await page.locator(".wrong", { hasText: "Try again tomorrow" }).waitFor();
    assert.equal(await page.inputValue("[name=text]"), "Nice break");
    fine();
});

test("a lost answer or a double press is still one comment", async () => {
    const page = await visit();
    let lose = true;
    await page.route("**/api/comments", async (route) => {
        const answer = await route.fetch();
        if (!lose) return route.fulfill({ response: answer });
        lose = false;
        return route.abort();
    });
    await fill(page);
    await page.click(".post");
    await page.locator(".wrong", { hasText: "No connection" }).waitFor();
    await page.locator(".post").dblclick();
    await page.locator(".tile", { hasText: "Nice break" }).waitFor();
    await page.waitForTimeout(300);
    assert.equal(await page.locator(".tile").count(), 1);
    assert.equal((await site.db.prepare("SELECT count(*) n FROM comments").first()).n, 1);
    fine();
});

test("more photos come while scrolling, each once", async () => {
    await site.db.batch(Array.from({ length: 60 }, (_, i) => site.db.prepare("INSERT INTO comments (at, name, text, version) VALUES (0, 'n', ?, 9)").bind(`c${i} ${"long words ".repeat(20)}`)));
    const page = await visit(PHONE);
    await page.waitForSelector(".tile");
    assert.ok((await page.locator(".tile").count()) < 60);
    for (let i = 0; i < 30 && (await page.locator(".tile").count()) < 60; ++i) {
        await page.evaluate(() => scrollTo(0, document.documentElement.scrollHeight));
        await page.waitForTimeout(100);
    }
    const seen = await page.locator(".said").allTextContents();
    assert.deepEqual(seen.map((t) => t.split(" ")[0]), Array.from({ length: 60 }, (_, i) => `c${59 - i}`));
    fine();
});

test("the wall that did not come is asked for again", async () => {
    await site.send("/api/comments", post());
    const page = await visit(DESKTOP, { setUp: () => { const real = window.fetch; let first = true; window.fetch = (u, o) => (String(u).startsWith("/api/wall") && first ? ((first = false), Promise.reject(new TypeError("lost"))) : real(u, o)); } });
    await page.getByRole("button", { name: "Try again" }).click();
    await page.locator(".tile").waitFor();
    fine();
});

test("page code in a comment stays text", async () => {
    await site.send("/api/comments", post({ text: "<img src=x onerror=alert(1)><b>bold</b>", name: "<i>me</i>" }));
    const page = await visit();
    await page.getByText("<img src=x onerror=alert(1)><b>bold</b>").waitFor();
    await page.getByText("<i>me</i>").waitFor();
    fine();
});

test("Chinese by the browser, changed by the button, remembered", async () => {
    const page = await visit({ ...DESKTOP, locale: "zh-CN" });
    assert.equal(await page.getAttribute("[name=text]", "placeholder"), "玩得怎么样？");
    assert.equal(await page.getAttribute("html", "lang"), "zh-CN");
    await page.fill("[name=text]", "很好");
    await page.click(".language");
    assert.equal(await page.getAttribute("[name=text]", "placeholder"), "How did it play?");
    assert.equal(await page.inputValue("[name=text]"), "很好");
    await page.reload();
    assert.equal(await page.getAttribute("[name=text]", "placeholder"), "How did it play?");
    fine();
});

test("the keyboard alone can do all of it", async () => {
    await site.send("/api/comments", post({ picture: { data: (await photo(await visit(), 200, 100)).toString("base64"), w: 200, h: 100 } }));
    const page = await visit();
    await page.waitForSelector(".tile .open");
    const at = () => page.evaluate(() => document.activeElement.className || document.activeElement.name);
    const stops = [];
    for (let i = 0; i < 8; ++i) { await page.keyboard.press("Tab"); stops.push(await at()); }
    assert.deepEqual(stops, ["language", "white", "file", "text", "email", "name", "post", "open"]);
    await page.keyboard.press("Enter");
    await page.waitForSelector("dialog[open]");
    await page.keyboard.press("Escape");
    await page.waitForSelector("dialog[open]", { state: "detached" });
    fine();
});

test("paused: no form on the table", async () => {
    await site.db.prepare("INSERT INTO notes VALUES ('paused', '1', 0)").run();
    const page = await visit();
    await page.waitForSelector("form.new", { state: "hidden" });
    fine();
});

test("the owner: signs in, deletes, pauses, takes the list along", async () => {
    await site.send("/api/comments", post({ email: "one@example.com", text: "Stays" }));
    await site.send("/api/comments", post({ email: "two@example.com", text: "Goes", name: "=1+1" }));
    const page = await visit(DESKTOP, { path: "/owner" });
    assert.equal(await page.locator(".tile").count(), 0);
    assert.equal(await page.locator(".desk").isVisible(), false);
    await page.fill("[type=password]", "wrong");
    await page.keyboard.press("Enter");
    await page.locator(".wrong", { hasText: "Wrong password" }).waitFor();
    await page.fill("[type=password]", PASSWORD);
    await page.keyboard.press("Enter");
    await page.locator(".tile", { hasText: "Goes" }).waitFor();
    assert.deepEqual(await page.locator(".testers b").allTextContents(), ["one@example.com", "two@example.com"]);

    const answer = (yes) => page.once("dialog", (d) => (yes ? d.accept() : d.dismiss()));
    answer(false);
    await page.locator(".tile", { hasText: "Goes" }).locator(".bin").click();
    assert.equal(await page.locator(".tile").count(), 2);
    answer(true);
    await page.locator(".tile", { hasText: "Goes" }).locator(".bin").click();
    await page.locator(".tile", { hasText: "Goes" }).waitFor({ state: "detached" });
    assert.equal(await page.locator(".testers li").count(), 2);

    const [file] = await Promise.all([page.waitForEvent("download"), page.click(".save")]);
    const day = new Date().toISOString().slice(0, 10);
    assert.equal(await readFile(await file.path(), "utf8"), `\ufeff"email","name","comments","first","last"\r\n"one@example.com","Side spin","1","${day}","${day}"\r\n"two@example.com","'=1+1","1","${day}","${day}"\r\n`);
    await page.context().grantPermissions(["clipboard-read", "clipboard-write"]);
    await page.click(".copy");
    await page.waitForFunction(async () => (await navigator.clipboard.readText()) === "one@example.com, two@example.com");

    answer(true);
    await page.locator(".testers li", { hasText: "one@" }).locator(".bin").click();
    await page.locator(".testers li", { hasText: "one@" }).waitFor({ state: "detached" });
    assert.equal(await page.locator(".tile").count(), 1);

    await page.click("[role=switch]");
    await page.waitForFunction(async () => (await (await fetch("/api/wall")).json()).paused);
    await page.reload();
    await page.locator(".tile").waitFor();
    assert.equal(await page.isChecked("[role=switch]"), true);
    fine();
});

test("the testers' file: no formula, quotes doubled", () => {
    const line = (name) => asFile([{ email: "a@b.co", name, comments: 2, first: 0, last: 86_400_000 }]).split("\r\n")[1];
    assert.equal(line('say "hi"'), '"a@b.co","say ""hi""","2","1970-01-01","1970-01-02"');
    for (const c of "=+-@") assert.ok(line(`${c}cmd`).includes(`"'${c}cmd"`));
});

test("every Chinese character of the pages is in their fonts", async () => {
    const has = new Set(await readFile(new URL("fonts.txt", import.meta.url), "utf8"));
    const said = (await readFile(new URL("../public/js/words.js", import.meta.url), "utf8")) + (await readFile(new URL("../worker/release.js", import.meta.url), "utf8"));
    assert.deepEqual([...new Set(said.match(/[\u2e80-\uffef]/g))].filter((c) => !has.has(c)), [], "run fonts.py");
});
