# Security Policy

## Supported versions

Only the most recent release receives fixes. While the project is at 0.x, that
means the latest `v0.x.y` tag on the
[Releases page](https://github.com/djeada/Standard-of-Iron/releases).

## Reporting a vulnerability

Report privately through
[GitHub Security Advisories](https://github.com/djeada/Standard-of-Iron/security/advisories/new)
rather than in a public issue, so a fix can ship before the details are
widely known.

Include the game version, platform and steps to reproduce the problem. If
you’ve seen someone exploit it, mention that up front. You should get an
acknowledgement within a week.

For multiplayer reports, say whether you were the host or a guest and when
the problem occurred. Redact IP addresses and rejoin tokens from logs and
screenshots before sharing them.

## What is in scope

In LAN skirmishes, one player hosts the match and the others connect
directly. Please report security issues affecting either side of the
connection, as well as issues with files and releases.

- **Multiplayer** — for example, a bug that lets another player crash your
  game through chat, take your seat when reconnecting or issue orders for
  your army.
- **Save databases** (`SQLite`) — a malformed or hostile save that causes
  memory corruption rather than a clean error.
- **Map, mission and campaign JSON** — the same, for content a player may have
  downloaded from someone else.
- **Assets** loaded from `assets/` next to the binary, including the baked
  creature formats (`.bpat`, `.bprm`) and Ogg Vorbis audio.
- **The packaged releases themselves** — a package that ships something it
  should not, or a build pipeline that could be induced to.

## What is not a vulnerability

- A crash on a file you deliberately corrupted yourself, where the crash is a
  clean assertion or an error message.
- Anything requiring an attacker who already has write access to the game's
  installation directory or the player's save folder.
- Cheating in single-player. Editing your own save to give yourself an army is
  a feature of owning a computer.
