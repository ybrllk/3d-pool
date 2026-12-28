# Black Eight: the playtest site

The page testers get the game from and leave comments on. Design: `docs/superpowers/specs/2026-12-28-playtest-website-design.md`.

- `public/`: the page (`index.html`, `js/page.js`) and the owner's page (`owner.html`, `js/owner.js`). No framework, nothing loaded from elsewhere.
- `worker/`: the server on Cloudflare. `release.js` finds the newest version on GitHub, `wall.js` keeps the comments, `owner.js` is the owner's side.
- `schema.sql`: the database (Cloudflare D1). Pictures are in it too.
- Emails go into the table `testers` only. Nothing the public can load reads that table; a test watches it.

## On this computer

```bash
npm ci
npm test                # The server's rules, then every page in a real browser
node test/dev.mjs 8788  # The whole site with a made-up GitHub; password: test/setup.js
```

After changing Chinese words in `public/js/words.js`, make the font files again (`fonts.py` says how); a test finds a character that is missing.
`node card.mjs` makes `public/card.jpg` again, the picture shown when the link is sent in a chat.

## Online

The first time (done on 2026-12-28): make the D1 database `black-eight-playtest`, put its id in `wrangler.toml`, then

```bash
npx wrangler d1 execute black-eight-playtest --remote --file schema.sql
npx wrangler secret put OWNER_PASSWORD
```

Then, for this address only, a redirect rule in Cloudflare from `http://` to `https://` (Rules, Redirect Rules), and check that
`http://blackeight.barryhuong.com` really ends at `https://`: a password must never travel openly.

Every time:

```bash
npx wrangler deploy
```

The password is the owner's alone: long, set in Cloudflare, never in this repository. Without one nobody can sign in to `/owner`.
A new version of the game needs nothing here: the site reads GitHub's newest release.
