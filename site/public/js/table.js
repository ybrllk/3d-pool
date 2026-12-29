// The top of the table: the rack, the white ball that is the download, and the photos that show the way past Windows' warning.
import { ball } from "./balls.js";
import { SECONDS, breakShot, rack } from "./break.js";
import { say, show } from "./words.js";

const agent = navigator.userAgent;
/** A phone or a tablet; an iPad says it is a Mac. */
export const handheld = /Android|iPhone|iPad|iPod|Mobile|HarmonyOS/i.test(agent) || (/Macintosh/.test(agent) && navigator.maxTouchPoints > 1);
export const still = matchMedia("(prefers-reduced-motion: reduce)");
const narrow = matchMedia("(max-width: 700px)");

// Places on the cloth in the drawing's own units; the page scales them to its width.
const WIDE = { w: 1196, r: 53, white: { along: -574, r: 135 }, at: (along, across) => [765 + along, 435 + across] };
const TALL = { w: 310, r: 29, white: { along: -167, r: 84 }, at: (along, across) => [155 + across, 425 - along] };

const make = (tag, name, html = "") => Object.assign(document.createElement(tag), { className: name, innerHTML: html });

export function setTable(hero) {
    const white = hero.querySelector(".white"), steps = hero.querySelector(".steps");
    const balls = rack(1).map((b) => make("div", b.n === 8 ? "ob eight" : "ob", ball(b.n)));
    hero.querySelector(".rack").append(...balls);
    let layout, frames, broken = false;

    const place = (element, [x, y], r) => {
        const unit = 100 / layout.w;
        Object.assign(element.style, { left: `${(x - r) * unit}cqw`, top: `${(y - r) * unit}cqw`, width: `${2 * r * unit}cqw`, height: `${2 * r * unit}cqw` });
    };
    function lay() {
        const tall = handheld || narrow.matches;
        document.documentElement.classList.toggle("tall", tall);
        layout = tall ? TALL : WIDE;
        frames = undefined;
        place(white, layout.at(layout.white.along, 0), layout.white.r);
        rack(layout.r).forEach((b, i) => place(balls[i], layout.at(b.along, b.across), layout.r));
    }
    narrow.addEventListener("change", lay);
    lay();

    // Once the page has settled, so that the click itself has nothing left to work out
    const ready = () => (frames ??= breakShot(layout));
    if (!handheld) setTimeout(ready, 300);

    function breakRack() {
        if (broken) return;
        broken = true;
        hero.classList.add("breaking");
        const settle = () => {
            hero.classList.replace("breaking", "broken");
            for (const b of [white, ...balls]) b.style.translate = "";
        };
        steps.hidden = false;
        if (still.matches) return settle();
        const shot = ready(), used = layout, home = shot[0].map(([a, c]) => used.at(a, c));
        const from = performance.now();
        requestAnimationFrame(function draw(now) {
            const k = Math.max(0, Math.round((now - from) * 0.06));
            if (k >= SECONDS * 60 || used !== layout) return settle();
            [white, ...balls].forEach((element, i) => {
                const [x, y] = used.at(...shot[k][i]);
                element.style.translate = `${((x - home[i][0]) * 100) / used.w}cqw ${((y - home[i][1]) * 100) / used.w}cqw`;
            });
            requestAnimationFrame(draw);
        });
    }

    const words = white.querySelector(".words"), label = (key) => say(words, key);
    label(handheld ? "send" : "download");
    // The browser holds the file back before Windows does. Only Chrome's own name ends like this; others add theirs
    const browser = /Edg\//.test(agent) ? "edge" : / Chrome\/[\d.]+ Safari\/[\d.]+$/.test(agent) ? "chrome" : "";
    if (browser) steps.prepend(steps.querySelector(`template.${browser}`).content.cloneNode(true));
    show(steps);

    white.addEventListener("click", async (event) => {
        if (!handheld) return breakRack(); // The link itself loads the game
        event.preventDefault();
        const url = `${location.origin}/`;
        if (navigator.share) return navigator.share({ title: "Black Eight", url }).catch(() => {});
        try {
            await navigator.clipboard.writeText(url);
        } catch {
            return prompt("", url);
        }
        label("copied");
        setTimeout(label, 2500, "send");
    });
    return {
        eight: balls.find((b) => b.classList.contains("eight")),
        version: (n) => { white.querySelector(".version").innerHTML = n ? ball(n, true) : ""; },
    };
}
