// public/card.jpg: the picture a chat shows beside the link.
import { chromium } from "playwright";
import { start } from "./test/setup.js";
const site = await start(), browser = await chromium.launch(), page = await browser.newPage({ viewport: { width: 1200, height: 630 } });
await page.addInitScript(() => localStorage.setItem("invited", "1"));
await page.goto(site.url);
await page.waitForSelector(".rack .ob");
await page.evaluate(async () => {
    const put = (selector, values) => document.querySelectorAll(selector).forEach((e) => Object.assign(e.style, values));
    put(".language, .wall, .line, .white, form", { display: "none" });
    put(".hero", { width: "1010px", maxWidth: "none", margin: "0", position: "absolute", left: "60px", top: "-18px" });
    put("h1", { font: "80px/1.04 var(--title)", top: "206px", left: "0", zIndex: 2 });
    put(".rack", { position: "absolute", left: "10px", top: "0" });
    document.querySelector("h1").innerText = "You are\ninvited to\nthe playtest";
    await document.fonts.ready;
});
await page.waitForTimeout(500);
await page.screenshot({ path: new URL("public/card.jpg", import.meta.url).pathname, type: "jpeg", quality: 88 });
await browser.close();
await site.stop();
