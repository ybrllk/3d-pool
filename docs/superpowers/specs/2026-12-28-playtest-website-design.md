# The playtest website, and the update button in the game

The owner, 2026-12-28: "a website of it for me to invite ppl to test play the demo and provide feedback, it needs to
have the download link that is in sync with the updates, and also user can comment their feedback there and attached
their screenshot, avoid unnecessary secondary labels and descriptions, let the layout do the explaining. Greet user with
a animation stated you are invited to the playtest the first time they open the website."

## Why
Outside testers and honest feedback before the game goes to Steam. Some testers are friends without a GitHub account and
not technical, so getting the game and keeping it up to date must be no trouble at all.

## What the owner chose
- Feedback is a public wall. New comments show at once; only the owner can delete.
- Anyone with the link can open the page and post. No account, no invite code.
- A tester's email is required to post, "for me to appreciate them after the official game come out i can grant them skins
  or other stuff". Only the owner ever sees it.
- The look is "the table" (pictures below).
- A site of the owner's own, on a subdomain of their own domain.
- A copy that is already installed keeps up with the newest version: an update button in the game.

## Never
- An email address, or part of one, in anything the public can load.
- The test account (`POOL_DEV_ACCOUNT`) in the testers' game.
- A version whose checks did not all pass, or that the owner has not approved and pushed.
- A game that will not start, or starts slower, because the site is down or the player is offline.
- A label or a sentence that the layout can do without.

## The page
![The page](2026-12-28-playtest-page.jpg)
![Invitation, landing, break, Windows steps](2026-12-28-playtest-film.jpg)
![Phone](2026-12-28-playtest-phone.jpg)

1. **Invitation**, first visit only (remembered in the browser). The white hits the 8, the 8 rolls at the viewer, its
   white circle fills the screen: "You are invited to the playtest". It shrinks into the 8 in the rack. About 4.3 s. Any
   click or key skips it. With "reduce motion" on: the words on the white circle, still, until a click.
2. **The white ball is the download button**: "Download for Windows" under a small ball with the version number. A click
   starts the download and breaks the rack; the white draws back to its place; two photos land where the rack was and show
   the Windows warning: *More info*, then *Run anyway*. The rack is back on the next visit.
   Some browsers hold the file back first ("isn't commonly downloaded") and want *Keep*: there, a third photo comes before
   the two. The photos are made after what a real Windows PC shows, checked on the owner's PC before anyone is invited.
3. **On a phone or tablet** the table stands upright and the white ball says "Send to my PC": the device's own share menu
   with the page's address, or, where there is none, the address is copied and the ball says "Link copied".
4. **On a Mac or Linux** the ball works as on Windows; the words already say what it is for.
5. **The form is the first photo**: picture area (click, drop or paste), "How did it play?", "Email for your gift" (gift
   and lock), Name, Post. Comment and email are needed; the picture and the name are not. No name: "Player". The email and
   name are remembered in that browser. After Post, the photo flies to the first place on the wall.
6. **A wall photo**: the screenshot with its comment, the name and the version ball. A click opens it large; click, Esc or
   Back closes it. A comment without a picture is a white card with the words. Newest first, 24 at a time, more on scrolling.
   Links are plain text.
7. **The version ball on a comment** is the newest version at the time of posting.
8. **English or Chinese** after the browser's language, with a button to change; the choice is remembered. Comments stay in
   the language they were written in.
9. **When something fails** the form keeps everything typed and says what to do ("That picture is too big", "Try again in
   an hour", "No connection. Try again"). While comments are paused the form is not on the table.

Address: `blackeight.barryhuong.com`, the owner's choice. Before the site is published, check that nothing uses that name.
The other sites on the domain are not touched. Every page tells search engines to stay away.

## The owner's page
`/owner`, behind a password that the owner sets themself in Cloudflare (nobody sends it to anyone, and it is not in the
repository). The same table, plus: a bin on every photo (asks once), a switch that pauses new comments, and the list of
testers: email, name, how many comments, first and last date, with "Copy all", "Save as a file" and a bin for each. Deleting
a comment keeps the tester on the gift list; deleting a tester removes the address and keeps their comments. Five wrong passwords from one
address: wait 15 minutes. The sign-in lasts 30 days on that browser.

## Where the newest version comes from
- When all checks of a push to the development branch pass, a last job on GitHub builds the testers' game and publishes it
  as a GitHub release: `Black.Eight.exe` and `version.json` (`number`, `size`, `sha256`). The number is the last one plus one,
  starting at 1, and is built into the game. Only pushes to `claude/wonderful-archimedes-2nlu2m` count, no other
  branch and no pull request. No release when nothing that goes into the game changed since the last one, when that commit
  already has one, or when the commit is older than the last released one. Of two pushes close together the first may be
  skipped: the second holds its changes. A release becomes public only once both files are in it.
- A bad version is mended by a newer one, never by deleting it: numbers only go up.
- The testers' build is made without `POOL_DEV_ACCOUNT`. The build the owner downloads from GitHub stays as it is.
- The site passes the newest release on to the visitor under its own address, so testers never see GitHub and need no
  account: `/version` gives the three values, `/download` gives the file as `Black Eight.exe`. It reads the public release
  files, not GitHub's API, which limits calls. The file is asked for by its number
  (`/download/12`), so the file and its `sha256` always belong together. If GitHub does not answer, `/version` gives the last
  one it knew, and a download that cannot be had says "Try again in a minute".
- One file to open, no zip: a zip opened by a double click runs the game from a temporary folder, where it cannot update.

## The update button in the game
- The home screen asks `/version` when the game starts, and again when it is shown an hour or more later. In the background,
  at most 5 s, nothing about the player is sent. No answer: nothing is shown.
- A newer number: a small ball with that number and an arrow on the home screen; mouse, keys and controller reach it. It
  never shows during a match. The look is shown to the owner before it is pushed.
- A click downloads the new game next to the old one while a ring round the ball fills. Size and `sha256` must match. Then
  the old file is renamed aside and the new one takes its name and starts. The old game closes only once the new one is
  running; if that does not happen, the names are put back. The aside file is deleted at a later start. If any step fails, the old game stays in place and playable, and the ball opens the website instead.
- Settings, Chalk, rank and progress live in the player's own Windows folder and are not touched. A match to continue is
  still there afterwards.
- Windows' own HTTPS (WinHTTP), only to the site's address. Only in the testers' build (`POOL_RELEASE=<number>`): the owner's
  test build, builds from source and a build for sale never ask. Two friends with the newest version always fit together
  online; `kOnlineVersion` is still raised by hand when a change needs it.

## Keeping it tidy and safe
- Comment up to 500 characters, name up to 24, email up to 254.
- The browser shrinks the picture to 1600 px on the long side and at most 400 KB (WebP, JPEG where WebP is not possible).
  Redrawing it also removes any place data. The server takes only WebP or JPEG, checked by content, not by name.
- 5 comments an hour from one visitor, 200 a day in all, and a hidden field that catches simple robots. A visitor is told
  apart by a scrambled form of the network address that is deleted after a day.
- All text is shown as text, never as page code. A strict content policy: nothing is loaded from anywhere else.
- Emails are only in the testers' table; the public wall's query cannot reach it.
- Free Cloudflare plan: about 1,200 to 3,000 pictures. When 90 % is used, the form takes comments without pictures and the
  owner's page says so.

## Putting the site online, and changing it later
Done from a working session through the owner's own Cloudflare connection, each time after the owner's yes. A push never
changes the site; it only brings a new game version. No key is kept in GitHub.

## Known limits
- The game is not signed, so Windows warns. A few Windows 11 PCs with Smart App Control on refuse it with no way past.
  Signing costs money each year and is left for later.
- Friends in different homes cannot play each other yet: the room server is on hold. On the same network they can.

## Approaches
How the newest version reaches the testers:
- **GitHub publishes, the site passes it on (picked).** Nothing for the owner to set up. Works while the repository is
  public. If it goes private, the last job uploads to the site instead; testers keep the same address.
- GitHub copies each version to Cloudflare: works with a private repository, but needs a key made by the owner now.
- A download page on itch.io or GitHub: no work, but not the owner's own site, and no wall like this one.

Where the site runs:
- **One small Cloudflare Worker with its page files and one D1 database (picked).** The owner's other sites run the same way
  on the same domain. Comments, pictures and emails are in one place.
- Cloudflare Pages: a free address of its own, but Cloudflare now points new sites to Workers.
- Pictures in Cloudflare's R2: more room, but asks for a payment card.

Keeping installed copies up to date:
- **A button (picked).** The player decides when, and a match is never interrupted.
- By itself at every start: less to click, but starting the game would wait for a download.
- A Windows installer: more warnings and more steps for friends, and it would not update by itself either.

## Left to the builder
File layout (the site goes in `site/`), table layout, exact animation curves (the mock-ups are the guide), and test tools.
Plain page files without a framework. The site gets its own tests, run by GitHub with the rest: posting, limits, wrong
files, the owner's page, no email in any public answer, both languages, phone and desktop. In the game: which answers count
as newer, a broken or cut-off download, and the swap with every step failing once.

## Order
1. The game's update button and the last GitHub job. 2. The site, tried out locally, with pictures for the owner.
3. The owner says yes: the site goes online and the owner sets the password. 4. The owner opens the link on their own
Windows PC, installs, and updates once. 5. Then the invitations go out.
