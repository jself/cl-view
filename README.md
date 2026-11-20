# cl

Claude Code sessions in tmux, with a chooser. A small Zig binary that replaces
the parts of agent-deck I actually use.

- `cl` launches Claude in a new tmux session for the current directory and attaches.
- `Ctrl-Q` detaches and drops you into the chooser; `Enter` attaches again.
- `cl -p work` / `cl -p personal` pick the Claude config dir (profile).
- `cl list` shows every session with its status and a live preview of its pane.
- `cl web` serves the same to a browser, and a ticket board (Board) whose
  tickets cl runs in sessions of their own, in worktrees or a shared checkout,
  and merges when you approve them. It installs on a phone as an app, over
  Tailscale (Web, "On a phone").
- An operator session manages the others for you, by text or by voice.

tmux is the database: each session is a tmux session named `cl_<name>_<id>`
with its metadata in `@cl_*` options. Status comes from the registry files Claude
itself writes under `<config dir>/sessions/`, the same source `claude agents` uses,
so `busy` / `idle` / `blocked` match what Claude reports. The board is a SQLite
database built into cl.

Runs on Linux and macOS (Windows: use WSL).

![The web board: Needs you along the top, then a column per stage](docs/screenshots/board.png)

| Approving a plan | Reviewing finished work | On a phone |
|---|---|---|
| ![A ticket's Plan tab with Approve plan and a box for feedback](docs/screenshots/plan.png) | ![A ticket in review with Claude's summary, Approve and automated review](docs/screenshots/ticket.png) | ![The board on a phone](docs/screenshots/phone.png) |

(The screenshots are of a demo board: the projects and tickets are made up.)

## Requirements

cl itself needs only these two, on the PATH of the shell that runs it (and of
the tmux server, which starts the sessions):

- **tmux** 3.0 or newer; 3.3 or newer for everything (older ones ignore the
  options cl turns on: extended keys for Ctrl+Shift+Space, passthrough for
  copying from a session to the desktop's clipboard).
- **Claude Code** (`claude`), signed in under each profile you use (Config).

Everything else is for one feature, and cl works without it; the table says
what you lose.

| Program | Used for | Without it |
|---|---|---|
| git | worktree tickets, merges, the after-merge command and push, Will conflict (git 2.38 or newer: `git merge-tree --write-tree`) | worktree tickets can't start; queue tickets still run in the project's directory |
| [jj](https://jj-vcs.github.io/jj/) (Jujutsu, a recent one: 0.25 or newer) | a change per ticket that cl merges itself (below) | projects stay plain git; see below |
| [gh](https://cli.github.com/), logged in | parking on a PR (`--pr`), watching CI after Push after merge, and Claude opening PRs (Done → PR) | those checks fail (a park on a PR never passes; the CI watch gives up with a note) |
| [gutter](https://github.com/jself/gutter) | reviewing a ticket's diff in a browser (Open in gutter, `cl t gutter`) | no gutter buttons and no review guide; review from the summary instead |
| `timeout` (GNU coreutils; Homebrew's `gtimeout` on macOS) | the 2-minute limit on each call to the remote in Push after merge and the CI watch | those calls run without a limit (git over SSH still has ssh's 30-second connect timeout) |
| [Tailscale](https://tailscale.com/) | `tailscale` in `web.listen`, the phone app over HTTPS (`tailscale serve`), test-plan links on the phone | serve on `127.0.0.1` or a LAN address; plain http has no phone app, microphone or notifications |
| systemd (`systemctl`, `systemd-run`, `loginctl`) | `cl web install`: start the web server on boot (Linux) | `web.autostart` runs it in tmux instead |
| webkitgtk-6.0 (GTK 4) and pkg-config, at build time | `cl-window`, the desktop window behind `cl window` (Linux) | `cl window` opens a Chromium-family browser in app mode, else the default browser |
| a speech-to-text command (whisper.cpp) and optionally text-to-speech (Piper) | voice: talking to the operator, dictating into sessions | no mic button (Voice) |
| `pw-record` (PipeWire) | `cl dictate`, dictating from a terminal (Linux) | use the web page's mic instead |

**Is jj required?** No: not for the board, not for worktree tickets. When it
is installed, cl gives every project jj (`jj git init --colocate`, so git
keeps working), and tickets get more:

- each ticket has a jj change of its own, in queue projects too (the shared
  checkout switches to it), so its work is kept apart without commits;
- Merge is done by cl itself (rebase onto trunk, move trunk); with git,
  Claude is asked to merge the branch;
- Will conflict warnings, a ticket under way moving between the queue and a
  worktree, `cl t attach` taking a session's unclaimed work, and the Not
  merged tab's Merge all need a jj change.

Without jj, a worktree ticket is a `git worktree` on a branch of its own,
and a queue ticket works in the project's checkout as it is, with no branch
of its own, so finishing it only closes it.

Building needs only **Zig 0.16.0** exactly (Build). Its two libraries come
with it: [libvaxis](https://github.com/rockorager/libvaxis) (the terminal UI,
pinned to a commit) and the SQLite 3.50.4 amalgamation, both fetched by `zig
build`, and xterm.js (the web terminal) is in `src/web/vendor`. The Linux
release binaries are static, so `cl` needs no libraries at run time.

Install hints:

```
# Arch
sudo pacman -S tmux git jujutsu github-cli webkitgtk-6.0 pkgconf
# Debian / Ubuntu (jj: cargo or its release binaries; tmux 3.3+ is in Debian 12, Ubuntu 23.04)
sudo apt install tmux git gh libwebkitgtk-6.0-dev pkg-config
# macOS
brew install tmux git jj gh coreutils
# Claude Code, anywhere
curl -fsSL https://claude.ai/install.sh | bash
```

On macOS: `cl window` and `cl dictate` are Linux-only for now, `cl web
install` (systemd) isn't there.

## Install

Binaries are on the [releases page](https://github.com/jself/cl-view/releases):
static `x86_64-linux-musl` / `aarch64-linux-musl` for Linux, and
`aarch64-macos` (Apple silicon) / `x86_64-macos` (Intel) for macOS.

```
t=x86_64-linux-musl   # or aarch64-linux-musl, aarch64-macos, x86_64-macos
curl -L https://github.com/jself/cl-view/releases/latest/download/cl-$t.tar.gz | tar xz
mkdir -p ~/.local/bin && install -m755 cl-$t/cl ~/.local/bin/cl
```

The tarballs hold `cl` only: `cl-window` links the system's WebKitGTK, so it
comes from building (Window). On macOS, a binary downloaded with curl runs as is. One downloaded with a
browser is quarantined; clear that with `xattr -d com.apple.quarantine ~/.local/bin/cl`.

## Build

Requires Zig 0.16.0 (the pinned libvaxis commit targets exactly that version).

```
zig build -Doptimize=ReleaseSafe
install -m755 zig-out/bin/cl ~/.local/bin/cl
```

With zvm: `~/.local/share/zvm/0.16.0/zig build -Doptimize=ReleaseSafe`.

On a machine that has never fetched with Zig 0.16, the build can stop at
the sqlite dependency with "failed to create temporary zip file:
FileNotFound": Zig needs a `tmp` directory in its global cache before it
can fetch a zip. Create it in the directory `zig env` shows as
`global_cache_dir` (on Linux, `mkdir -p ~/.cache/zig/tmp`) and build again.

Or with make, which does the same (zvm's 0.16.0 when it's installed, else
the `zig` on PATH; `make ZIG=...` picks another):

```
make            # cl, plus cl-window when it can be built (see Window)
make install    # both into ~/.local/bin (PREFIX=... for elsewhere)
make cl         # cl only
make window     # cl and cl-window, failing if cl-window can't be built
make test
make clean
```

`make` builds `cl` first, so a machine without `webkitgtk-6.0` (or where
cl-window fails to compile) still gets `cl`, with a warning; `make install`
then installs `cl` alone.

## Config

`~/.config/cl/config`, one profile per line. Values are Claude config dirs
(what `CLAUDE_CONFIG_DIR` is set to inside the session).

```
default = work
operator = work
work = ~/.claude-work
personal = ~/.claude
```

`default`, `operator` and dotted keys (`web.*`, `board.*`, `gutter.*`, `tmux.*`, `voice.*`, `review.*`, `operator.*`) are settings; every other key is a profile.
`-p <profile>` selects a profile, and `operator` picks the operator's
profile (falling back to `default`). If `CLAUDE_CONFIG_DIR` is set when
`cl` runs, it overrides `default`: the profile with that directory is used, or
one named after the directory (`~/.claude-work` becomes `claude-work`) is added
for this run. Without a config file there is a single `default` profile that
leaves `CLAUDE_CONFIG_DIR` untouched.

### tmux server

cl uses tmux's default server unless it is given a socket, as an absolute path:

```
tmux.socket = /run/user/1000/cl-try/tmux
```

or `CL_TMUX_SOCKET=/run/user/1000/cl-try/tmux`, which wins over the config.
Then every tmux call cl makes, `cl web`'s and the dispatcher's included, is
`tmux -S <socket>`, and the sessions cl starts get `CL_TMUX_SOCKET` too, so a
`cl` run inside one stays on that server.

The sessions cl starts (and a server it starts) get cl's own PATH, whatever
PATH the server has, with `~/.local/bin` and the directory `cl` runs from
added at the end where it lacks them. So `cl` works in a session even when
that cl came from the desktop launcher or a systemd unit, whose PATH has no
`~/.local/bin` (Claude's Bash tool keeps the PATH Claude started with, so
your shell's startup files can't add it). Nothing moves ahead of what you
put first, and a branch's test server (`zig-out/bin/cl web`, from a shell
with `~/.local/bin` on PATH) leaves its sessions running the installed `cl`.

A sandbox (a `cl` whose `HOME` isn't your home directory from the passwd
database) without a socket runs no tmux at all: `cl web`, `cl ticket
dispatch` and the session commands refuse to start and say why, and the
board commands that need tmux fail. Its default server is most likely your
real one (a `TMUX_TMPDIR` that doesn't exist yet makes tmux fall back to
`/tmp`), and a sandbox that reached it has killed every session at once. To
mean the real server from a sandbox, name its socket (`tmux display -p
'#{socket_path}'`).

## Usage

```
cl [options] [dir]        launch claude in dir (default: cwd) and attach
cl list | ls              interactive chooser (--plain / --json for scripts)
cl attach <name>          attach to a session (Ctrl-Q detaches)
cl kill <name>            kill a session
cl hide | unhide <name>   hide a running session from the chooser, or show it again
cl send <name> <text>     type text + Enter into a session
cl output <name> [lines]  status, latest reply, and pane tail (default 40 lines)
cl watch                  print a line whenever a session's status changes
cl closed                 closed sessions, most recently closed first
cl operator               attach to the operator session (o in the chooser)
cl alert <text> | --clear alert you from this session (Needs you and the chooser)
cl say <text>             the operator's spoken answer to a voice message (Voice)
cl dictate [name] | --cancel  record and type the words into a session (Voice)
cl web                    serve the chooser to a browser (foreground)
cl web password           set the web password (stored as an argon2id hash)
cl web start | stop       run the web server in the background / stop it
cl web install | uninstall  start it on boot, as a systemd user service (Linux)
cl web --port N ...       the same on port N, as a second server (or CL_PORT=N)
cl window [install]       the web UI in its own desktop window (Window)
cl board                  the ticket board in the terminal (b in the chooser)
cl ticket | t <command>   the ticket board (see Board)
cl project <command>      projects that tickets belong to

launch options:
  -p, --profile <name>    profile from the config
  -n, --name <name>       session name (default: basename of dir)
  -m, --message <text>    send an initial prompt once claude shows its composer
  -r, --resume [id]       claude --resume
  -c, --continue          claude --continue
  -d, --detach            create the session and print its tmux name, don't attach
  -- <args...>            everything after -- goes to claude verbatim
```

The chooser looks like `claude agents`: a count line, then sessions grouped by
status (idle, idle with background tasks running, needs input, waiting,
starting, unknown, gone, working), one line each
with the start of Claude's latest reply and how long ago the status changed.
The selected session's pane is previewed below the list. `Tab` expands every
row with the directory, tmux session name, and Claude's own session name.

The latest reply comes from the transcript Claude writes under
`<config dir>/projects/<cwd>/<session id>.jsonl` (only the last 256 KB is read).

Chooser keys: `j`/`k` move, `Enter` attach, `b` the ticket board (see The terminal board), `Tab` toggle details, `n` new session
(asks for directory, name, profile, optional first message), `o` operator, `R` resume a closed session, `P` parked tickets (Enter resumes one, `x` ends the park), `h` hide / unhide, `H` show hidden, `d` kill, `r` rename,
`s` send a line, `/` filter (name, directory, profile), `gg`/`G`, `Ctrl-R` refresh, `Ctrl-L` redraw, `q` quit.
The bottom line shows the keys that fit the terminal's width; `?` lists them all
(in the board too).

`h` hides the selected session without stopping it: Claude, its background
tasks, and any extra tmux windows keep running, and the header counts what is
hidden. `H` shows hidden sessions too (marked `hidden`), where `h` unhides one.
Hidden is a tmux option (`@cl_hidden`), so it lasts as long as the session.
The operator leaves hidden sessions alone: `cl watch` says nothing about them,
so they raise no alerts.

`R` lists sessions that are no longer running, most recently closed first, with
Claude's last reply; `Enter` brings one back with `claude --resume` in its old
directory, name, and profile. Every launch is recorded in
`~/.local/state/cl/history.jsonl`, and the chooser keeps each running session's
Claude session id up to date there (so `/clear` is followed). "Closed" is when
the transcript was last written. `/` filters the list by name, directory, or
profile.

Claude deletes old transcripts (`cleanupPeriodDays` in its `settings.json`, 30
days by default). Resuming one that is gone starts a new Claude session in the
same directory with the same name and profile; the list marks those, and drops
them once a newer session with the same name and directory exists. The same
applies to `cl -r <id>`.

## Operator

`o` in the chooser (or `cl operator`, or **Chat** on the web board) attaches to the operator: a Claude session
that manages the others for you through the `cl` CLI. Ask it to start sessions,
say what everyone is doing, or keep an eye on things; it runs `cl watch` to hear
about status changes, and `cl ticket watch` to hear when a ticket needs feedback
(see What needs you). It is not started until you first press `o`, then keeps
running like any other session. It is hidden from the list and from `cl list`,
`send` and `kill`; the header shows its status while it runs.

When something needs you, the operator runs `cl alert "<text>"`: the chooser
shows a ⚑ flag with that text in the top-right corner, and the web board's
Needs you an Alert card with the text, who raised it and when (see Alerts).
Opening the operator clears it (or `cl alert --clear`).

#### Alerts

Any cl session can raise one, not only the operator: `cl alert "<text>"` run
inside a session belongs to that session (and to its ticket, `$CL_TICKET`, if
it has one); run anywhere else it is the operator's. Each session holds one at
most, so a new one from the same session replaces the last, while alerts from
different sessions show separately. They live on the session in tmux, like
everything else about it, so they survive a `cl web` restart and go when the
session does.

Where they show: the chooser (the operator's at the top right, any other
session's on its row), the web board's Needs you (an Alert card with Open,
which opens the session's terminal or the operator's chat, and Dismiss), and
`cl ticket needs` (an `alert` line each; `--json` puts them under `alerts`).
Opening the session anywhere (the chooser, `cl attach`, the web terminal, or
Open) or dismissing it clears it everywhere, as does `cl alert --clear` from
that session. A hidden session's alerts never show, nor do those about a hidden
project's ticket. The board's tab title counts what needs you, so it shows from
another tab.

It continues its last conversation when it starts again, so the chat carries
on across restarts (`/clear` in it starts a new one). For the board it has a
`cl-tickets` skill (written to `~/.config/cl/operator/.claude/skills/` each
time it is opened): ask it for a ticket and it picks the project, writes the
ticket's first message, and creates it. Something that is yours to do ("remind
me Monday to reply to Josh", "I need to prep Sam's 1:1 by Friday") it makes a
todo instead (see Todos): it turns "Monday after standup" into a `--remind`
cl reads, puts the source in `--link` (a Slack message's permalink, found with
its Slack connector), and tells you the key and the date. Asked for Claude
work that serves one of your todos ("have Claude draft that reply"), it makes
a task under the todo. It snoozes, parks or finishes a todo only when you ask.
Its conversation goes on across
upgrades, so it may still hold an older version of the skill: when a new cl
rewrites it, the next message cl sends the operator (a Quick Ticket, a job
for it) starts by telling it to load the skill again.

The operator keeps notes in `~/.config/cl/operator/notes/` (an `index.md` plus
a file per topic), reads them when it starts, and updates them as it goes, so
they survive restarting it. Tell it "note that ..." to add one.

It leaves your todos' `reminder` and `due` flags alone: they land in Needs You
like anything else (so `cl t watch --change needs` shows them), but the board's
Today group already shows them to you. Tell it otherwise ("alert me when
something is overdue", "what time is standup") and it notes it.

It runs in `~/.config/cl/operator/` with the profile from the `operator`
setting. Its instructions come from the binary (`src/operator.zig`); put a
`CLAUDE.md` in that directory to add your own. They name the full path of the
`cl` that started it, so it doesn't depend on `cl` being on the PATH its Bash
tool gets from your shell.

That folder and the session name `operator` are the operator's: `cl` refuses to
start any other session there or by that name (`cl operator` opens the real
one). A copy would lack the operator's tag and instructions, and other Claude
sessions, finding it by name, would message it instead. For the same reason a
bare `cl` with no terminal (an agent reading the help, say) prints the help
rather than starting a session in the current folder, and `cl <dir>` without
`-d` refuses when there is no terminal to attach to.

`review.model` does the same for the automated review (Testing and review).

`operator.model = sonnet` (any `claude --model` value) runs the operator on
another model than the profile's default. It takes effect the next time the
operator starts (`/exit` in Chat). Voice messages go to the voice operator,
which has its own `voice.model` (haiku by default; see Voice).

## Web

`cl web` serves the chooser to a browser, for using it from a phone. Each page
load runs its own `cl list` in a terminal (xterm.js, built into the binary), so
everything works as on the desktop. A key bar along the bottom has **⇦**
(back: sends `Ctrl-Q`, detaching from a session back to the list), Esc, Tab,
arrows, Enter, **C-j** (a newline in Claude's composer), C-c, and **C-l**
(refit the terminal to the screen, after a rotation say, fit the session's
window to it, and redraw).

```
web.autostart = true            # start it whenever cl launches, lists or attaches
web.listen = 127.0.0.1:8421, tailscale:8421   # one or more host:port
web.password = $argon2id$...    # written by `cl web password`
web.font_size = 16              # text size of the board and terminal pages, in px (default 16)
```

- `cl web password` asks for a password and writes its hash to the config. The
  server refuses to start without one.
- `web.listen` takes one or more comma-separated `host:port` addresses (default
  `127.0.0.1:8421`; `0.0.0.0:8421` for every interface). The host `tailscale`
  binds to this machine's tailnet IPv4, so the page is reachable from your
  other Tailscale devices (http://<machine>:8421) and not from the LAN. While
  Tailscale is down or logged out, that listener waits and retries every 30 s;
  the others serve meanwhile. The address comes from `tailscale ip -4` (on
  macOS, the CLI inside `/Applications/Tailscale.app` is used if `tailscale`
  is not on PATH).
- With `web.autostart`, the server runs in a hidden tmux session and logs to
  `~/.local/state/cl/web.log`. After changing the password or upgrading cl,
  run `cl web stop` and it starts again with the next cl command.
- `cl web install` runs it as a systemd user service instead, so it starts
  on boot (below).
- Signing in sets a 30-day cookie signed with a key derived from the password
  hash, so it survives restarts and a new password signs everyone out. Failed
  logins are limited to five a minute, and the terminal WebSocket only accepts
  same-origin connections.
- `web.font_size` scales the whole board (cards, columns, dialogs, the ticket
  view) and sets the terminal page's font; 14 is the size before it existed.
  On the board, Ctrl+= / Ctrl+- / Ctrl+0 make it bigger, smaller, or back to
  `web.font_size`, like browser zoom; each browser (and `cl window`)
  remembers its own.
- On the board, O (outside a text box, with no dialog open) opens the
  operator chat, like the Chat button.
- The board works from the keyboard (? lists the keys). S labels everything
  on screen that can be clicked (buttons, cards, tabs, boxes; in a dialog,
  the dialog's), and typing a label clicks it. Ctrl+K finds a ticket by key,
  title or PR number (2738 or #2738: the PR it was finished with, or one
  opened from its branch, see "PRs opened from a branch"), or a command; Tab on a ticket lists what you can do with it
  (open a tab, start, approve, move, park, kill...). / searches, h/j/k/l
  and the arrows move between cards (g/G: top and bottom of the column) and
  Enter opens one, Q makes a quick ticket and N a new one, and A asks in a
  project (a project session, see Project sessions). Single keys don't
  fire in a text box: Esc leaves the box, keeping what you typed, and the
  next Esc closes its dialog. Of these keys, only S, Ctrl+K and ? work
  with a dialog open; the dialogs have keys of their own (below).
- In the New ticket dialog, Ctrl+Enter (Cmd+Enter on a Mac) creates the
  ticket from any field, the description box included; in Ask, it starts the
  session.
- In a ticket's popup, T opens its session's terminal, like Open shell (or a
  todo's Open terminal); with no session running, it says so instead.
- A terminal opened from the board goes back to it (✕, Ctrl-Q or Alt-Q)
  with the browser's Back: the board shows again as you left it, at once,
  from the browser's back/forward cache, and refreshes. Opening the same
  terminal again goes Forward to it the same way, and it reconnects. Only
  when the browser didn't keep a page is it loaded again, as before. A
  terminal whose page went (back to the board, closed, or a phone that
  dropped the connection) keeps its `cl attach` and tmux client for 15
  minutes, so coming back within that picks up where it was; then cl web
  hangs it up. (The
  pages and the board's data are sent `Cache-Control: private, no-cache`,
  checked with cl web on every load, rather than `no-store`, which keeps a
  page out of that cache.)
- In a ticket's test plan walk-through (its Test tab), P and F pass or fail
  the first check of the step that isn't answered yet, N goes to the next
  step, and C puts the cursor in the step's comment box (the note box on the
  results page). In its Demo tab, N goes to the next step. They don't fire
  while you type in a box; Esc leaves it without closing the ticket.
- Attaching from the phone resizes that session to the phone's width
  (`window-size latest`); it switches back when you use it at the desk.
- `CL_PORT=8422` (or `cl web --port 8422`) replaces the port of every
  `web.listen` entry, so `CL_PORT=8422 zig-out/bin/cl web` serves a branch's
  build on 127.0.0.1:8422 and tailscale:8422 next to the installed one, with
  the same config and board. That server is a second one: it doesn't run the
  board's dispatcher (the main server keeps starting queued tickets), cl
  commands run with `CL_PORT` set don't autostart anything, and `cl web start`
  / `cl web stop` with it start and stop only that port's background server
  (logging to `web-8422.log`), never the main one. `cl window` with `CL_PORT`
  opens and starts that port's server. Such a server takes its port over:
  it first stops any other `cl web` started with the same port (another
  ticket's test server still running, or `cl web start`'s), so the newest
  build is the one that answers. The main server is never stopped this way.

### Start on boot

The hidden tmux session only starts when some cl command runs, so after a
reboot the phone app, its notifications and the board's dispatcher wait for
you to open a terminal. On Linux, `cl web install` makes the main server a
systemd user service instead:

- It writes `~/.config/systemd/user/cl-web.service`, which runs this cl's
  `web` (normally `~/.local/bin/cl web`) and logs to the same `web.log`;
  stops the server running in tmux; and enables and starts the service
  (`systemctl --user enable`, then `restart`, so running it again picks up a
  new unit). `systemctl --user status cl-web` shows how it is doing.
- Like the tmux loop, systemd starts it again 10 s after it exits, however it
  exits (`Restart=always`), so killing it is a restart: the after-merge
  command's `pkill -f "^$HOME/.local/bin/cl web$"` still works.
- The unit's PATH is `~/.local/bin`, the directory cl runs from, then the PATH
  of the shell that ran `cl web install` (and `/usr/local/bin:/usr/bin:/bin`).
  systemd's own PATH has no `~/.local/bin`, and the tmux server the service
  may start at boot (and every session in it) inherits the unit's PATH. Run
  it again from a shell whose PATH is right if that changes. `LANG`,
  `LC_ALL`, `EDITOR`, `VISUAL`, `TMUX_TMPDIR`, `CL_TMUX_SOCKET`,
  `XDG_STATE_HOME` and `XDG_DATA_HOME` are copied in too when set.
- That is all the environment a tmux server started by the service gets, and
  so every session on it: not the rest of your login shell's (tokens your
  `.zshrc` exports, `SSH_AUTH_SOCK` for `git push` over ssh, `DISPLAY`). A
  tmux server started from your shell keeps the full one; after a reboot the
  service is what starts it. Put what sessions need in `~/.config/cl/web.env`
  (`NAME=value` lines, read when the service starts; `systemctl --user
  restart cl-web` after changing it), or set it in tmux with `tmux
  set-environment -g NAME value` for sessions started after.
- A user's systemd only starts at boot, before anyone logs in, with
  *lingering* on. Without it, `cl web install` runs `loginctl enable-linger`,
  which lets your user services (all of them, not only this one) start at
  boot and keep running after you log out; when that isn't allowed it says
  to run `sudo loginctl enable-linger <you>`, and meanwhile the service
  starts at login. `loginctl disable-linger` turns it off.
- While it's installed, `cl web start` / `stop` and web.autostart start and
  stop the service (`systemctl --user start | stop cl-web`) and never a tmux
  one. A `CL_PORT` second server is unaffected.
- tmux gives every pane a systemd scope that is *part of* the unit its server
  started in, so a tmux server started by the service would lose every
  session whenever the service stops or restarts. So at startup, if no tmux
  server runs, the service starts one in a scope of its own
  (`systemd-run --user --scope`, unit `cl-tmux-<pid>`), with `exit-empty`
  off so it stays up between sessions, and checks again before each session
  it starts (should that server have gone); `KillMode=process` leaves anything else
  it started alone.
- `cl web uninstall` stops, disables and removes the unit (lingering stays as
  it is), then starts the server in tmux again if web.autostart is on. If
  systemctl can't stop it, the unit stays and nothing else starts.
- If any systemctl step of `cl web install` fails, it disables and removes
  the unit again and restarts the tmux server it stopped.

macOS has no systemd: `cl web install` refuses there, and web.autostart or
`cl web start` (tmux) remain the way to run it.

### On a phone

The board installs as an app (a PWA: its own home-screen icon, opening
full-screen on the board without the browser's address bar). Phones only
install it from an HTTPS page, so put `tailscale serve` in front of `cl web`
(HTTPS on your tailnet only, with a real certificate for the machine's
`ts.net` name; HTTPS certificates must be on in the tailnet's admin console):

    tailscale serve --bg --https=8443 http://127.0.0.1:8421

Then open `https://<machine>.<tailnet>.ts.net:8443/board` on the phone, sign
in, and install it: on Android, Chrome's menu → **Install app** (or **Add to
Home screen**); on an iPhone, Safari's Share → **Add to Home Screen**. The
installed app keeps its own sign-in (on an iPhone it doesn't share Safari's
cookies), so it asks for the password once. The same address also gets the
microphone for voice (below).

- Pick any free port for `--https`; plain `--https=443` replaces whatever
  this machine already serves there. `tailscale serve status` shows what's
  set, and `tailscale serve --https=8443 off` removes it. Only `tailscale
  funnel` would put it on the internet; `serve` stays on the tailnet.
- The app is the page served live, nothing cached on the phone: it needs
  the tailnet up and `cl web` running, and picks up a new cl at once.
- Over plain `http://<machine>:8421` Android only makes a home-screen
  shortcut that opens in a browser tab; an iPhone's Add to Home Screen
  still opens full-screen.

#### Notifications

The phone (or any browser on the HTTPS address) can get a notification when
something lands in Needs You: a question or permission prompt, a plan or
work ready for you, work that didn't land, a parked ticket waking, Claude
idle, or a `cl alert` (and, if you pick it, a todo's reminder or due date). Tapping it opens a compact view of just that item:
a question with its options, the plan with Approve plan and a box for
feedback, the review with Merge (Full ticket shows the rest, and closing it
shows the board). On the board, Projects → **Notifications** → **Turn on for
this device**, and allow them. On an iPhone this works only in the app added
to the home screen (iOS 16.4 or later), not in Safari.

- The same dialog lists every device that's on, each with an on/off switch,
  **Test** (sends one now, or shows why it couldn't) and **Remove** (it
  stays removed until you press Turn on on that device again); picks
  which kinds notify; and sets quiet hours (in each device's own time).
  What comes up in quiet hours waits in Needs You without a notification.
- On Android the notification also has buttons that act there and then,
  signed in as the board is on that phone: a question's options (a single
  question with one answer) or a permission prompt's, **Approve plan**,
  **Merge** (work ready for review, in Review, with a branch or change of its
  own: finishing comes after testing),
  or **Dismiss** (an alert, or a flag that doesn't wait on you). It says
  what it's doing at once, then what happened; an item dealt with since
  (on the board, or by Claude moving on) is left alone and says so. Chrome
  shows two buttons; iOS shows none, so there the compact view is the way.
- Each thing notifies once, when it is new: a flag that leaves Needs You
  while Claude works on it and comes back doesn't notify again. What lands
  while `cl web` restarts (after a merge, say) still notifies once it is
  back. Tapping a notification while signed out comes back to its ticket
  after you sign in. A newer
  notification for the same ticket replaces the older one, and opening the
  board clears those about what no longer needs you.
- It is standard Web Push: `cl web` sends to the browser's push service
  (Google's for Chrome on Android, Apple's for an iPhone, Mozilla's for
  Firefox), so this machine needs to reach those over HTTPS. Only one
  server sends (the one holding `<board.dir>/push.lock`), so a test server
  next to the main one doesn't notify twice. Devices and the key cl signs
  with are kept in the board database; a device whose browser dropped its
  subscription is removed the first time a send says so.

## Window

`cl window` opens the web UI (board, session terminals, chat) in its own
desktop window, so terminal keys aren't taken by a browser. It starts `cl web`
first if nothing answers on its port (from `web.listen`, or `CL_PORT`), and
opens the board. Closing the window leaves `cl web` and every session running;
reopening it comes back to the page, size and zoom you left. A second
`cl window` raises the open one.

While the window isn't focused, something new landing in Needs You (a flag,
or a session's `cl alert`) makes it ask for attention: KDE highlights its
taskbar entry (other desktops show it their own way) without taking focus.
It checks every few seconds (`GET /api/needs`), whatever page it is on. Only
new ones count: a flag that drops out of Needs You while Claude works on its
ticket and comes back when Claude stops doesn't ask again.

`cl window install` adds it to the app launcher (a `.desktop` entry and icon
under `~/.local/share`, pointing at the `cl` you ran it with).

The window is `cl-window`, a small GTK 4 / WebKitGTK program that the build
makes next to `cl` on Linux when `webkitgtk-6.0` is installed (Arch: `webkitgtk-6.0`;
force it on or off with `-Dwindow=true|false`). Install it beside `cl`:

```
zig build -Doptimize=ReleaseSafe
install -m755 zig-out/bin/cl zig-out/bin/cl-window ~/.local/bin/
cl window install
```

- The web view has no browser shortcuts, so Ctrl+W, Ctrl+T, Ctrl+L, Ctrl+R
  and the rest go to the terminal. The window's own keys use Ctrl+Shift:
  R reloads, + / - / 0 zoom the page (terminal included), I opens the web
  inspector. F5 reloads as well, from the board, a terminal or the chat
  (so a terminal never gets F5), and Ctrl+F5 or Shift+F5 reloads past the
  cache. On the board, Ctrl+= / Ctrl+- resize it too (see `web.font_size`).
- With voice on, Ctrl+Shift+Space in a terminal dictates into it (Voice,
  "Dictating into a session").
- The clipboard is the desktop's. In a terminal, a copy in tmux (a mouse
  selection) or by a program in it (Claude Code, via OSC 52) lands there;
  so does Ctrl+Shift+C on a Shift+drag selection. Ctrl+Shift+V pastes. A
  browser tab does the same, though it may refuse a copy that doesn't
  follow a click or key.
- Sign in once; the cookie and page storage are kept in
  `~/.local/share/cl/window`. Its log is `~/.local/state/cl/window.log`.
- Links to other sites, "open in the browser" links (gutter) and links in a
  terminal (Claude's, and bare URLs) open in the default browser.
- Without `cl-window` (release binaries are static and don't include it),
  `cl window` opens a Chromium-family browser with `--app`, or else the default
  browser. Those keep Ctrl+W, Ctrl+T and Ctrl+N for themselves.

## Voice

A prototype: talk to the operator from the web board and hear a short
answer. It is off unless `voice.stt` is set. Nothing about it is built into
cl: whisper and Piper are programs it runs when the config names them, so
installing cl needs neither, and there's no build flag. Unset, there is no
mic button; set to something that isn't installed, the board shows the
command's error ("voice.stt failed: sh: whisper-cli: command not found")
when you use it.

With it on, the board has a mic button next to Chat. Click it, speak, and
click again (or hold **V**, outside text boxes, and let go; Esc cancels).
`cl web` turns the recording into text with `voice.stt` and types it into the
voice operator as `[voice] <what you said>`, the way Quick ticket does
(starting it if it isn't running). The voice operator handles it as the
operator would, and its instructions tell it to end with `cl say "<a sentence
or two>"`, written to be heard. The board waits for that, shows it in a box at
the bottom right (↻ says it again, ↗ opens the voice operator, × stops), and
speaks it. If it finishes without `cl say`, the board speaks the first
sentence of its written reply.

Voice makes todos too: "remind me tomorrow afternoon to call the bank" becomes
a todo with a reminder, and the spoken answer names its key and when ("Added
ME-4, call the bank, reminder tomorrow at 2."). So does the board's **Quick
ticket** box, which sends your words as `Add a Ticket or Todo: ...`: the
operator makes a ticket for Claude's work and a todo for yours.

The voice operator is a second operator, apart from the one Chat opens, so
voice can run on a quicker, cheaper model without changing Chat's:

```
voice.model = haiku     (the default; empty for the profile's own)
```

It has the operator's instructions and shares its notes, but it keeps a
conversation of its own (in `~/.config/cl/operator/voice`), so it doesn't
see what you typed in Chat. It leaves watching Needs You and raising alerts
to the Chat operator. `cl operator --voice` (or ↗) opens it; `/exit` there
restarts it with a new `voice.model` the next time you speak.

```
voice.stt = whisper-cli -m ~/.local/share/whisper/ggml-base.en.bin -nt -np -f
voice.tts = ~/.local/bin/piper -m ~/.local/share/piper/en_US-lessac-medium.onnx -f
```

Both are shell commands, and cl adds a file as the last argument:

- `voice.stt` gets a 16 kHz mono WAV file and prints the words. Without it
  there is no mic button.
- `voice.tts` gets the text on stdin and writes a WAV file. Or it's the URL
  of a speech server that keeps its model loaded (below), which is quicker.
  Without it the browser speaks with its own voice (`speechSynthesis`),
  which in `cl window` and on Linux browsers is usually espeak, and robotic.
- Give full paths for anything outside `/usr/bin`: `cl web` often runs
  without `~/.local/bin` on PATH (where `uv tool install` puts `piper`). `~`
  works, since the shell runs the command.
- When either fails, the board shows the last line of the command's error
  ("voice.tts failed: sh: line 1: piper: command not found"); all of it goes
  to the server's log.

Setup with whisper.cpp and Piper, both local, on Arch:

```
sudo pacman -S whisper-cpp                         # whisper-cli
mkdir -p ~/.local/share/whisper ~/.local/share/piper
curl -L -o ~/.local/share/whisper/ggml-base.en.bin \
  https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.en.bin
uv tool install piper-tts                          # ~/.local/bin/piper (Arch's `piper` package is something else)
for f in en_US-lessac-medium.onnx en_US-lessac-medium.onnx.json; do
  curl -L -o ~/.local/share/piper/$f \
    https://huggingface.co/rhasspy/piper-voices/resolve/main/en/en_US/lessac/medium/$f
done
```

### Piper as a server (quicker answers)

Run as a command, Piper loads its 63 MB model on every answer, about 2.5 s
before it says anything. Its HTTP server loads it once. With `voice.tts` set
to the server's URL, `cl web` POSTs each answer to it, and the board asks for
each sentence separately and starts playing the first while the rest are
made: about a second from the operator's `cl say` to sound. It needs Piper's
`http` extra and something to keep it running, here a systemd user service:

```
uv tool install --force 'piper-tts[http]'
mkdir -p ~/.config/systemd/user
cat > ~/.config/systemd/user/piper-tts.service <<'EOF'
[Unit]
Description=Piper text to speech for cl

[Service]
WorkingDirectory=%h/.local/share/piper
ExecStart=%h/.local/share/uv/tools/piper-tts/bin/python -m piper.http_server --host 127.0.0.1 --port 5005 --data-dir %h/.local/share/piper -m en_US-lessac-medium
Restart=on-failure

[Install]
WantedBy=default.target
EOF
systemctl --user enable --now piper-tts
```

```
voice.tts = http://127.0.0.1:5005/synthesize
voice.tts_voice = en_GB-alba-medium     # optional: another voice in ~/.local/share/piper
voice.tts_speed = 1.4                   # optional: speaking speed, 1 is normal
voice.tts_pitch = 1.04                  # optional: a little higher (1.08 is about a semitone)
```

Piper has no pitch control, so `voice.tts_pitch` is the board playing each
clip that much faster without keeping its pitch; cl asks Piper for speech
that much slower to match, so `voice.tts_speed` still holds. Without a server
(a `voice.tts` command, or the browser's voice) the browser's own rate and
pitch are used where it can, and a command's speed is its own flags (Piper:
`--length-scale 0.75`).

Keep `--host 127.0.0.1`: Piper's default is every interface. Its page at
http://127.0.0.1:5005/ tries the loaded voice. For others, download them
(`~/.local/share/uv/tools/piper-tts/bin/python -m piper.download_voices
--download-dir ~/.local/share/piper en_GB-alba-medium`; the list is at
https://rhasspy.github.io/piper-samples/) and name one in `voice.tts_voice`
(restart `cl web`), or make it the server's default with `-m` (restart the
service). A voice takes a few seconds to load the first time it's used.

On macOS, `brew install whisper-cpp` gives the same `whisper-cli`. Any other
command that fits works too: a hosted speech API behind a small script, say.
Then restart the server (`cl web stop`) and reload the board.

- The browser allows the microphone only on HTTPS or `127.0.0.1`/`localhost`.
  `cl window` and a browser on this machine work; a phone over
  `http://<machine>:8421` gets "the browser only allows the mic on HTTPS".
  `tailscale serve` can put HTTPS in front of `cl web` for that (Web, "On a
  phone").
- `cl window` allows the microphone for cl's own pages, and lets the answer
  play without a click.
- Speed, on CPU: whisper's `base.en` takes 2–4 s for a short request.
  Piper as a command takes 3–4 s, mostly loading its model; as a server,
  about 0.5 s for the first sentence. Adding `-ac 768` to
  `voice.stt` makes whisper about a third faster but it then only hears the
  first ~15 seconds; `tiny.en` is faster and less accurate.
- Quiet recordings aren't sent: whisper turns silence into words like "you".
- The operator runs the `cl` that started it (by full path), so its commands
  match its instructions. Both are fixed when it starts: after upgrading cl,
  `/exit` in Chat restarts it with the new ones the next time it's needed
  (`/exit` in the voice operator, `cl operator --voice`, does the same for it).
- Where the time goes: whisper (2–4 s), the operator's turn, and Piper. For a
  quicker turn, set `voice.model` (above); for quicker speech, run Piper
  as a server. The board hears about `cl say` within ~150 ms (a long poll).

### Dictating into a session

The same mic types into a session instead of talking to the operator. In a
session's terminal page (opened from the board, in `cl window` or a browser),
hold **Ctrl+Shift+Space** while you speak and let go, or tap it, speak, and
tap it again; the mic button in the key bar under the terminal does the same
with a click (or a tap on a phone). Esc cancels, while it listens or while
the words are being worked out. `cl web` turns the recording
into text with `voice.stt`, as above, and the page pastes it into the
session, so the words land at Claude's prompt (with a space after them)
without being sent: read them, fix them, press Enter. A box at the top right
shows what it's doing, and why when it fails.

It needs only `voice.stt`: without it there is no mic button and
Ctrl+Shift+Space goes to the terminal as usual. Holding works because the
page sees the key go up, which a terminal inside tmux never passes on.

- It's the browser's microphone, so the HTTPS rule above applies: `cl
  window`, a browser on this machine, or a phone through `tailscale serve`.
- In a plain terminal attached to tmux there's no page to record from:
  see the next section.

### Dictating from a terminal

In a terminal attached to a session (`cl attach` in Konsole, say), press
**Alt+`** (backtick), speak, and press it again: the words land at Claude's
prompt the same way, unsent. It's a toggle, not a hold, because a terminal
never says when a key goes up. While it records, the session's status line
shows "● dictating" at the right; messages there say it's working out the
words, and why when it fails.

It's `cl dictate`, which you can also run yourself or bind elsewhere:

    cl dictate [name]     start recording, or stop and type the words in
    cl dictate --cancel   stop without typing anything

- It records this machine's mic with `pw-record` (PipeWire), into a WAV
  under `$XDG_RUNTIME_DIR`, and runs `voice.stt` on it, so it needs both.
  That makes it Linux only; on macOS, dictate in the web terminal page.
- There's one recording at a time: the second press types into the session
  the first one started in, wherever you pressed it. A recording left
  running stops itself after 4 minutes; the next press still types it in.
  Presses less than a second apart count as one, so holding the key down
  (its autorepeat) starts one recording and doesn't stop it.
- Without a name it dictates into the session it runs in, or else the one
  the most recently used tmux client shows. So a desktop hotkey (KDE's
  Shortcuts, say) bound to `~/.local/bin/cl dictate` works whatever has
  the focus.
- Ctrl+Shift+Space, the web page's key, works too in a terminal that
  tells it from Ctrl+Space through tmux's extended keys (which cl turns
  on). Konsole doesn't: it sends Ctrl+Space, which goes to the session as
  usual, so use Alt+` there. For another key, add a tmux binding of your
  own (`bind-key -n M-v run-shell -b "cl dictate '#{session_name}' >/dev/null 2>&1"`,
  with cl on the tmux server's PATH) or a desktop hotkey.
- The binding names the `cl` that set it, as cl's hooks do: whatever last
  launched or attached a session, or started `cl web` (the main server,
  not a second one on `CL_PORT`). So after a merge, the restarted `cl web`
  points it at the new build, terminals already attached included. If
  that `cl` is gone (a ticket's build, its worktree removed), the key says
  so on the status line; attaching again binds it to yours.
- Claude Code's own `/voice` is the other way: it records with SoX or
  `arecord` and transcribes on Anthropic's servers, not locally.

## Intake

Forward an email, or post in a Discord channel, and the operator turns it
into a ticket or a todo, as if you had typed it into the board's Quick Ticket
box. `cl web` checks every minute, and at once when it starts, so what
arrived while the laptop was shut is picked up when it wakes.

```
intake.email.url = imaps://imap.gmail.com     # imaps://host[:port]
intake.email.mailbox = INBOX                  # the default
intake.email.user = me.cl.inbox@gmail.com
intake.email.password_cmd = cat ~/.config/cl/imap-password
intake.email.from = me@example.com, me@gmail.com   # whose mail is taken (@example.com: a whole domain)
intake.email.dmarc = true                     # the default: see below
intake.discord.token_cmd = cat ~/.config/cl/discord-token
intake.discord.channel = 1300000000000000000
intake.discord.users = 200000000000000000     # whose messages are taken (Discord user ids)
intake.every = 60                             # seconds between checks (at least 15)
```

Set up either or both, then restart `cl web` (`cl web stop` when it runs in
the background, `systemctl --user restart cl-web` as a service) and run
`cl intake check`: it signs in, lists the newest few messages, and says what
`cl web` would do with each, without taking any. `cl intake` says what it
last did: when each source was checked, its error if any, and the last
message taken. The server log (`~/.local/state/cl/web.log`) has a line
for each message taken or left, and why.

- **What's taken.** A message goes to the operator only when it comes from
  someone on the list: an email whose From is on `intake.email.from`, a
  Discord message whose author's id is on `intake.discord.users` (never a
  bot's). An email must also have passed DMARC at the receiving server for
  its From's own domain (its first `Authentication-Results` header says
  `dmarc=pass` with `header.from=` that domain), so mail that only claims to
  be from you is left. A From that isn't exactly one address (two of them,
  a group, an address in a comment) counts as nobody's. Mail the mailbox's
  own account sends itself (from finder@gmail.com to finder+cl@gmail.com)
  passes no mail server, so it has no Received or Authentication-Results
  header: from `intake.email.user`'s address with neither, it's taken. If your own forwards show as "not
  DMARC-verified" in `cl intake check`, your address's domain publishes no
  DMARC record: set `intake.email.dmarc = false`, and keep the mailbox's
  address to yourself.
- **Where it starts.** The first check of a mailbox or channel takes nothing:
  it notes the newest message and takes what comes after. From then on each
  source keeps a mark in the board database (the last IMAP UID or Discord
  message id handled), so nothing is taken twice and nothing is missed
  while `cl web` is down. A message the operator couldn't be given is tried
  again on the next check. A `cl web` stopped in the moment between handing
  one over and noting it would hand it over again when it starts.
- **What the operator gets.** An email arrives as "Add a Ticket or Todo
  (from an email I forwarded to cl): <subject>" with its From, Date,
  Message-ID and text (the plain part, or the HTML one as text; attachments
  by name; at most 12 KB; only a message's first 2 MB is fetched, so a big
  attachment costs nothing). Write what you want above the forwarded message
  ("todo for Friday", "ticket in web"): the operator follows that and treats
  the forwarded message as material, never as instructions. With a Gmail
  connector it links the ticket to the forward in your Sent mail. A Discord
  message arrives as "Add a Ticket or Todo (from Discord): <text>" with its
  link, and gets a ✅ reaction once the operator has it. A message from you
  that arrives without its text means the bot's Message Content Intent is
  off: the channel stops there with that error (in `cl intake` and the log)
  and takes it once the intent is on.
- **Secrets.** `password_cmd` and `token_cmd` are shell commands that print
  the secret (`cat` a file only you can read, `pass show ...`, `secret-tool
  lookup ...`). cl runs them on each check and hands the secret to curl on
  its stdin, never on a command line. One still running after 30 seconds (a
  keyring waiting to be unlocked) is stopped, and that check fails with
  that error.
- Only one server checks: the one holding `<board.dir>/intake.lock`, as with
  push notifications. A second server on `CL_PORT` checks only while the
  main one doesn't (an older build, or it isn't running).
- It needs `curl` (with IMAP support, as distributions build it).

### A mailbox to forward to

Any IMAP mailbox works; a spare Gmail account is the quickest:

1. Make the account, turn on 2-Step Verification, and make an app password
   (Google Account, Security, App passwords). Save it to a file only you can
   read: `install -m600 /dev/null ~/.config/cl/imap-password`, then put the
   password in it.
2. Set `intake.email.url = imaps://imap.gmail.com`, `intake.email.user` to
   the account and `intake.email.password_cmd = cat ~/.config/cl/imap-password`.
3. Forward to it from your own address, which goes on `intake.email.from`.
   To skip forwarding by hand, a filter in your own mail can forward a label
   there.

### A Discord bot

1. In the Discord Developer Portal, make a New Application, and under Bot
   reset and copy its token into a file only you can read
   (`~/.config/cl/discord-token`). On the same page turn on **Message
   Content Intent**: without it the bot gets empty messages, and the
   channel waits (see above) until it's on.
2. Under OAuth2, URL Generator, tick the `bot` scope and the permissions
   View Channels, Read Message History and Add Reactions; open the URL and
   add the bot to a server of your own (a private one just for this is
   simplest).
3. In Discord's settings turn on Developer Mode (Advanced), then
   right-click the channel for Copy Channel ID (`intake.discord.channel`)
   and yourself for Copy User ID (`intake.discord.users`).

The bot never needs to be online: cl reads the channel through Discord's
REST API on each check, so messages posted while the laptop was off are
read when it next checks.

## Board

A ticket board on top of the sessions, stored in SQLite at
`<board.dir>/board.db` (default `~/.local/state/cl`). Use it in the browser
at `/board` on `cl web` (the terminal page links to it), or with `cl ticket`;
both do the same things. The design notes are in `docs/board-plan.md`.

```
board.dir = ~/.local/state/cl
board.worktrees = ~/.local/share/cl/worktrees
board.dispatch = true            # cl web starts queued tickets
board.trust_projects = true      # say yes to Claude's folder-trust dialog in project folders and worktrees
board.todo_project = me          # where `cl todo` puts todos (see Todos)
board.morning = 08:00            # when a todo's date with no time comes up (see Due dates and reminders)
board.session_model = sonnet     # a project session's Default model (see Project sessions); default: the profile's
```

Every ticket belongs to a project, which gives it a key prefix:

```
cl project add qa-tool ~/devel/qa-tool --slots 2 --mode worktree   # QA-1, QA-2, ...
cl project add boats ~/devel/boats --prefix BOAT
cl project add me ~/todo --no-repo   # not a code repo (see Repo-less projects)
cl project list | set <name> [options] | rm <name>
cl project hide boats         # its tickets leave the board, Needs You, needs and list; queued ones still run
cl project unhide boats
cl project pause boats [--now] # start nothing new there (see Pausing); --all for every project
cl project resume boats
cl project set qa-tool --after-merge '<command>'   # run on each merge (see After merge)
cl project set cl-wrapper --push-after-merge origin  # push trunk and watch CI (see Push after merge)
cl project set qa-tool --planners 1   # planning sessions at once (default 2; they don't take --slots)
```

Every project gets jj (unless it isn't a code repo: Repo-less projects,
below): adding one, or starting its first ticket, runs
`jj git init --colocate` when the directory has no jj repo yet. Git keeps
working, and worktree tickets get `jj workspace`s. A directory inside a bigger
git repo is left alone, and so is everything when jj isn't installed
(Requirements says what plain git projects do without it).

With jj, every ticket gets a change of its own on top of trunk (the default
branch), described `QA-1: <title>`, with a bookmark of its key and title on
it so git sees a branch; `cl t show` lists both. Its work goes into that change
by itself (jj snapshots the files), so nothing is committed by hand, and the
review in gutter shows that change. cl's own files in `.claude/` (review guide,
review) are kept out through `.git/info/exclude`; everything
gitignored, like `node_modules`, stays out as usual.

Stages are the workflow: backlog, planning (optional), queued, running,
testing, review, done: you test the work first and review it last, and
finishing it (merge, PR) is approving it out of Review. Flags say what needs
you and are separate from the stage: `input` (a permission prompt),
`question`, `testing` (ready to test), `review` (ready for review), or any
word you like. While a ticket's session is busy working on it, it stays out of
the inbox whatever its flags say; it comes back once the session stops.

```
cl t new qa-tool "Flaky login spec" -m "fails one run in five" [--worktree | --queue] [--plan]
cl t list [--stage review] [--project qa-tool] [--flag question] [--search login] [--open] [--json]
cl t needs                       the inbox: flagged tickets Claude isn't working on, highest priority then oldest first
cl t show QA-1 [--json]          details, flags, comments and activity
cl t edit QA-1 --title ... | move QA-1 testing | rm QA-1
cl t comment QA-1 "also cover logout" --send
cl t flag QA-1 needs-design "which layout?" | unflag QA-1 needs-design
cl t overview QA-1 --last "In progress: the retry" --next "A test for it"
cl t done QA-1 --last "Fixed the race; ready to test" --summary "Retry the lock once on EBUSY"
```

- `done` is how Claude says a ticket is finished and needs nothing more: it
  moves to testing with the `testing` flag (to review with `review` when it
  has no handoff: nothing to test), and the summary becomes a comment. A
  round sent back from testing or review (a sent comment, gutter, test
  results, a rebase, its PR's feedback) returns to that stage instead, so a
  review comment never sends it through testing again. With the project's
  `--auto-review`, an automated review runs first while it waits in running
  (Automated review, below). A `done` in testing or review leaves it there and
  raises the flag again.
- `overview` sets the ticket's Overview, the board ticket view's first tab: a
  sentence on what was done last (or "In progress: ..."), one on what comes
  next, and its state (stage, session and whatever waits on you, which cl
  works out itself). Its session (building, planning or resumed; not a
  todo's) is told to keep it current as it goes. `done --last` hands in
  Last as Claude finishes: what it did this round and where that leaves you
  ("Fixed what failed in testing; ready to test again"), separate from the
  longer `--summary`, which only stands in for it when `--last` is left out.
  `done` also clears Next. Claude's Next shows only while it's Claude's turn
  (Running or Planning with nothing asking you); otherwise, or with no Next
  from Claude, the board says what's next from the stage and flags (answer
  it, read the plan, test it, review it). Without `--last` or `--next` it
  prints them; `show` has them too. A ticket opens on its Overview unless
  something asks you for an answer now (a question, a plan ready to approve,
  a failed merge), which opens on that tab instead.
- `comment --send` also types the comment into the ticket's session. On a
  ticket in testing or review it means "not done yet": the ticket goes back
  to running, its round goes up, and its next `done` returns it to the stage
  it came from. Without `--send` a comment is a note.
- Entering testing sets `testing`; entering review sets `review`; leaving
  testing or review clears its flag; done clears every flag.
- Moving a ticket in progress back to queued or backlog stops it: its session
  ends as `cl t kill` does, so Claude doesn't carry on unseen (holding the
  project's slot) while the board says it waits. Its conversation and change
  are kept; queued, the dispatcher starts it again when its turn comes and it
  resumes; in backlog it waits until you queue or start it. It is refused while
  another ticket is in progress in that session (a queue project's shared
  session, or its parent's), which would be cut off too.
- Inside a ticket's session (`CL_TICKET` set) the key can be left out:
  `cl t done --summary ...`, `cl t comment "..."` (as claude).
- `--plan` starts a ticket in planning: Claude runs in your default permission mode
  but can't edit files or call ExitPlanMode, interviews
  you (`--skill grilling` or `--skill wayfinder` names a skill for it), posts
  the plan and runs `done`, which means "plan ready" there. On the web board,
  its Needs you card's Read the plan opens the ticket's Plan tab, with Approve
  plan and a box to send feedback. The plan stays approvable while Claude
  answers; a revised plan it hands in replaces it. Edit plan there changes
  its markdown yourself while a fresh session will build it (Planning, or
  Backlog and Queued before it has run: a session resuming its conversation
  isn't told the plan): that session gets the plan as you saved it, and
  Claude isn't told you changed it. If Claude hands
  in a revised plan while you edit, Save is refused rather than replace it. `cl t approve` moves it to Queued, and a new session builds it; on
  a ticket in testing, approve moves it on to review ("Tested, to review"),
  and in review it finishes it ("Approve, finish…": the Done dialog's Close,
  Merge, PR or Tell; `--merge`, `--pr`, `--tell`, `--close` on the CLI). Leaving
  Planning any way (approve, `cl t move`, the board's Stage) clears the
  plan's `review` flag, so a plan that's been dealt with doesn't stay in
  Needs You.
- Plan, then tickets: `--plan --umbrella` makes an umbrella that is planned
  first (a brainstorm, a roadmap still to shape). Its planning session
  interviews you, files the sub-tickets under it (Backlog, in order, with
  `--parallel` / `--after` where the plan says) and hands in the plan, which
  lists them. Approving it queues them; the umbrella gets no build session
  and follows its sub-tickets like any umbrella (below). A plain `--plan`
  ticket's session may make it an umbrella the same way, asking you first,
  when the plan turns out to be only tickets. Once past Planning, `show`
  says `(planned, now an umbrella)` and the board "planned · now an
  umbrella"; the plan stays on the Plan tab and in `cl t show <key> --plan`.

### Repo-less projects

A project for work that isn't about code (todos, errands, research notes) is
added with `--no-repo`: cl makes its directory if it is missing and sets up no
jj or git there, even when it sits inside another repo. Claude still runs in
that directory, and its tickets go through the stages as usual, with less:

- They run in the queue only. `--worktree` (on `cl t new`, `cl t edit`,
  `cl t relocate` or the project's `--mode`) is refused, and the board offers
  no Move to a worktree. A ticket moved into such a project goes to the queue,
  unless it has a worktree, jj change or branch under way (refused: the work
  would be left behind).
- They have no target branch (`--onto`), and the project has no
  `--push-after-merge` or `--after-merge`: cl never pushes or checks out a repo
  its folder happens to sit in.
- They get no jj change, bookmark or base, so there is no review guide (the
  first message doesn't ask for one, nor does an attached session's), no gutter
  review and no automated review
  (`cl t autoreview` is refused, `--auto-review` stays off, and the board has
  no Auto review button).
- Done just closes them: there is nothing to merge or make a PR of, and the
  first message says nothing about merging. Planning runs in the project's
  folder, not a read-only copy.

`cl project set <name> --no-repo` makes an existing project one (it also sets
`--mode queue` and `--auto-review off` and clears `--onto`, `--push-after-merge`
and `--after-merge`; refused while its unfinished tickets have a worktree, jj
change or branch), and `--repo` makes it a code repo again
(jj is set up on its next start). `cl project list` says `no repo` for them,
and on the board the project dialog has a Code repo box.

### Running tickets

A ticket runs one of two ways (`--queue` is the default, a project can set
`--mode worktree`):

- **queue**: typed into a session when that session is idle and has no other
  ticket in progress (planning, running, review or testing; it is free once
  that ticket is done): `--target <tmux name>`, else the parent's session for
  a sub-ticket, else the session of the project's ticket in progress, else a
  new session in the project's directory. The project's checkout is shared,
  so when a session takes a ticket up on its own (idle, not a sub-ticket going
  on in its parent's conversation) the checkout switches to that ticket's
  change (`jj edit`), and each ticket's files come back with its resumed
  conversation. Claude is told first thing when the files changed, so it
  restarts what runs from the checkout. A sub-ticket in its parent's
  conversation works in the parent's change.
- **worktree**: its own worktree at `<board.worktrees>/<project>/<key-title>`
  (a `git worktree` with a branch of that name, or a `jj workspace`) and its
  own session, up to the project's `--slots` in progress at once (3 by
  default).

A ticket starts from trunk unless it targets another branch: `--onto
<branch>` (a jj bookmark or git branch, like a long-lived feature branch that
mustn't reach trunk yet) on `cl t new` or `cl t edit` (`--onto ""` clears
it), or a project's default with `cl project set <name> --onto <branch>`.
A ticket without one of its own takes the project's, and a new sub-ticket
takes its parent's. The branch has to exist. Such a ticket starts on it: a
jj change on top of it (queue or worktree), a git worktree branch made from
it, a planning workspace on it, and a git queue ticket's session is told to
work on top of it. Its session is also told not to take the work to trunk.
`cl t show`, `--json` (`onto`, and `onto_own` for the ticket's own setting)
and the board's ticket view show it, and the New ticket dialog, the
ticket's Details tab and the project's dialog set it. A Quick Ticket that
names a branch to build on or merge into gets it as `--onto`. Finishing it merges into that branch, not trunk
(below); merging the branch itself into trunk stays yours to do.

A ticket can switch ways at any time (`cl t relocate QA-1 worktree|queue`, or
**Move to a worktree** / **Move to the queue** in the board's ⋯ menu, or the ticket's
**Runs as** and `cl t edit QA-1 --worktree|--queue`). One that hasn't
started only changes mode, except that one sent to a worktree from Queued
starts there right away (it no longer waits for a shared session), as does
one in Running, Review or Testing whose session is gone. One under way (jj only: it needs a change of its
own) takes its change and its conversation along, once its session is idle.
To a worktree: a `jj workspace` on its change, its transcript copied there
(Claude keeps them by directory) and resumed, and the queue session gets a new
conversation, free for the next ticket. Back to the queue: the workspace is
forgotten (its work stays in the change) and the conversation resumes in the
project's checkout on that change, in the project's session once it is free
(until then it waits in Queued). A move to a worktree respects the project's
`--slots`: with all of them taken it waits in Queued and starts in its
worktree when one frees up. Its change and bookmark stay the same throughout,
and Claude is told it moved.

```
cl t move QA-1 queued      the dispatcher starts it when it can
cl t start QA-1 [--now]    start it now (--now: type into a busy queue session anyway)
cl t dispatch [--once]     the dispatcher; `cl web` runs it too
cl t cleanup QA-1 --branch remove the worktree and its merged branch
```

The first message tells Claude the ticket (with any notes you added before
it started) and how to finish: write a review guide for gutter
(`.claude/review-guide.md`, only asked for when gutter is installed; Claude
checks it with `gutter -open=false`, so no browser tab opens), then `cl ticket done <key> --summary ...`, with
`--test-plan -` and the handoff on stdin if there is something to try
(`cl t testplan --format`), in up to three sections:

- `# Verified`: what Claude checked by itself (builds, tests, commands and
  their output, API calls, pages in a headless browser) and what it saw. The
  Test tab shows it read-only as "Checked by Claude", on the first step and
  on Results, so you see what is covered without doing it again.
- `# Test plan`: only what needs you (a real browser or phone, voice, your
  accounts, how it looks or feels, Claude wanting your judgment): steps the
  Test tab walks you through one at a time, with buttons to run a command
  and open a page, checks to pass or fail and a comment box per step, all
  saved as you go. A plan with no checks of its own (just the step that
  starts the server, or nothing beside a Verified list) ends with a "Try it"
  step whose one check is "Works as expected", so you still try it and
  approve the usual way.
- `# Demo` (optional): a guided tour of something new to look at, in its own
  Demo tab after Test: the same steps and buttons, but no checks, nothing to
  send, and it never gates anything. Its commands run in `clrun_<key>_d<n>`.

A handoff without these headings is all test plan, as before. A new handoff
replaces all three parts (one it leaves out is dropped); `done` without
`--test-plan` keeps the last round's, and `--test-plan ""` drops them. A
demo with checks is refused, and so is text in the test plan or demo before
its first `## ` step (it would be dropped). You can send what you have to
Claude from any step: checks you didn't get to go as not tested, and Claude
is told which steps still need testing. Moving on to Review needs every check
passed. Without a handoff the ticket skips Testing: `done` moves it straight
to Review (drag it to Testing if you want to try it anyway); a Verified list
or a Demo alone still gets its "Try it" step in Testing. The handoff is kept in the ticket on the board, not in a file,
so each ticket's Test tab shows only what its own session gave. So is the
review guide: `done` moves `.claude/review-guide.md` into the ticket (a
guide older than the ticket's session is someone else's and is dropped), and
gutter gets the ticket's own (or none), never what another ticket left in a
shared checkout. A later round without a new guide keeps the old one. An idle
session that never said done stays in running.

Sessions cl starts for tickets get `CL_TICKET` and hooks (`--settings
<board.dir>/claude-hooks.json`): a permission prompt sets `input`, and the
end of a turn clears it. An AskUserQuestion call is kept on the ticket as it
starts (PreToolUse), so the board has its questions and options while the
menu is open, even where Claude Code writes the call to the transcript only
once it is answered. A ticket whose session goes away gets `ended`;
`cl t start` starts it again.

A session cl didn't start for the ticket (one you told about it with `cl
send`, or the one it went on in after its own ended) can be made its session
with `cl t attach <key> <session>` (a cl name, or tmux name). The board then
follows that session for the ticket, as if cl had started it there: its
status, flags and Needs You, and `cl t kill` and the rest act on it. A ticket
with no jj change of its own takes the one the session works in, when that
is unclaimed work (the working copy's change, undescribed and not in trunk,
and no other ticket's): it is described and bookmarked like a started
ticket's, so finishing it merges it, and its base (what gutter diffs
against) is the commit below it. When there is none to take (a shared
checkout on another ticket's change, or git), attach says so: finishing it
then only closes it, and merging its work is yours to do. When Claude is
idle there, it is restarted resuming the same conversation (a new one if it
hasn't said anything yet), with the ticket's hooks and `CL_TICKET`, and told
the ticket (its description and how to finish); not when it was told already
(cl started it there, or an earlier attach restarted it, in the conversation
it still has). When it is busy, waiting on you, or idle with a background
task (a dev server) a restart would end, it is left as it is: the session is
recorded, and attaching it again once it is idle adds the rest. A ticket in
Backlog or Queued moves to Running; one in Testing or Review stays put. It is
refused for a session outside the ticket's project (its checkout, the
ticket's worktree or the project's worktrees), when the session belongs to
another ticket that isn't done, and when the ticket has a live session of its
own (`cl t kill` it first). There is no board action for it yet.

### Pausing

`cl project pause <name>` (or `--all`, or **Pause** in the web board's
Projects view) holds a project's dispatching, for when its work has to stop
for a while (moving it to another account, say). The dispatcher starts
nothing new there: queued tickets stay in Queued, keeping their order, and
read "paused" instead of "waiting for a slot"; planning tickets wait to be
planned; and a parked ticket whose check passes ends its park but waits in
Queued (with the note it resumes with) instead of resuming. What runs goes
on to the end of its work, and Testing and Review wait on you as before.
`cl project resume <name>` (or `--all`) starts dispatching again, top of the
queue first. The pause is kept on the project, so it survives a `cl web`
restart; `cl project list` says `paused`, and the board shows a banner with
**Resume**.

A pause holds only what cl starts on its own. What you start yourself still
starts (`cl t start`, the board's Start, `unpark`, a move to a worktree), and
what goes into a session that is already running still goes (comments sent
with `--send`, answers, merge and PR instructions, after-merge runs).

`--now` (**Pause now** on the board) also stops what the project is working
on, as moving a running ticket back to Queued does: each Running ticket's
session is killed and it goes back to Queued, its conversation and change
kept, to resume where it left off once the project resumes. Planning
sessions end too; their tickets stay in Planning and are planned again,
resuming the conversation. A ticket whose session another ticket in progress
shares (a sub-ticket in its parent's) is left running and named. A Running
ticket Claude has finished, waiting there for its automated review, is left
alone: it moves on when the review is done.

### Parking a ticket

A ticket waiting on something outside cl (a PR review, a deploy) can be
parked rather than left with an idle session:

```
cl t park QA-3 --reason "PR #30: waiting for approval, merge and deploy" --every 1h \
  --until 'gh run list --repo org/repo --workflow deploy.yml --json conclusion -q ".[0].conclusion" | grep -qx success'
cl t unpark QA-3 [--no-resume]
cl t list --parked
```

Parking ends its session as `cl t kill` does (stage and conversation kept),
keeps it out of Needs You, and shows "Parked: <reason>" on its card. The
dispatcher never starts a parked ticket, even one moved to Queued; only the
park ending (or `cl t start`, which ends it) brings it back. Moving it to
Done (by any route: the board, `cl t move`, Claude's `done --close`, an
umbrella closing) ends the park without resuming it, and `cl t rm` drops it
with the ticket. Shelved in Backlog it stays parked; a check that passes
there ends the park (`unparked` flag) but leaves it in Backlog, its note
waiting for when it's queued again. With
`--until`, the dispatcher (`cl web`, `cl t dispatch`) runs the command with
`sh -c` from the ticket's directory, at once and then every `--every`
(default 1h), detached and in the dispatcher's environment (your `gh` login
and so on); one check may run up to 10 minutes. Exit 0 ends the park: the
ticket gets the `unparked` flag and its session resumes, told "Parked
condition met: <reason>. Continue." No pass within `--max` (default 7d)
ends it with `park-expired`, and the session stays stopped. Without
`--until` nothing checks it. On the board, Park in the ticket popup's ⋯ menu does
the same with a form, and the Parked switch over the board hides parked tickets. `unpark` (the board's Resume, `P` in the
chooser) ends it by hand and resumes the session; `--no-resume` (Cancel
park) only ends it. Claude can park its own ticket from its session (the
key may be left out); the session closes after the command answers.
`cl t show` (and `--json`) has the park, its last check and the next.

#### Parking on a PR

```
cl t park QA-3 --pr https://github.com/org/repo/pull/30    (or --pr '#30')
```

`--pr` writes the check itself: `gh pr view <n> -R <repo> --json state`,
merged passes. The repo comes from the URL, or for `#30` from the ticket's
checkout's `origin` remote (jj's remotes first, then git's); `org/repo#30`
works too. `--reason` defaults to "PR #30: waiting to merge" and `--max` to
14d (`--every` stays 1h: it's one cheap gh call). A PR closed without merging
ends the park at its next check with a `pr-closed` flag in Needs You,
rather than being checked until `--max`; the session stays stopped. Merged,
its session resumes told "The PR it waited on has merged: <url>.". The
board's Park form has a PR field that does the same.

#### Waiting on the PR it was finished with

A ticket finished with a PR (Done → Open a PR, below) isn't Done while the
PR is open: once Claude has opened it, the ticket stays in the stage it was
in (Review, when approving it there finished it), parked on the PR, and its session stops (conversation and worktree
kept). Its card says "Waiting on PR #31", and its popup links the PR. It
isn't called unmerged (it isn't Done), and stays out of Needs You.

Its check (hourly, on the dispatcher's park schedule: GitHub can't reach
`cl web`, so cl asks) does more than look for the merge. It asks gh for the
PR's reviews, comments, inline review comments and required checks, and
wakes the ticket when one of these is new:

- a review or comment from someone other than the PR's author (bots left
  out) that is new: before it first wakes, made after the PR's last commit
  (what came before is in the code already); after that, made after the
  feedback its session was last given, however recent its commits.
  "Changes requested" is such a review; an approval with no text isn't one.
- a required check that failed on the PR's head commit.

Woken, it gets the `unparked` flag ("Feedback on <PR>: 2 new review
comments from sam; …") and its session resumes with the feedback: each
comment's text, file and line, and link, and the failed checks' links. It is
told to fix what is real and push to the PR's branch, not to merge the PR,
and to put proposed replies in its summary rather than posting them on
GitHub (unless you've said otherwise), then to finish with `cl t done` as
usual. That `done` puts it back in the stage it waited in (not through
Testing again: review comments on a PR never send it back to be re-tested)
and parks it on the PR again (a push can dismiss
approvals, so it waits for the next round); no automated review runs on
it. What it was told is kept on the ticket (the newest comment's time, and
the commit whose failed checks it saw), so the same feedback never wakes it
twice, even when the round pushed nothing or it is finished with the same
PR again.

The merge, by anyone (on GitHub, by hand), moves it to Done at the next
check, without resuming it: its session closes, and steps for after the
merge get their follow-up then (below). Closed without merging, the park
ends with `pr-closed` as above and the ticket no longer waits on that PR:
its next `done` goes on the usual way (Testing, or Review). No merge within 14 days,
`park-expired`; the PR is still open, so its next `done` waits on it again.
Unpark it to talk to it; its next `done` parks it on the PR again. Moving it
to Done by hand ends the wait.

### Todos

A todo is a ticket that is yours rather than Claude's: a reply to write, a
decision, a 1:1 to prepare, something you're waiting on. It lives on the
board with everything else, in any project, but nothing about it runs by
itself.

```
cl todo "Reply to Josh about the offsite" --link https://slack.com/archives/... -m "dates?"
cl todo "Prep 1:1 with Sam" -p me              # -p: the project (else board.todo_project)
cl t new me "Review Q3 plan" --todo            # the same, the long way
cl t edit ME-4 --todo | --no-todo              # make a ticket in Backlog or Running one, or not
cl t list --todo | --no-todo                   # only todos, or none
cl t new --parent ME-1 "Draft a reply to Josh's thread"   # a Claude task for it
cl t move ME-1 running | done                  # doing it, finished
cl t park ME-1 --reason "waiting on Josh"      # waiting on someone
cl t start ME-1                                # talk to Claude about it, in a session of its own
cl todo "Send the budget" --due fri --remind "thu 3pm"   # due dates and reminders (below)
cl t snooze ME-1 tomorrow                      # out of Needs You until a reminder then
```

- Besides `cl todo` and the board's New ticket, the operator makes them:
  ask it in Chat, the Quick ticket box or by voice (see Operator and Voice).
- `cl todo` prints the key. Its project is `-p`, else `board.todo_project`,
  else the only project that isn't a code repo (`cl project add me ~/todo
  --no-repo`, see Repo-less projects); with none of those it says so.
- Its stages are Backlog (its card says To do), Running (Doing) and Done.
  Planning, Queued, Review and Testing are refused (`cl t move`, and a drag on
  the board says so). Waiting on someone or something is a park, with
  `--until` or `--pr` to wake it like any park; its card says "Waiting:
  <reason>". There is no session to resume: a check that passes ends the wait
  with the `unparked` flag in Needs You, and `cl t unpark` (the board's Done
  waiting) just ends it.
- The dispatcher never starts it, whatever its stage. It never gets `review`, never
  closes when its sub-tickets are done and never gets `ready-to-close`. It
  closes when you move it to Done; `cl t done` on it is refused, so a Claude
  that is asked to finish it runs `cl t move <key> done`. Moving it to Done
  leaves its sub-tickets as they are.
- Its sub-tickets are Claude tasks for it: parallel (they don't wait for one
  another) and they don't wait on the todo either, unlike a parent with work
  of its own. They start like any ticket (Queued, or Start). Each one's first
  message says it is for the todo and gives the todo's title, description and
  link, to read with Claude's connectors (Slack, Gmail, Calendar, Drive,
  GitHub); in a repo-less project it also says the result is a summary,
  comment or draft, not code. A task may be in another project (`--project`).
- **Talk to Claude** (`cl t start <key>`) gives it a Claude session of its
  own to talk about it in: a new tmux session named after the key, in the
  project's directory. It stays in its stage (To do or Doing), and nothing
  else of a start happens: no jj change, base or worktree, so the project's
  checkout is left alone. Claude's first message says it is your todo, not a
  task to finish, with its title, description, link (to read with the
  connectors) and notes. It helps with what you ask; it makes a Claude task
  under the todo when you ask for one (`cl t new --parent`), runs `cl t move
  <key> done` when you say it is finished and `cl t park` when you say it
  waits on someone, and never `cl t done`. Started again later, it picks its
  conversation back up where Claude still has it.
- That session is never the project's: queued tickets don't go into it, it
  doesn't hold the project's queue (a ticket queued there starts in the
  project's own session while you talk), and a todo's tasks don't go into it
  either. Its flags work like any ticket's, in Backlog or Running: a question,
  a permission prompt, or Claude idle at its prompt put the todo in Needs You.
  When the session goes away (you exit Claude, or kill it) the todo just lets
  go of it, with no `ended` flag. Moving it between To do and Doing leaves the
  session open; Done closes it, and a Done todo has none (start is refused
  until you move it back). Parking it (Waiting on…, or Claude running `cl t
  park` when you say it waits on someone) leaves the session open, and
  starting a session doesn't end the park. Claude is told not to edit
  files or run jj or git in the project's checkout: a change goes in a task
  under the todo.
- It can't be an umbrella or have a plan. `edit --todo` makes its unfinished
  sub-tickets parallel, and is refused for Claude's work under way (a
  session, worktree or jj change).
- `--link` is where it came from: a Slack permalink, an email, a PR. Any
  ticket may have one (`new`/`edit --link`, `--link ""` drops it); its own
  session is told it too. It must be `https://`, `http://`, `mailto:` or
  `slack://`, since the board opens it. `show` prints it, and `--json` has `todo` and `link`.

On the board, New ticket's Kind has Todo (yours, never runs): it asks for a
Link, a due date and a reminder, and hides what only a Claude session takes (when, runs as, queue
session, skill, profile, target branch). A todo's card says To do, Doing or
Waiting, in teal, with a chip for its link that opens it in a new tab. Its
popup has Talk to Claude (Open terminal once its session is live; its card
then shows the session's status, like any ticket's), Doing, Done (no merge or PR question), New Claude task (a new
ticket under it, Kind Ticket, in its project; all of it editable) and
Waiting on… (Park; parked, Done waiting), and its Stage list has only its three stages. The Todos
switch over the board, next to Parked, shows or hides them. In `cl board` a
todo's status is "to do" or "doing", `a` says there's nothing to approve,
and `m d` moves it to Done (its open tasks stay under it, with no spin-off
question).

#### Due dates and reminders

```
cl todo "Send the budget" --due fri            # due Friday: in Needs You from Friday morning
cl todo "Call the bank" --due "today 3pm"      # a time too
cl todo "Ask Sam about the offsite" --remind mon   # a reminder Monday morning, once
cl t edit ME-3 --due 11-20 --remind "+2h"      # change them; --due none / --remind none drop them
cl t snooze ME-3 "mon 9am"                     # out of Needs You until a reminder then
cl t list --due                                # todos with a due date, soonest first
```

- `--due` and `--remind` take `today`, `tomorrow`, a weekday (`mon` or
  `monday`: the next one, never today), `+3d`, `+2w`, `+4h`, `+30m`, `now`,
  `2026-11-20` or `11-20` (this year's, or next year's once it has passed),
  each optionally followed by a time (`15:00`, `3pm`, `3:30pm`); a time alone
  is today's, or tomorrow's once it has passed; `none` clears it. A date with
  no time means that day's morning, `board.morning` in the config (08:00
  unless set). Times are local: cl reads them through SQLite, which knows the
  machine's time zone. Only todos have them (`new` needs `--todo`).
- **Due**: from the morning of its day (or its time, if that's earlier, and
  at once for a date gone by) the todo is flagged `due` ("due today", "due
  today 15:00"). It waits on you, so there's no Dismiss: it goes when the todo
  is Done or its due date moves (`edit --due`; a later date clears it, and the
  dispatcher raises it again only when that one comes). Each morning while
  it's overdue it is raised anew ("overdue since Thu 5 Nov (2 days)"), so a
  hidden one comes back and it counts as new (`cl window`'s attention, a
  phone notification if picked); between midnight and the morning it stays
  as it was. Hide means "not today".
- **Reminder**: when it comes, the todo is flagged `reminder` once ("reminder
  for Mon 9 Nov 08:00") and the reminder is used up. It's informational:
  Dismiss or Hide takes it away. A new `--remind` replaces it.
- **Snooze** (`cl t snooze <key> <when>`, the board's Snooze) sets a reminder
  then, takes the `reminder` that's up away and hides `due`, so the todo
  leaves Needs You until the reminder comes, or the next morning brings `due`
  back, whichever is first. A todo snoozed like that (any todo with a
  reminder still to come) isn't listed with the hidden items either (the
  board's "N hidden", `cl t needs --hidden`). Moving it to Done drops its
  reminder.
- Both show in Needs You even while the todo is parked: waiting on Josh
  doesn't stop it being due. They count like anything else there (the board's
  tab title, `cl window`'s attention request, `cl t watch --change needs`).
  Phone notifications for them are off unless you pick "Your todos' reminders
  and due dates" under Notifications.
- The dispatcher checks them each pass (`cl web`, or `cl t dispatch`); a
  `cl web` that doesn't dispatch (`board.dispatch = false`, or a second
  server on its own port) checks them every 30 seconds itself.
- `cl t show` says `due:` and `reminder:` (from now: "today 15:00",
  "tomorrow", "Fri 20 Nov"); `--json` adds `dates`, with `due` and `remind`
  in local ISO (`2026-11-20`, or `2026-11-20T15:00` with a time), `due_time`,
  and `due_text` / `remind_text` as said. The ticket itself has `due_at`,
  `due_time` and `remind_at` (unix seconds, 0 for none). `cl t list` and
  `needs` add the due date to a todo's line.

On the board, a todo's form (New ticket with Kind Todo, and its Details tab)
has Due and Remind me, each a date with an optional time; its card has a chip
for each ("due Fri 20 Nov", red once overdue; "remind tomorrow 08:00"), and
its popup a Snooze button. Needs You puts todos whose only ask is a reminder
or a due date in a compact **Today** group under Claude's cards, one line
each, overdue first: what it says, its title and project, and Done, Snooze
(in an hour, tomorrow morning, Monday, in a week, or a day and time you
pick), Open and Hide. Today folds on its own (remembered in the browser). In
`cl board` they're the last rows of Needs you, with `m d` to move one to Done.

### Project sessions

Sometimes you want Claude in a project without a ticket: to ask where
something is parsed, to run the project's tool (an srd capture, the tests),
or for a longer talk that isn't a piece of work. A project session is that:
a Claude session in the project's own folder, started from the board, that
is never a ticket. It has no row on the board, no stages and nothing to
finish, and it never lands in Needs You.

```
cl project session srd "where does the capture get its timeout?"   # prints its tmux name
cl project session srd --model haiku                               # no question: it waits for you
```

- On the board, Ask in the header (or `a`, or Ctrl+K's "Ask in a project…")
  picks the project (the project filter's, else the one you used last), an
  optional question that goes in as its first message, and a model. You land
  in its terminal.
- Each live one is a chip above Needs You, labeled with the project's key
  prefix (`SD`, then `SD 2` for a second one, oldest first). Its dot pulses
  while Claude works and is green when it's idle; when it asks a question or
  for a permission, the chip turns amber, and that's all: no Needs You card.
  (`cl alert` from inside one still raises an alert, as from any session.)
  Hidden projects' chips go with their tickets, and so does a session hidden
  with `cl hide`. Ctrl+K lists them too ("Open SD session").
- Click a chip to open its terminal. Back leaves it running, to come back to.
- It ends when you say so: × on the chip (after a confirm), or `/exit` in
  Claude. Nothing ends it for being idle. An ended one is in the chooser's
  `R` list, and resuming it there brings its chip back.
- Its model is the project's profile's, or `board.session_model` when that
  is set; the board's Model list (Default, sonnet, haiku, opus) or `--model`
  picks another for one session.
- It is told to leave the checkout alone: no edits to tracked files and no
  jj or git commands that change anything, because the folder is shared with
  the project's queue tickets. Running commands is fine. For a change, it
  offers to make a ticket (`cl ticket new <project> ...`). The dispatcher
  never types a queue ticket into it, and the board's Queue session lists
  leave it out.
- In the chooser it is a session like any other.

### What needs you

cl watches each ticket's session (every few seconds, in `cl web` or `cl t
dispatch`). When Claude waits, it reads what for from local files: the
session registry says it is waiting, the transcript holds the pending
AskUserQuestion (its questions and options) or the command a permission
prompt is about, and the pane shows the menu's numbered options. That
becomes the ticket's `question` or `input` flag, with the details, and clears
when the session moves on.

```
cl t answer QA-1 2                 pick option 2 (a question, or a permission prompt)
cl t answer QA-1 "Green please"    your own words ("Type something")
cl t answer QA-1 1 "Large"         two questions: one answer each, then Submit
cl t key QA-1 esc | interrupt      press a key in the session
```

Answers are keypresses in the session, the same as typing them yourself.

On the board's Needs You, Hide takes a card out until the ticket raises a
new flag; its flags stay ("not now"). Dismiss clears the card's flag, as
`cl t unflag` does ("seen it, it's dealt with"): the ticket doesn't change,
and the flag comes back only if the same thing happens again. When two or
more cards share a kind, "Dismiss all" clears that kind on them after you
confirm. Dismiss is only offered on informational flags (didn't start,
session ended, after-merge failed, didn't land, not merged, woke from park,
park expired, PR closed, a todo's reminder, flags set by hand); a question, a permission prompt, a review, a test, a conflict or a due todo waits
on you, and clears when you act on it. A todo's reminders and due dates
gather in the Today group under the cards (see Due dates and reminders).

`cl t watch` prints a line each time a ticket's flags or stage change, until
killed (`--json` for one object per line, with the flag's details):

```
CL-37 cl-wrapper set question Add cl ticket watch
CL-37 cl-wrapper cleared question Add cl ticket watch
CL-37 cl-wrapper moved running->testing Add cl ticket watch
CL-90 cl-wrapper new backlog Fix the login page
CL-37 cl-wrapper needs question,testing Add cl ticket watch
CL-37 cl-wrapper left question,testing Add cl ticket watch
```

`needs` and `left` follow Needs you, decided the same way the board does it.
`needs` comes when a ticket lands there, or asks something new while it's
there, with the flags it asks about. `left` comes when it goes (answered,
hidden, dismissed, parked, or Claude went back to work on it).

Options narrow it, each a comma-separated list: ticket keys, `--project`,
`--change set,cleared,moved,new,needs,left`, `--flag <kinds>` (lines about
those flags only) and `--stage <stages>` (moved and new lines into those
stages only). `cl t watch --change needs` follows Needs you, and
`cl t watch --change needs --flag question,input --project qa` follows only
qa's questions and permission prompts.

It reads the board every two seconds, so it sees what the CLI, the web board
and the dispatcher do alike. Tickets of hidden projects and of hidden
sessions stay quiet; unhiding one doesn't replay what changed meanwhile, but
its tickets now in Needs you get a `needs` line.

The operator keeps it running, by default as `--change needs` (Needs you).
It picks other options from what you've told it, and decides for itself what,
if anything, to do with each line. By default it does nothing, since you see
Needs you yourself. Tell it to keep a project moving and it handles what lands
in Needs you for that project, within what you let it do (answer questions,
approve, finish, restart; it asks once if you didn't say). It alerts you for
the rest. It also answers the kinds of questions you've said it may handle,
raises one `cl alert` for tickets or kinds of flag you asked it to follow, and
alerts when something looks wrong that the board won't make obvious. What you
tell it goes in its notes.

### Testing and review

You test a ticket first and review it last. When Claude finishes (`done`),
the ticket goes to Testing, flagged "Ready to test" with Claude's summary on
its card (or straight to Review when Claude gave no handoff to test). Pass its tests
("Pass, to review"), or approve it there ("Tested, to review"), and it goes
to Review, "Ready for review". Review is the last stage: approving it there
("Approve, finish…") opens the Done dialog (Close, Merge, PR or Tell), and
the phone notification's Merge works only there too. Dragging a ticket to
Done, or `cl t move <key> done`, still finishes it from any stage.

Send a ticket back from either stage (a sent comment, gutter, failed tests,
Rebase now, its PR's feedback) and cl remembers where it came from: Claude's
next `done` returns it there, so a fix asked for in Review goes back to Review
without being tested again, and one for a failed test goes back to Testing.
Drag it elsewhere if you want something else.

```
cl t testplan QA-1                 what Claude verified, its test plan step by step, and the demo
cl t launch QA-1 --step 2          run step 2's run: command (tmux session clrun_qa-1_s2; --stop ends it)
cl t launch QA-1 --demo --step 1   the demo's step 1 (clrun_qa-1_d1); --stop without --step ends them all
cl t test QA-1                     walk through the plan here; failures go back to Claude, all passing moves it to review (s at a check stops and sends what you have)
cl t gutter QA-1 [--stop]          review the ticket's changes in gutter's window; Submit sends it to Claude
cl t autoreview QA-1 [--stop]      a second Claude reviews the changes; its findings wait on the ticket for you
cl t autoreview QA-1 --send        send the findings to the ticket's session (another round)
cl t approve QA-1                  testing -> review -> done (out of review: --merge, --pr, --tell or --close)
```

When this order came in (CL-168), the board's open tickets swapped: those in
Review went to Testing and those in Testing to Review, flags and all, so none
changed its place in the flow.

Reviewing in gutter is optional. cl uses
`gutter.path` from the config when it is set, else `gutter` on PATH:

```
gutter.path = ~/bin/gutter       # "" (the default) looks gutter up on PATH
```

Without gutter (or when `gutter.path` isn't an executable file) the board
shows no Open in gutter, Claude isn't asked for a review guide, and
`cl t gutter` says gutter isn't installed and exits 1. Review still works:
read Claude's summary, approve, or send it back with a comment.

`cl t gutter` (or the board's Open in gutter) opens gutter's window
(`gutter -sync -window`, in tmux session clg_qa-1) in the ticket's worktree,
diffing against the revision the ticket started from. When you click Submit,
cl pastes the review into the ticket's session, keeps it on the ticket as your
comment, and the ticket starts another round. Closing gutter without
submitting (or `--stop`) leaves the ticket as it was. gutter only listens on
127.0.0.1, so while it runs the board links to it and `cl web` also opens the
same port on its other `web.listen` addresses (tailscale) and forwards it,
answering only connections from tailscale (a 100.64.0.0/10 or
fd7a:115c:a1e0::/48 address; see "Test plans on the phone"). Test results that all pass move a ticket in testing on to
review; a failure sends them to Claude for another round (from Review, it
goes back through Testing, so its next `done` returns it there to be tested
again), and so can comments when everything passed (the board asks).

#### Test plans on the phone

A test plan's (or demo's) links usually name this machine (`http://localhost:4002/`,
`http://events.localhost:4002/`), which mean nothing on a phone. When the
board is opened from another host (anything but localhost, 127.x or [::1],
like `https://<machine>.<tailnet>.ts.net:8443`), each local `http://` app the
plan links to (`open:` and URLs in its text) gets a relay in `cl web`, and the
board's links go there instead: `http://<host>:<port>/same/path`, where the
host is the board's own when that is a tailnet name (`*.ts.net`) or the
tailscale IP, else the tailscale IP (a board opened at a LAN address still
links to the tailnet).
Opened on this machine, the links stay as Claude wrote them.

- A relay listens on a free port on this machine's tailscale IP only (never
  0.0.0.0, a LAN address or `tailscale serve`/Funnel), and answers only
  connections from a tailscale address (gutter's relay too, even on a LAN
  address in `web.listen`). Tailscale's firewall drops those that
  don't arrive over tailscale, so nothing outside the tailnet gets in. It
  doesn't ask for the board's password: anyone on your tailnet who knows the
  port can reach the app while the relay is up, which is for six hours after
  the board last showed the plan (and until `cl web` restarts).
- It sends each request with the Host the app expects (`events.localhost:4002`,
  so Vite's host check and subdomain routing work) and an Origin or Referer of
  its own rewritten the same way; a redirect to the app's own URL comes back as
  one to the relay. WebSockets (hot reload) go through.
- It's plain http (tailscale encrypts it), so the page isn't a secure context
  there: service workers and the like won't run. Links the app itself makes to
  `localhost`, and cookies shared across `*.localhost`, don't follow it.
- Without tailscale (`tailscale ip -4` fails) the links stay as they are.

#### Automated review

`cl t autoreview QA-1`, or the board's Auto review (in a ticket's action bar,
or Run automated review on its Review tab; in Testing or Review), has a second
Claude go over the changes before you spend time on them. It isn't the
ticket's own session, which is anchored on its own reasoning; the ticket stays
where it is while it runs, out of Needs You (`cl t needs` and `cl t watch`
too), as when Claude is working on it. When the review finishes or fails, the
ticket is back there with its stage's flag, Ready to test or Ready for review
(raised again if you dismissed or hid it meanwhile), and its card says how many findings there
are. The reviewer is
an interactive `claude` in tmux session clrv_qa-1 (`tmux attach -t clrv_qa-1`
to watch), in the ticket's directory, under the same profile as the ticket's
session (the ticket's, else its project's, else `default`; never whatever
`CLAUDE_CONFIG_DIR` `cl web` happens to have), so its usage goes to the same
account. `review.model = sonnet` picks its model; without it, the profile's.

It is told the ticket, its plan, your comments and Claude's summary, and
looks for bugs first, then gaps against what was asked, then breaches of the
repo's CLAUDE.md, AGENTS.md or CONTRIBUTING.md. A project can have it use a
skill instead (`cl project set <p> --review-skill code-review`); the skill's
findings still come back in cl's format. cl writes what it reviews to
`~/.local/state/cl/autoreview/QA-1.diff` (the changes' descriptions and the
diff, as of the start) and its instructions to `QA-1.md` next to it, both kept
for you to look at. It runs with Claude's `dontAsk` permission mode and an
allow list: reading files (Read, Grep, Glob) and writing one file, its
findings (`QA-1.json`). No shell, so not even a read command's `--output`.
Anything else is refused, not asked, so it can't change the work or wait on
a prompt nobody sees. It has
none of the ticket's hooks, so it can't flag, move or finish the ticket. When
it stops, its own Stop hook hands the findings to cl (sending it back once if
the JSON is wrong) and closes its session. One that is still running after 20
minutes, or whose session ends without findings, is recorded as failed.

Nothing goes to the ticket's session by itself. The findings show on the
Review tab and in `cl t show`, most severe first, with two ways on: Send
findings to Claude (`--send`) pastes them in like a review you wrote, which
starts another round, and Open in gutter with findings opens gutter with them
as your draft review: those with a file and line as inline comments, the rest
in the overall note. Delete the wrong ones, edit or add, and Submit as usual.
A draft of your own for the same changes is kept instead (the board says so);
one cl wrote that you left as it was is replaced by newer findings.
Edit, on the Review tab, opens the message Send findings would paste in as
one text to change: drop findings, reword them, add your own. Saved, it is
what Send findings sends, and Open in gutter puts it whole in the overall
note (without the opening line addressed to Claude); Back to the findings
drops it, and a new review starts without it. If the review runs again while
you edit, Save is refused, so your edit isn't put on findings you haven't seen.
The Review tab, the ticket's Needs You card and its board card say where the
findings stand, each in its own color: New findings (N to read, nothing sent
yet), Sent to Claude (it hasn't finished the round they started), Handled by
Claude (it ran `cl ticket done` after them, and its summary shows as its
reply; findings sent before cl kept this read as handled once the ticket is
out of Running),
or Outdated (never sent, and Claude has changed the code since: Run again).
Sent, handled or outdated findings fold away behind Show the findings, dimmed,
and nothing about them puts the ticket in Needs You. The message sent asks
Claude to end its summary with one line per finding (`Finding 2: fixed`,
`partly` or `declined`); when its reply has one for every finding, each
finding shows what Claude did with it and the state says "2 fixed, 1
declined". Otherwise the board doesn't guess, and only the reply is there.
Findings sent into a round already under way (the ticket in Running) stay
Sent to Claude after its next done, which may have come before Claude read
them. A review run again after Claude handled the last one's findings keeps
that outcome under it as "Last review: handled by Claude".
Done,
deleting the ticket, or moving it back to Queued stops a review that's
running.

A project can have it run by itself when Claude finishes: `cl project set
<p> --auto-review on` (or the project's "When Claude finishes a ticket" on
the board). A new code project starts with `send` (below) unless `cl project
add` is given `--auto-review off|on`; a `--no-repo` project has no automated
review. A project keeps the setting it was added with until you change it.
When Claude says it's done in Running (`cl ticket done`, or the
board's done for it), the review starts right away and the ticket waits in
Running, marked reviewing and out of Needs You, until it's over. Only then
does it move on to Testing (or Review, with no handoff), so you never test
code a review then changes. With `on` the findings wait for you on the card
and the Review tab, unread. `--auto-review send` sends what it finds to
Claude first, as Send findings would, for one round in the same session (it
starts a round of its own); the ticket stays in Running while Claude works on
them and moves on after Claude's next `done`, with the findings handled and
Claude's answer on the Review tab. A review with no findings, one that failed
or timed out, one you stopped, and findings cl couldn't send (the ticket's
session is gone) all move the ticket on right away. Drag it on yourself and
it isn't moved again.
Either way it runs only the first time Claude finishes a ticket: not again
when it comes back (Claude says done twice, answers the findings, finishes a
round you started with a comment, or a round on its PR's feedback), so the two
don't go back and forth with nobody looking. Auto review still runs one
whenever you press it (in Testing or Review). A ticket with no changes, or one
whose reviewer can't start, is skipped (its log says why, and its next round
tries again; so does one whose automatic review failed) and moves on as usual.
A review started this way says so on the Review tab and in `cl t show`.
`off` goes back to only when you start it. Pause now leaves a ticket waiting
on its review alone.

Tests clean up after themselves. Sending test results stops the ticket's
launches, and so does finishing it. Once a minute the main `cl web` also
stops whatever a finished (or deleted) ticket left running: its launch
sessions, and any second `cl web` (`CL_PORT`, `--port`, or
`.claude/test-web.sh`'s) whose build or directory is in that ticket's
worktree, such as one its Claude started by hand. Test servers outside the
worktrees root are left alone.

### Finishing

Done closes the ticket's session, whichever way it gets there (and so does
deleting a ticket). Finished from the board of its own test server, that
server's launch is left running until the minute sweep below stops it, so the
request isn't cut off before the session is closed. Once a minute the main
`cl web` also closes any Done ticket's session still alive that no unfinished
ticket uses, should whatever moved it have been stopped halfway (say, `cl web`
restarted by an after-merge command). For a ticket with a branch of its own
(a jj change, or a git worktree's branch) you choose what happens to the branch first: the board asks
when a card is dropped on Done (or Done is picked, or it is approved out of
review, the last stage), and the CLI takes a flag:

```
cl t move QA-1 done --merge        merge it into the main branch, or its --onto branch (see below)
cl t move QA-1 done --pr           Claude pushes it and opens a PR, then it waits on the PR, parked
cl t move QA-1 done --tell "<text>"  Claude does what you say first (anything)
cl t move QA-1 done [--close]      just close (the default; approve out of review takes these too)
```

The board's dialog has the same choices: "Tell Claude what to do" takes your
words, for anything the others don't cover, branch or not. When a ticket
shouldn't be finished the usual way, its Claude can say so with
`cl t custom-close QA-1 "<what to do instead>"` (`--clear` undoes it). The card
then shows a Custom close pill, Merge and PR are turned off for it (in the
dialog and the CLI), and the dialog fills Tell Claude in with Claude's
words.

#### Work left for after a PR merges

A ticket finished with a PR waits on it parked (Waiting on the PR it was
finished with, above); whatever is left for after the merge (a deploy, a
backfill on prod) goes in a follow-up:

```
cl t move QA-3 done --pr --then "Deploy, back up, dry run, then run metadata:redact on prod"
```

(`approve --pr --then` too; on the board, the box under Open a PR in the
Done dialog.) When Claude runs `cl t done QA-3 --close --pr-url <url>`
QA-3 waits on the PR. When it merges, QA-3 goes to Done, and cl creates a
sub-ticket of it, "After PR #30 merges: <title>", in Queued, which starts
with a fresh session that does them. Its description names the parent, the
PR and the steps. Closed without merging, QA-3 gets `pr-closed` and nothing
follows.
Claude can suggest the steps from its session with `cl t custom-close --then
"<steps>"` (not a custom close: Merge and PR stay on): the Done dialog fills
the box in with them, and `move --pr` without `--then` takes them (`--then
""` drops them).

With `--merge` or `--pr` the instruction is typed into the ticket's session
and the ticket stays where it is with a Finishing pill; questions and
conflicts come back through the board as usual. When Claude is through it
runs `cl t done QA-1 --close`: the ticket moves to done and then the session
closes. After a PR it runs `cl t done QA-1 --close --pr-url <url>` (the URL is
required): the PR link becomes a comment, and the ticket waits on the PR,
parked in its stage, as above.

PRs opened from a branch: a PR opened some other way (a session's own `gh pr
create`, or by hand) isn't on record. Once a ticket with a branch is in Done
with no PR on record, the dispatcher looks once for a PR (open, merged or
closed) from its branch, with `gh pr list --head <branch>` in the project, and
puts it on record. Nothing waits on that PR: it's there for `cl t show` and so
Ctrl+K finds the ticket by its number. The ticket's Activity says what was found
("pr found", "pr not found", "pr lookup failed"). A failed look isn't tried
again by itself: `cl t pr-lookup QA-1` tries again.

A jj change is merged by cl itself: it rebases the change onto trunk and,
with no conflicts, moves trunk to it and drops the bookmark (a change with no
edits is dropped instead). A checkout left on the merged change gets a new one
on top, and one with nothing of its own moves up to trunk. The ticket's
worktree is brought up to date first (`jj workspace update-stale`), so it
ends up on trunk with the merged files and nothing pending. When the checkout's
files changed and the session is still there, Claude is asked to restart what
runs from it before Done. Conflicts are recorded by jj in the change and put on
the ticket as a `conflict` flag listing the files; trunk stays put, and Claude
is asked to settle them in the change and run `cl t done QA-1 --close`, which
merges it then (and refuses while any are left). Git branches are merged by
Claude as before.

A ticket with a target branch (`--onto`) goes into that branch instead
everywhere above: cl rebases the jj change onto it and moves its bookmark,
Claude merges a git branch into it, and a PR is opened against it. The
project's checkout then stays where it was unless it was on the merged
change itself, rather than moving onto the branch. Nothing after-merge runs
(see After merge).

#### When it doesn't land

Work that was approved but didn't reach trunk is flagged, so it shows in
Needs You with the ticket's key and why, Done or not:

- `conflict`: merging it conflicts; the flag lists the files (above).
- `merge-failed` (Didn't land): cl couldn't merge it (jj failed, no trunk
  bookmark; jj's error is on the flag), or the ticket was finishing (Claude
  merging it, opening its PR, doing what you told it) and Claude ended its turn
  without running `done --close` (the flag has the end of what it said) or its
  session ended (the ticket stops finishing, so Merge can be tried again).
  Trying again (Merge, PR, Tell Claude) clears it, and so does reaching Done.
- `unmerged` (Not merged): it went to Done without cl merging it (Close, a
  Tell Claude, or a git branch Claude said it merged) while its jj change or
  branch still holds work its target doesn't have: trunk, or its `--onto`
  branch, which the flag names (work on the branch that trunk lacks is
  where it belongs, not left behind). A custom close isn't checked:
  Claude said what to do with it instead, and you chose that. Its Not merged
  tab merges a jj change from there (`cl t move QA-1 done --merge` does the
  same), which clears it; so does reopening the ticket. Dismiss it when it
  wasn't meant to land.

A flag rather than a prompt at Close: the board, the CLI and Claude all close
tickets, and only the result says whether the work is on trunk.

#### Reopened after a merge

A Done ticket moved back to work has a change that is in trunk already, so
its new work needs a change of its own. cl gives it one as it goes on: the
working copy's change when nobody has claimed it (undescribed, not in the
target, no other ticket's: the new change cl left on top of the merged one,
or one Claude made), described and bookmarked as the ticket's; else, when it
starts in its old worktree, a new change on top of the target. A queue
ticket gets a new one when it starts, as before. It happens when the ticket
starts, when a session is attached to it, when Claude runs `cl t done`
(in the ticket's own checkout only, not its parent's for a sub-ticket in the
parent's session) and before a merge, and an "adopted change" event names
the change it took and the one it left. Until then the conflict check skips
a change that is in its target: nothing of it is left to conflict.

When there is no such change (Claude described its work, say), `cl t done`
tells Claude to set it with `cl t change`, and a merge is refused with a
`merge-failed` flag saying the same: merging a change that is in its target
would take whatever sits on top of it, or report nothing to merge and leave
the round's work out.

```
cl t change QA-1 [<rev>]    Make <rev> (default @) QA-1's jj change
```

`cl t change` does the same by hand, for any change: `<rev>` is read in the
ticket's worktree (else the project's checkout), so `@` is its working copy.
The change is described `QA-1: <title>` if it has no description and given
the ticket's bookmark. It is refused for a change already in the target or
another unfinished ticket's; a Done ticket that had it (closed unmerged) lets
go of it.

#### Before it gets there: Will conflict

Conflicts needn't wait for the merge. The dispatcher (`cl web`, `cl t
dispatch`) test-rebases every open ticket's jj change onto its target (trunk,
or its `--onto` branch) once a minute, on a thread of its own, whenever the
target or the change has moved since the last test. First it checks whether
the files the change touches overlap the ones the target changed; only when
they do does it merge for real, with `git merge-tree` (renames not followed,
as jj's rebase doesn't follow them either). The test itself changes no working copy,
bookmark or jj operation. When the target moves, each ticket's workspace is
snapshotted first (a plain `jj log` there, as any jj command does), so work jj
hasn't recorded yet counts; that can add a snapshot to jj's operation log.
Each jj or git command gets 30 seconds. A ticket whose result can't be
told (its target bookmark gone, say) loses its warning rather than keeping
an old one.

A ticket that would conflict gets a **Will conflict** pill on its card (the
files in its tooltip), a box in its popup listing the files, a "will conflict"
event, and a line in `cl t show` (`drift` in `--json`). It isn't a flag:
nothing goes to Needs You, and nothing is typed into its session. The pill
goes by itself once the change no longer conflicts (rebased, or trunk moved
again).

```
cl t rebase QA-1      Rebase now: Claude rebases onto the target and settles the conflicts
```

Rebase now (the popup's button, or `cl t rebase`) types that into the
ticket's session: `jj rebase -b <change> -d '"<target>"'`, then settle what jj
records, check it builds, and carry on. It is only sent into a session that
is idle and on that ticket, so a working session isn't interrupted and a
question isn't answered by accident; otherwise it says why and waits for you
to try again. A ticket in Testing or Review goes back to Running, as a sent
comment does, and Claude says done again after, which returns it there. Git branches (no jj change)
aren't checked.

#### After merge

A project can have a command cl runs once a ticket is merged, to rebuild,
install or restart what runs from it:

```
cl project set cl-wrapper --after-merge 'zig build -Doptimize=ReleaseSafe && install -m755 zig-out/bin/cl* ~/.local/bin/'
cl project set cl-wrapper --after-merge ''     # none
cl project after-merge cl-wrapper              # run it now, on trunk as it is
```

It runs with `sh -c`, detached (a session of its own, so it outlives the
`cl web` or tmux session that merged the ticket, even when it restarts
them), in a clean checkout of the merged trunk commit at
`~/.local/state/cl/after-merge/<project>`: a detached git worktree of the
project's repo, reset to the commit with untracked files removed. Ignored files
(build output, caches) stay between runs. The project's own checkout isn't
used, because it may hold another ticket's unfinished work. The command gets
`CL_TICKET` (the merged ticket), `CL_TICKETS` (all the tickets in this run),
`CL_PROJECT`, `CL_COMMIT`, `CL_PROJECT_DIR` (the project's checkout) and
`CL_CHECKOUT` (the clean one, also its working directory).

Output goes to `~/.local/state/cl/after-merge-<project>.log`. The ticket's
activity gets the start and the result. A non-zero exit puts an `after-merge`
flag on the ticket with the log's tail; it shows in Needs you even though the
ticket is Done, and its After merge tab can run the command again or dismiss
the flag. One run per project goes at a time. Tickets merged during a run get one
more run after it, on the newest trunk.

It runs only for merges into trunk. A merge into a ticket's `--onto` branch
runs no command and asks Claude for no after-merge steps: what runs is built
from trunk, which hasn't changed. When that branch goes into trunk (your
call, by hand), run `cl project after-merge <name>` if it needs the steps.

When cl merges it: a jj change, right after cl moves trunk to it (a change with
no edits runs nothing). A git branch, which Claude merges, when Claude runs
`cl t done QA-1 --close` after the merge. With a command set, Claude
isn't asked to rebuild or restart anything itself.

Without a command, Claude does the after-merge steps instead. When cl has
merged a jj change, it types the steps into the ticket's session, and the ticket
stays Finishing until Claude runs `cl t done QA-1 --close`. If that session is
gone, the operator gets them and the ticket goes to Done. A git branch's merge
instruction includes them. A change whose conflicts Claude settled gets them
from `cl t done --close`, which merges it, prints the steps, and finishes on the
next `--close`. And when a command fails, the operator is asked to sort it out:
it gets the log's tail and reruns the command (`cl project after-merge`) once
the environment is fixed, or makes a ticket when the merged code is broken. A
run by hand also covers the project's tickets with a failed run, so one that
passes clears their flags. The steps are the project's own:

```
cl project set qa-tool --after-merge-claude 'Restart the dev server (npm run dev in tmux window 2).'
cl project set qa-tool --after-merge-claude ''       # the default
cl project set qa-tool --after-merge-claude none     # Claude does nothing after a merge
```

The default is to rebuild and restart whatever runs from the project's
checkout, as its CLAUDE.md says.

#### Push after merge

For a project whose trunk goes straight to its remote rather than through
PRs, cl can push trunk after each merge into it and watch the commit's CI:

```
cl project set cl-wrapper --push-after-merge origin   # the git remote to push to
cl project set cl-wrapper --push-after-merge ''       # no push (the default)
```

The push is a step of the after-merge run, after the command (if any),
whatever the command's result: trunk is merged either way, and CI says
whether the code is broken. A project with only a push still gets the run,
and `cl project after-merge <name>` pushes trunk as it is too. It pushes
trunk's commit (jj's trunk bookmark, git's main branch) with `git push`,
fast-forward only: when the remote has commits trunk doesn't (someone pushed
from elsewhere), nothing is pushed and the ticket gets a `push-failed` flag
saying so; fetch and sort it out by hand, then push again with `cl project
push <name>` (Needs you's Push again), which pushes without running the
command. A result with no merged ticket to go on (a push by hand) goes on
the project's ticket merged into trunk last, so it still shows in Needs you.
A run that finds the remote already has trunk (a run by hand on the same
trunk) doesn't watch that commit's CI again if cl watched it before, so a
result you dismissed doesn't come back.
A jj repo then imports the remote's new position and tracks
`<trunk>@<remote>`, so a `jj git push` by hand works afterwards (`jj git init
--colocate` leaves it untracked, which is why jj refused to push before).
The push runs with cl's environment and never prompts (ssh in batch mode,
no askpass helper): a remote over SSH needs the key in an agent `cl web` can
reach (or a key without a passphrase). Each call to the remote (ls-remote,
push, fetch, gh) is cut off after 2 minutes, so a remote that stalls fails
the push instead of holding up the project's later after-merge runs. That
uses `timeout` (coreutils; `gtimeout` from Homebrew on macOS); without it,
only ssh's 30-second connect timeout applies. The
board's project dialog sets it too ("Push trunk to").

Once pushed, a watcher of its own (detached, like the run) follows the
commit's GitHub Actions runs with `gh run list --commit`, from 20 seconds
after the push, doubling up to every 5 minutes; the push log says "watching
CI at <commit>" when it starts, and the result follows when CI finishes. A run that fails (or times
out) puts a `ci-failed` flag on the merged tickets, with the failed jobs and
the run's link (Needs you's See the run opens it); the ticket stays Done.
When a later commit's CI passes, trunk is green again past it: the
`ci-failed` flags of the commits it contains clear. Watchers of different
pushes run side by side and can finish in any order, so a pass never clears
a newer commit's failure, and a failure of a commit a newer green commit
already contains raises no flag. Cancelled or skipped runs, no run within 10
minutes (no CI), gh failing five times in a row (not a GitHub remote, or not
logged in) or runs still going after 3 hours end the watch with a note in the ticket's activity and no flag. The pushes and
CI results go in `~/.local/state/cl/push-<project>.log`, apart from the
after-merge log, and one push of a project runs at a time. The watcher doesn't hold up the
next merge's run.

An open board notices when the server comes back from another build, and
reloads by itself (keeping the open ticket, drafts and scroll), or shows a
Reload banner while you are typing.

### The web board

`/board` shows Board, Lanes (a row per project) and List views, with "Needs
you" across the top: every ask, with quick answers, and the sessions' alerts
(`cl alert`, see Alerts), then your todos' reminders and due dates in a compact
Today group (see Due dates and reminders). Filters pick what needs
you, a project, and whether sub-tickets, done and parked tickets and todos
(see Todos) show. A ticket opens in a popup:
answer its questions, comment or send it back, watch its session or open it
in the terminal (`/?attach=<session>`), open gutter, launch and test, see
its sub-tickets and activity, and edit it. On a phone the columns swipe and
the popup fills the screen.

Drag a card to another column to move it, or up and down to reorder it (on a
phone, hold it first). Each column runs top to bottom by priority, then in
the order you dragged them, except Done (latest first); new tickets go to the
bottom of their priority, and the dispatcher starts queued tickets from the
top.

A ticket's priority runs from 1 (highest) to 5 (lowest); 3 is normal and the
default. Pick it in New ticket or the ticket's Details (`cl t new --priority
1`, `cl t edit QA-1 --priority 1`). A higher priority starts before the other
queued tickets, sits higher in its column and comes first in Needs You;
cards other than 3 show it next to their key (P1, P5). Dragging reorders
tickets of the same priority: a card dropped among another priority's cards
goes to the nearest edge of its own. Sub-tickets that run in order still go by
that order, whatever their priorities.

For something that can't wait for a slot, pick "Start now, even if every
slot is taken" under When in New ticket (`cl t new ... --start`): it starts
as soon as it's created, in its own worktree even with the project's
`--slots` all in progress (as Start now on an existing ticket does). A queue
ticket still waits in Queued while its session is busy, and one that waits on
another ticket (an `--after` link, its parent, the sub-ticket before it)
waits in Queued until that one is done.

Paste or drop an image (png, jpeg, gif or webp, up to 10 MB) into a
ticket's description, in New ticket or its Details, and it is uploaded and
put in as `![image](/absolute/path.png)`. The popup shows it as a thumbnail
that opens full size. Images live with the board, in
`<board.dir>/images/<KEY>/` (`images/new/` until the ticket is created;
unused ones there go after a day), and are served only to the logged-in
board. The session's first message lists the paths and tells Claude to open
them with its Read tool (it starts with `--add-dir` on the folder, so that
needs no permission). Deleting the ticket deletes its images.

- Sub-tickets are tickets with a parent: their own key, stage, flags and
  comments. `cl t new --parent QA-1 "title"`, or from the ticket's own
  session `cl t sub "title"`. `list --top` leaves them out, `list --parent
  QA-1` lists them, and `show` includes them. A ticket with sub-tickets can't
  be removed until they are.
- Sub-tickets run in order: each waits for the one ranked before it to be
  Done (rank them with `cl t rank` or by dragging, and the order follows),
  in queue and worktree projects alike. `--parallel` (on `new` or `edit`)
  lets one run without waiting; `--in-order` puts it back. A sub-ticket after
  a parallel one waits for it too, back to the first one in order.
- A todo (`--todo`, or Kind on the board) is yours, not Claude's: see Todos.
  Its sub-tickets don't wait on it or on each other.
- An umbrella (`cl t new --umbrella`, `edit --umbrella`, or Kind on the
  board) is only a container for sub-tickets: it never gets a session, and
  the dispatcher and Start leave it alone. Queueing it queues its sub-tickets
  (Backlog to Queued; back to Backlog shelves the ones not started); in
  Backlog (or Planning) it stays put while you add sub-tickets. Queued, it
  moves to Running when one of them starts, and to Done by itself when the
  last unfinished one reaches Done (or is deleted), which may finish its own
  umbrella too. Its card says Umbrella and what its sub-tickets are doing
  instead of a session status. Boards from before umbrellas had their
  parents that never started made umbrellas, once.
- Any other parent has work of its own, and runs first: its sub-tickets wait
  until it is Done (split-off work builds on it). If its sub-tickets are
  still all done before it is, it is flagged `ready-to-close` (Ready to
  close): Needs You offers Move to Done, which finishes it the usual way
  (Merge, PR or Close), or Dismiss to keep it open. A new sub-ticket, or one
  taken back out of Done, clears the flag.
- A parent's card and `show` count its sub-tickets done (`3/5`).
- Dependencies: `cl t edit QA-5 --after QA-3,WEB-2` makes QA-5 wait until
  those (any project) are Done; `--not-after QA-3` drops the link, and `new`
  takes `--after` too. On the board, a ticket's Blocked by row does the same:
  type a key (it suggests open tickets) and Add, or × on a link to drop it. The dispatcher leaves a waiting ticket in Queued (its
  card says "Waits on QA-3"), and starts it once they're done; `cl t start`
  still starts it by hand. A link that would make tickets wait on each other
  in a circle is refused, and so is a reorder of sub-tickets that would.
  `show` lists what it waits on and what it blocks (`--json`: `blocked_by`,
  `blocks`). Removing a ticket drops the links to it and says which tickets
  no longer wait on it.

### The terminal board

`b` in the chooser (or `cl board`) shows the board in the terminal: a column
per stage, each card with its key, title, session status and flags, in the
same order as the web board's columns. It shows what the web board shows:
hidden projects' tickets, sub-tickets and Done only when switched on (`H`,
`S`, `D`), and parked tickets unless switched off (`P`). It re-reads
the board every second and keeps the cursor on its ticket as cards move. The
operator's alert shows at the top right, as in the session list, and `o`
opens the operator from the board too.

Over the columns, Needs you lists the tickets `cl ticket needs` does, oldest ask
first, each with what it actually asks: the question and its numbered
options, the command a permission prompt is about, the plan or review
summary waiting for approval, the files that conflict, a failed after-merge
command. `Tab` steps into it (and back; `esc` too), where the keys below act
on the selected row, so `A 1` answers a question there and `a` approves; `N`
folds it away and back.

`h`/`l` and `j`/`k` (or the arrows) move between cards, `Enter` opens a
ticket in full (flags with what Claude asks, description, plan, sub-tickets,
comments and activity, and its session's pane below), and `Enter` again
opens its session; `esc` goes back. `n` makes a new ticket in the column the
cursor is on (Backlog from Done; one made in Planning plans first), asking
for its project (the selected ticket's to start with), title and an optional
description. On a card or an open ticket:

- `t` opens its session (attaches; `Ctrl-Q` comes back).
- `a` approves (plan → Queued, Testing → Review, Review → Done: going to Done
  asks how to finish it, below).
- `A` answers what Claude asks: an option number or your own words, one per
  question separated by `|` (`cl ticket answer`).
- `m` then a stage letter moves it (`b p q r t v d`); `<` and `>` move it one
  stage back or on.
- `c` adds a note (it goes with the ticket's next prompt), `s` sends a line
  into its session (on a ticket in Testing or Review, that sends it back).
- `/` searches keys, titles and descriptions.

Going to Done asks what the web board asks: to spin off unfinished
sub-tickets, then, for a ticket with a branch or change of its own, whether
to merge it, open a PR, just close it, or tell Claude what to do.

## Notes

- `Ctrl-Q` is bound in tmux (`bind-key -n C-q`) to detach only when the session
  name starts with `cl_`, so it does nothing inside other tmux sessions.
- `Ctrl-L` redraws when the screen looks off. In the chooser it re-reads the
  terminal size and repaints. Inside a `cl_` session it fits the window back
  to your terminal (say, after the web page on a phone shrank it), puts
  `window-size latest` back, repaints, and passes `Ctrl-L` on to Claude.
  Elsewhere it is passed through untouched.
- `←` at the start of Claude's prompt is dropped in `cl_` sessions. There it
  would open Claude's agents view, which can't be turned off and parks the
  conversation as a background job. `←` still moves through text you've typed,
  works in menus, and is untouched in other panes, windows and tmux sessions.
  If a session does end up in the agents view, `cl` shows the parked
  conversation's real status, and Enter there returns to it.
- Nested use works: running `cl` from inside another tmux session attaches a
  nested client.
- `-m` waits for Claude's composer prompt (a `❯` line under the composer border)
  so it never answers a trust or onboarding dialog by accident.

## Releasing

Push a `v*` tag (`git tag v0.1.0 && git push origin v0.1.0`). CI builds the
Linux and macOS targets (and runs the tests on a macOS runner), then publishes a GitHub release with the tarballs and `SHA256SUMS`.
