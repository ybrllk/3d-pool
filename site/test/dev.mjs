// The site on this computer with a made-up GitHub, to look at: node test/dev.mjs [port]
import { start } from "./setup.js";
const site = await start({ port: Number(process.argv[2] ?? 8788) });
console.log(site.url);
