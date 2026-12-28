// The first photo on the table: a screenshot, how it played, where to send the gift.
import { base64, shrink } from "./picture.js";
import { memory, say } from "./words.js";

const FIELD = { text: "text", email: "email", picture: "file", big: "file", room: "file" }; // Which one to go to

export function setForm(form, { posted }) {
    const { text, email, name, file, site, post } = form.elements;
    const drop = form.querySelector(".drop"), away = form.querySelector(".away"), wrong = form.querySelector(".wrong");
    let picture = null, preview = null, reading = null, busy = false, sent = { body: "", key: "" };

    email.value = memory.get("email") ?? "";
    name.value = memory.get("name") ?? "";

    const tell = (error) => {
        wrong.hidden = !error;
        if (error) say(wrong, `${error}_error`);
    };
    function put(next) {
        if (preview) URL.revokeObjectURL(preview);
        picture = next;
        preview = next && URL.createObjectURL(next.blob);
        drop.style.backgroundImage = preview ? `url("${preview}")` : "";
        drop.classList.toggle("full", Boolean(next));
        away.hidden = !next;
        file.value = "";
    }
    async function take(chosen) {
        if (!chosen || busy || form.classList.contains("words-only")) return;
        const mine = (reading = {}); // A later picture wins over one still being read
        drop.classList.add("reading");
        post.disabled = true;
        tell(null);
        try {
            const small = await shrink(chosen);
            if (mine === reading) put(small);
        } catch (error) {
            if (mine === reading) tell(typeof error === "string" ? error : "picture");
        }
        if (mine !== reading) return;
        reading = null;
        drop.classList.remove("reading");
        post.disabled = false;
    }
    file.addEventListener("change", () => take(file.files[0]));
    away.addEventListener("click", () => { put(null); file.focus(); });

    // Anywhere on the page: a picture that misses the form would otherwise open in its place
    const holds = (data) => [...(data?.items ?? [])].find((i) => i.kind === "file");
    addEventListener("dragover", (event) => {
        if (!holds(event.dataTransfer)) return;
        event.preventDefault();
        drop.classList.add("over");
    });
    addEventListener("dragleave", (event) => { if (!event.relatedTarget) drop.classList.remove("over"); });
    addEventListener("drop", (event) => {
        if (!event.dataTransfer?.files.length) return;
        event.preventDefault();
        drop.classList.remove("over");
        take(event.dataTransfer.files[0]);
    });
    addEventListener("paste", (event) => {
        const image = [...(event.clipboardData?.files ?? [])].find((f) => f.type.startsWith("image/"));
        if (!image || event.clipboardData.getData("text/plain")) return; // Table programs add a picture of the words
        event.preventDefault();
        take(image);
    });

    form.addEventListener("submit", async (event) => {
        event.preventDefault();
        if (busy || reading) return;
        const fail = (error) => { tell(error); form.elements[FIELD[error]]?.focus(); };
        if (!text.value.trim()) return fail("text");
        email.value = email.value.trim();
        if (!email.value || !email.validity.valid) return fail("email");
        busy = true;
        post.disabled = true;
        tell(null);
        const shown = picture;
        try {
            const body = { text: text.value, name: name.value, email: email.value, site: site.value, ...(shown && { picture: { data: await base64(shown.blob), w: shown.w, h: shown.h } }) };
            const same = JSON.stringify(body);
            if (same !== sent.body) sent = { body: same, key: crypto.randomUUID() }; // Sent again after a lost answer, it stays one comment
            let answer;
            try {
                answer = await fetch("/api/comments", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ key: sent.key, ...body }) });
            } catch {
                return fail("offline");
            }
            const { comment, error } = await answer.json().catch(() => ({}));
            if (!answer.ok) return fail(["text", "email", "picture", "big", "hour", "day", "paused", "room"].includes(error) ? error : "again");
            memory.set("email", email.value);
            memory.set("name", name.value);
            const from = form.getBoundingClientRect();
            text.value = "";
            put(null);
            sent = { body: "", key: "" };
            if (comment) posted(comment, from, shown?.blob);
        } finally {
            busy = false;
            post.disabled = false;
        }
    });

    return ({ paused, pictures }) => {
        form.hidden = paused;
        form.classList.toggle("words-only", !pictures);
        if (!pictures) put(null);
    };
}
