// The owner's page: the wall with a bin on every photo, pausing, and who gets a gift.
import { ball } from "./balls.js";
import { asFile } from "./list.js";
import { setWall } from "./wall.js";
import { languageButton, say, show, word } from "./words.js";

show();
languageButton(document.querySelector(".language"));
const enter = document.querySelector(".enter"), desk = document.querySelector(".desk"), pause = desk.querySelector("[type=checkbox]");
const wrong = enter.querySelector(".wrong"), failed = desk.querySelector(".failed");
const BIN = '<svg viewBox="0 0 24 24" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"><path d="M4 7h16M9 7V4h6v3M6.5 7l1 13h9l1-13"/></svg>';
let wall = null, testers = [];

async function ask(method, path, body) {
    let answer;
    try {
        answer = await fetch(`/api/owner/${path}`, { method, ...(body && { body: JSON.stringify(body) }) });
    } catch {
        throw "offline";
    }
    const data = await answer.json().catch(() => ({}));
    if (answer.ok) return data;
    if (answer.status === 401 && path !== "in") signIn();
    throw ["password", "wait"].includes(data.error) ? data.error : "again";
}
const tell = (line, error) => {
    line.hidden = !error;
    if (error) say(line, `${error}_error`);
};
/** Does it, and says so when it did not work. */
const act = async (doIt) => {
    tell(failed, null);
    try {
        return await doIt();
    } catch (error) {
        tell(failed, typeof error === "string" ? error : "again");
    }
};

function bin(label, question, done) {
    const button = Object.assign(document.createElement("button"), { className: "bin", type: "button", innerHTML: BIN });
    say(button, label, "aria-label");
    button.addEventListener("click", () => confirm(word(question)) && act(done));
    return button;
}

function list() {
    desk.querySelector(".testers").replaceChildren(...testers.map((t) => {
        const row = document.createElement("li"), who = document.createElement("div"), email = document.createElement("b"), more = document.createElement("span");
        email.textContent = t.email;
        const day = (at) => new Date(at).toLocaleDateString(document.documentElement.lang, { day: "numeric", month: "short" });
        more.textContent = [t.name, day(t.first) === day(t.last) ? day(t.first) : `${day(t.first)} – ${day(t.last)}`].filter(Boolean).join(", ");
        who.append(email, more);
        row.innerHTML = ball(t.comments, true);
        row.append(who, bin("bin", "sureTester", async () => {
            await ask("DELETE", `testers/${t.id}`);
            testers = testers.filter((x) => x !== t);
            list();
        }));
        return row;
    }));
    for (const button of desk.querySelectorAll(".copy, .save")) button.disabled = !testers.length;
}

function signIn() {
    enter.hidden = false;
    document.querySelector(".wall").hidden = true;
    enter.elements.password.focus();
}
async function open() {
    const state = await ask("GET", "state");
    testers = state.testers;
    pause.checked = state.paused;
    desk.querySelector(".full").hidden = state.used < 0.9;
    list();
    desk.hidden = false;
    enter.hidden = true;
    document.querySelector(".wall").hidden = false;
    wall ??= setWall(document.querySelector(".wall"), {
        first: desk,
        extra: (tile, comment) => tile.append(bin("bin", "sure", async () => {
            await ask("DELETE", `comments/${comment.id}`);
            wall.remove(comment.id);
        })),
    });
    wall.load();
}

enter.addEventListener("submit", async (event) => {
    event.preventDefault();
    const { password, post } = enter.elements;
    post.disabled = true;
    tell(wrong, null);
    try {
        await ask("POST", "in", { password: password.value });
        password.value = "";
        await open();
    } catch (error) {
        tell(wrong, typeof error === "string" ? error : "again");
        password.select();
    }
    post.disabled = false;
});
pause.addEventListener("change", async () => {
    const wanted = pause.checked;
    if (!(await act(() => ask("POST", "pause", { paused: wanted })))) pause.checked = !wanted;
});
desk.querySelector(".copy").addEventListener("click", (event) => act(async () => {
    await navigator.clipboard.writeText(testers.map((t) => t.email).join(", "));
    event.target.animate([{ scale: 1 }, { scale: 1.08, background: "#107a45" }, { scale: 1 }], 500);
}));
desk.querySelector(".save").addEventListener("click", () => {
    const link = Object.assign(document.createElement("a"), { href: URL.createObjectURL(new Blob([asFile(testers)], { type: "text/csv" })), download: "Black Eight testers.csv" });
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 10_000);
});

open().catch((error) => { if (error !== "password") { signIn(); tell(wrong, error); } }).finally(() => document.documentElement.classList.add("ready"));
