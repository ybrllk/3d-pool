# Online play against a friend

**Status:** approved ("Build online play", 2026-12-23, after "both" for the ways of connecting). Parts 1 to 4 are built; part 4
has no server on the internet yet. Part 5, Steam, waits for the owner's Steamworks account.

**Why:** a friend to play is the largest thing rivals have and this game does not.

**What the player sees**
- A new **Online** button on the home screen. It opens **Play a friend**: Steam friends to invite on the left, a room code to
  make or type on the right, and the game's options below.
- A **room** with both names and a Ready button each; the match starts when both are ready.
- On the friend's turn: their cue, spin and power, live, as the computer's turn is shown now.
- A lost connection stops the match and the clock. It goes on when the friend is back; leaving ends it with no winner.
- A 45 s shot clock is on by default. Rematch at the end. English and Chinese. Mouse and controller.
- All four games. Friend matches do not count for the career or the records against the computer.

**Not now:** strangers, rankings, chat, spectators.

**Approaches**
- *One side plays the match and streams every ball to the other:* rejected; it needs a steady fast line, and the watcher's
  picture stutters when it is not.
- *Both play the same shots and trust the result:* rejected alone; tiny rounding differences between processors grow.
- *Both play the same shots, then compare (chosen):* only the players' actions travel, so a slow line is enough. After each shot
  both sides compare the table and rules; on a difference the shooter's are taken and counted (`FriendMatch::corrections`), at most three times a match and never with more than one rack gained; past that the match ends as out of step.
  Built with the whole result sent instead of a check number: it is small, and nothing has to be asked for again.

**How it is built, in order.** Each part is useful and tested by itself.
1. **Same result on every PC.** `src/core` uses its own sine, cosine, arctangent and so on, in place of the ones each system
   brings. Tested against recorded shots on GCC, MinGW and MSVC. Reviewed as a physics change.
2. **The match over a line.** `src/net/`: numbered, versioned messages (settings, cue moves, shot, placement, choices, clock,
   check number), a session that drives `MatchController` from either seat, reconnecting, and a `Transport` interface. Tested
   with two matches in one process over a line that delays, drops, repeats and cuts messages.
3. **Two PCs on one network**, then the screens above.
4. **Room codes.** A small relay program, in this repository, that joins two players by code and passes messages on. Limits on
   rooms, message size and rate; it keeps no messages and players do not see each other's address. It needs a rented server.
5. **Steam.** Invites and Steam's relay network behind the same `Transport`. Needs the owner's Steamworks account and game
   number. Builds without Steam keep working with room codes.

Everything received is checked as untrusted: sizes, ranges, whose turn it is, and what the phase allows.
Both players need the same version of the game; if not, the room says so.

**Needed from the owner:** a rented server before room codes work over the internet (4), a Steamworks account (5), and a test
with a friend elsewhere, best with one in mainland China.
