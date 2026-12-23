# The room server

Two players on one network need no server: the game of whoever makes the room answers for its code itself. For friends who are
apart, `pool-relay` (built with the game, source in `tools/pool_relay.cpp`) joins two games by a code and passes on what they
say. It keeps no messages, writes only the number of rooms and players, and tells neither player the other's address.

**There is no server yet.** `src/app/online_server.hpp` holds the address every copy of the game asks. It is empty, so room
codes work on one network only, and the game says so.

## Running one

It needs a computer that is always on and has a public address: the smallest rented Linux server is enough to try it. One TCP
port has to be open, 47808 unless another is given.

```bash
cmake -S . -B build-relay -G Ninja -DSNOOKER_BUILD_APP=OFF -DSNOOKER_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build-relay --target pool-relay
```

```bash
./build-relay/pool-relay 47808
```

It stops cleanly on `Ctrl+C` or SIGTERM. A restart closes the rooms in it, and matches being played there end.

## How much it can carry

Measured on 2026-12-23 with up to 400 matches at once on one PC, in each of them somebody moving the cue without a pause,
which is more than real players do:

- 5.3 kB a second for each match, in and out together: about 19 MB an hour. 500 GB a month is some 26,000 hours of play.
- 400 matches took about 7% of one processor core and 4 MB of memory.

Up to 500 rooms are open at once (`RelayRooms::Limits`). Linux often allows a program 1,024 connections, so raise that for a
full house (`ulimit -n 4096`). It is one program on one computer: while that is down, no new room codes work and the matches in
it end. Two PCs on one network do not need it.

## Telling the game

The first of these that is set counts:

1. `--server host:port` when starting the game, for a test
2. `server=host:port` under `[online]` in `settings.ini`
3. `kRoomServer` in `src/app/online_server.hpp`, for everybody, in the next version

## What it guards against

Rooms, players, message size and rate are limited (`src/net/relay_rooms.hpp`), and codes can't be tried out quickly. Every
message is checked by the game as untrusted. It is not encrypted: whoever sits on the way can read the names and the shots,
and could change them.

Not tried yet: a server on the internet, many rooms at once, and players in mainland China reaching a server elsewhere.
