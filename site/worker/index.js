// The playtest site's server. The page files in public/ are served by Cloudflare before it gets here.
import { answer, json } from "./http.js";
import { owner } from "./owner.js";
import { download, version } from "./release.js";
import { comment, picture, tidy, wall } from "./wall.js";

function route(request, env) {
    const url = new URL(request.url), path = url.pathname;
    if (path.startsWith("/api/owner/")) return owner(request, env, path.slice(11));
    if (path === "/api/comments" && request.method === "POST") return comment(request, env);
    if (request.method !== "GET" && request.method !== "HEAD") return answer("", 404);
    if (path === "/version") return version(env);
    if (path === "/download") return download(request, env);
    if (path === "/api/wall") return wall(url, env);
    const [, kind, number] = /^\/(download|picture)\/([1-9]\d{0,5})$/.exec(path) ?? [];
    if (kind === "download") return download(request, env, number);
    if (kind === "picture") return picture(Number(number), env);
    return answer("", 404);
}

export default {
    async fetch(request, env) {
        try {
            return await route(request, env);
        } catch (error) {
            console.error(error);
            return json({ error: "again" }, 500);
        }
    },
    scheduled: (event, env) => tidy(env),
};
