// The photos on the cloth, newest first: each goes to the shortest column. A click opens one large.
import { ball } from "./balls.js";
import { still } from "./table.js";
import { say } from "./words.js";

const make = (tag, name) => Object.assign(document.createElement(tag), { className: name });

function under(comment) { // What was said, who by, about which version. Always as text.
    const said = make("p", "said"), who = make("div", "who"), name = make("b", "");
    said.textContent = comment.text;
    if (comment.name) name.textContent = comment.name;
    else say(name, "player");
    if (comment.version) who.innerHTML = ball(comment.version, true);
    who.append(name);
    return [said, who];
}

/** `first`: what lies before the photos (the form). `state(…)` hears what the wall says about pausing. `extra(tile, comment)`: the owner's bin. */
export function setWall(wall, { first, state = () => {}, extra = () => {} }) {
    const end = make("div", "end"), more = make("button", "pill again");
    say(more, "again");
    more.hidden = true;
    end.append(more);
    wall.after(end);
    let tiles = [], columns = [], last = null, finished = false, loading = false;

    function tile(comment, blob) {
        const it = make("article", comment.picture ? "tile photo" : "tile note");
        it.dataset.id = comment.id;
        if (comment.picture) {
            const [width, height] = comment.picture, open = make("button", "open"), image = make("img", "");
            Object.assign(image, { width, height, alt: "", src: blob ? URL.createObjectURL(blob) : `/picture/${comment.id}`, loading: blob ? "eager" : "lazy", decoding: "async" });
            say(open, "open", "aria-label");
            open.append(image);
            open.addEventListener("click", () => enlarge(comment, image.src));
            it.append(open);
        }
        it.append(...under(comment));
        extra(it, comment);
        return it;
    }
    const lay = (it) => columns.reduce((a, b) => (b.offsetHeight < a.offsetHeight ? b : a)).append(it);
    function arrange() {
        const count = Math.max(1, Math.min(3, Math.floor((wall.clientWidth + 20) / 300)));
        columns = Array.from({ length: count }, () => make("div", "column"));
        const focus = document.activeElement;
        wall.replaceChildren(...columns);
        if (first) columns[0].append(first);
        tiles.forEach(lay);
        if (focus !== document.activeElement && wall.contains(focus)) focus.focus({ preventScroll: true });
    }
    let width = 0;
    new ResizeObserver(() => {
        if (Math.abs(wall.clientWidth - width) < 2) return;
        width = wall.clientWidth;
        arrange();
    }).observe(wall);
    arrange();

    async function load() {
        if (loading || finished) return;
        loading = true;
        more.hidden = true;
        try {
            const answer = await fetch(`/api/wall${last ? `?before=${last}` : ""}`);
            if (!answer.ok) throw answer;
            const page = await answer.json();
            const known = new Set(tiles.map((t) => t.dataset.id));
            state(page);
            for (const comment of page.comments) {
                last = comment.id;
                if (known.has(String(comment.id))) continue; // Posted from here while this was on its way
                tiles.push(tile(comment));
                lay(tiles.at(-1));
            }
            finished = !page.more;
        } catch {
            more.hidden = false;
        }
        loading = false;
        if (!finished && more.hidden && end.getBoundingClientRect().top < innerHeight + 600) load();
    }
    more.addEventListener("click", load);
    new IntersectionObserver((seen) => { if (seen[0].isIntersecting && more.hidden) load(); }, { rootMargin: "600px" }).observe(end);

    return {
        load,
        /** A new comment: from the form to the first place; the others move over. */
        add(comment, from, blob) {
            if (tiles.some((t) => t.dataset.id === String(comment.id))) return;
            const before = new Map(tiles.map((t) => [t, t.getBoundingClientRect()]));
            const fresh = tile(comment, blob);
            tiles.unshift(fresh);
            arrange();
            if (still.matches) return;
            for (const [t, old] of before) {
                const now = t.getBoundingClientRect(), x = old.left - now.left, y = old.top - now.top;
                if (x || y) t.animate([{ translate: `${x}px ${y}px` }, { translate: "0 0" }], { duration: 450, easing: "cubic-bezier(.2,.8,.2,1)" });
            }
            const to = fresh.getBoundingClientRect();
            fresh.animate(
                [{ translate: `${from.left - to.left}px ${from.top - to.top}px`, rotate: "0deg" }, { rotate: "-7deg", scale: "1.08", offset: 0.5 }, { translate: "0 0", rotate: "0deg" }],
                { duration: 700, easing: "cubic-bezier(.3,.1,.2,1)" },
            );
        },
        remove(id) {
            tiles = tiles.filter((t) => t.dataset.id !== String(id));
            arrange();
        },
    };
}

const big = document.querySelector("dialog.large");
function enlarge(comment, src) {
    const figure = make("figure", ""), image = Object.assign(make("img", ""), { src, alt: "", width: comment.picture[0], height: comment.picture[1] });
    figure.append(image, ...under(comment));
    big.replaceChildren(figure);
    big.showModal();
    history.pushState({ large: true }, "");
}
if (big) {
    big.addEventListener("click", () => big.close());
    big.addEventListener("close", () => { if (history.state?.large) history.back(); }); // The Back button closes it too, and is not left over
    addEventListener("popstate", () => { if (big.open) big.close(); });
    if (history.state?.large) history.replaceState(null, ""); // Loaded again while one was open
}
