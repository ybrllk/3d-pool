// The invitation, on the first visit only: the white stops dead on the 8, the 8 rolls at the viewer, its white circle is the
// invitation, and it shrinks into the 8 of the rack.
import { ball } from "./balls.js";
import { still } from "./table.js";
import { memory, say } from "./words.js";

const HIT = 0.6, OPEN = 1.45, SHRINK = 3.5, END = 4.25;
const part = (x) => Math.max(0, Math.min(1, x)), smooth = (x) => x * x * (3 - 2 * x);

export function invite(eight) {
    if (memory.get("invited")) return;
    const cover = Object.assign(document.createElement("button"), {
        className: "invite",
        innerHTML: `<i class="blue"></i><i class="cue"></i><i class="big">${ball(8)}</i><i class="lines"></i>`,
    });
    const [blue, cue, big, lines] = cover.children, number = big.querySelector("text");
    say(lines, "invite");
    document.body.append(cover);
    cover.focus({ preventScroll: true });

    function at(t) {
        const W = innerWidth, H = innerHeight, small = Math.min(W, H) * 0.2, end = eight.getBoundingClientRect();
        const full = (4.5 * Math.hypot(W, H)) / small; // Its white circle, half as wide as the ball, then covers the corners
        Object.assign(cue.style, { width: `${small}px`, height: `${small}px`, transform: `translate(${-small + (W / 2) * part(t / HIT)}px, ${(H - small) / 2}px)` });
        cue.hidden = t > 1.35;
        blue.hidden = t > 1.6;
        const back = part((t - SHRINK) / (END - SHRINK)), e = smooth(back);
        let size = small * full ** (part((t - HIT) / 0.85) ** 1.5), x = W / 2, y = H / 2;
        if (back) {
            size = Math.exp(Math.log(small * full) * (1 - e) + Math.log(end.width) * e);
            x += (end.left + end.width / 2 - x) * e ** 3;
            y += (end.top + end.height / 2 - y) * e ** 3;
        }
        big.style.transform = `translate(${x - size / 2}px, ${y - size / 2}px) scale(${size / 100})`;
        const fit = back ? Math.min(1, ((size * 0.5) / Math.hypot(W, H)) * 1.15) : 1;
        number.style.opacity = back ? 1 - part((fit - 0.45) / 0.15) : 1 - part((t - 1) / 0.15);
        lines.style.transform = `translate(${x - W / 2}px, ${y - H / 2}px) scale(${fit})`;
        [...lines.children].forEach((line, i) => {
            const p = part((t - OPEN - i * 0.16) / 0.3);
            line.style.opacity = p ? (back ? part((fit - 0.5) / 0.2) : 1) : 0;
            line.style.transform = `translateY(${(1 - p) ** 3 * 90}px) scale(${1 + Math.sin(p * Math.PI) * 0.08})`;
        });
    }

    let from = null, last = 0;
    const done = () => {
        memory.set("invited", "1");
        removeEventListener("keydown", skip);
        cover.remove();
    };
    function skip(event) {
        if (event.type === "keydown" && (event.ctrlKey || event.metaKey || event.altKey || event.key === "Tab" || event.key === "Shift")) return;
        event.preventDefault();
        if (still.matches || last >= SHRINK) return done();
        from -= (SHRINK - last) * 1000;
    }
    addEventListener("keydown", skip);
    cover.addEventListener("click", skip);
    if (still.matches) {
        at(SHRINK);
        blue.hidden = true;
        return;
    }
    at(0);
    requestAnimationFrame(function draw(now) {
        if (!cover.isConnected) return;
        from ??= now;
        last = (now - from) / 1000;
        if (last >= END) return done();
        at(last);
        requestAnimationFrame(draw);
    });
}
