import { invite } from "./invite.js";
import { setForm } from "./form.js";
import { setTable } from "./table.js";
import { setWall } from "./wall.js";
import { languageButton, show } from "./words.js";

show();
languageButton(document.querySelector(".language"));
const table = setTable(document.querySelector(".hero"));
const form = document.querySelector("form.new");
const formState = setForm(form, { posted: (...all) => wall.add(...all) });
const wall = setWall(document.querySelector(".wall"), { first: form, state: formState });
wall.load();
document.documentElement.classList.add("ready");
invite(table.eight);
fetch("/version").then((r) => (r.ok ? r.json() : null)).then((v) => table.version(v?.number)).catch(() => {});
