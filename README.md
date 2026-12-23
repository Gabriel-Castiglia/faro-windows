<p align="center"><img src="docs/images/icon_blue.png" width="128" alt="Faro"></p>

<h1 align="center">Faro</h1>
<p align="center"><b>How much of your Claude plan is left, on every computer you use.</b></p>

<p align="center"><b>English</b> · <a href="README.es.md">Español</a> · <a href="README.ja.md">日本語</a></p>

<p align="center"><img src="docs/images/widget_en.png" width="460" alt="The Faro widget with three computers"></p>

Gabriel Castiglia · version 1.2.5 · GPL-2.0-only

> **Made for Windows 10 (version 1809 or later) and Windows 11, on x64 only; tested on Windows 11 Pro.**
> Faro is not made or endorsed by Anthropic. It reads the usage through an endpoint that Anthropic does not document
> (the one Claude Code itself uses for `/usage`), which may change or disappear without notice; if it does, Faro
> says so and shows nothing until a new version follows it.

Faro is a small widget for the desktop that shows, for each computer in its list, how much of the Claude plan signed
in there has been used: the 5-hour session, the week, and the weekly limit of a model when the plan has one (Fable,
for example). It measures this computer directly and other computers over SSH (Windows, Linux or macOS), every few
minutes, and the computers' order on the widget is yours to choose. Its interface is in English, Spanish and
Japanese, in eight colour themes. *Faro* is Spanish for lighthouse. Linux version:
[github.com/Gabriel-Castiglia/faro-linux](https://github.com/Gabriel-Castiglia/faro-linux).

## What the widget shows

- **One block per computer**, in the order of the list in Settings: its name and its plan (Pro, Max 5x, Team 5x...).
- **Session 5 h:** how much of the current 5-hour window has been used, and when it resets. "No session open" when
  no window is running.
- **Week:** how much of the weekly limit has been used, and when it resets.
- **A row for each model with a weekly limit of its own**, when the plan has one: Fable, for example.
- **The two rings:** the week outside, the session inside, with the session's percentage in the middle. Green below
  50 %, amber from 50 %, red from 80 %.
- **The status line:** when the numbers were measured; why the last measurement failed (the numbers above are then the
  last good ones); and, three days ahead, that the sign-in of Claude Code on that computer is about to end, with what
  to run there (`claude auth login`).
- **The pings' badge**, in the header: a green dot and the time of the next session ping (with its day when it is
  not today), or a grey dot and "ping off". A click on it opens [Session pings](#session-pings).
- **The header:** Measure now, Settings, Hide (into the notification area) and Close, which ends Faro. Hovering a button
  names it.

The widget can be dragged anywhere: anywhere but a button moves it, and Faro opens there the next time. A right click
opens its menu; the icon in the notification area opens the same menu, and a click on it shows or hides the widget.

## Download and install

- **Setup:** `Faro-Setup-<version>.exe` from [Releases](https://github.com/Gabriel-Castiglia/faro-windows/releases/latest).
  It asks for its language (English, Japanese or Spanish), installs for your user only without administrator rights
  (the first page also offers all users), and adds Faro and the user guide to the Start menu and a desktop shortcut
  you can untick. Faro starts in the language chosen for the setup, and starts with Windows (Settings can change that).
- **Uninstall:** Settings → Apps → Installed apps → Faro → Uninstall. It closes Faro, removes every file it installed and
  the start with Windows, and asks whether to delete your settings too.
- **Portable:** copy `faro.exe` with an empty `faro.ini` beside it (a USB stick, a share); the settings are kept in that
  file. A portable copy does not update itself and does not start with Windows.
- **User guides** (PDF; Word in [`docs/`](docs)): [English](docs/faro_guide_en.pdf) ·
  [Español](docs/faro_guide_es.pdf) · [日本語](docs/faro_guide_ja.pdf). The setup installs the one in its language.

## Computers

The first start shows this computer. **Settings → Add...** adds another; **Edit...** (or a double click) changes one;
**Move up** and **Move down** set the order on the widget; **Remove** takes one off the list.

<p align="center"><img src="docs/images/settings_en.png" width="560" alt="The Settings window"></p>

<p align="center"><img src="docs/images/editor_en.png" width="460" alt="Editing a computer reached over SSH"></p>

- **This computer:** Faro runs a small script here, in Windows PowerShell. Claude Code must be signed in here with a
  Claude account (Pro, Max or Team), as `claude` does when you sign in with your subscription.
- **Another computer, over SSH:** its name or IP address, the user (empty: yours), the port and a key file (empty:
  your usual key). Faro uses the OpenSSH client that comes with Windows, with a key that has no passphrase or one
  already loaded in the OpenSSH agent: `ssh user@computer` must already log in without asking anything. The first
  connection to a computer records its host key, and a key that changes later is refused. That computer needs Claude
  Code signed in, and python3 when it is Linux or macOS; a Windows computer needs its OpenSSH server and
  `curl.exe`, which comes with Windows.
- **Its system:** "Find out by itself" asks the computer once per session; Windows, or Linux and macOS, skips that.
- **Test** measures with what the window holds now, before it is saved, and says what came back or why it failed.

## Settings

The windows of Settings, of a computer, of Session pings and About can be resized from any border or corner: from
their normal size (never smaller, so no text is cut) up to about a third larger, and never past the screen they are
on.

| Setting | What it does |
|---|---|
| Language | English, Japanese or Spanish, at once. |
| Theme | Night, Ocean, Retro and High contrast (dark), Paper, Sand, Retro and High contrast (light). The two High contrast themes are solid black or white, with full-strength text and bright colours. The two Retro themes look like the screen of an old handheld console: hard pixels, a monospaced font and bars made of blocks. Also in the menu. |
| Background | How much of the desktop shows through the widget: as the theme (slightly see-through), solid, or an opacity from 90 % down to 30 %. It changes at once. |
| Colours | The three colours of low, middle and high use: as the theme, or one of six sets (green · yellow · red, blue · yellow · red, blue · orange · red, cyan · yellow · magenta, teal · orange · pink, purple · orange · red). Retro dark takes its tint from the first colour, and is blue unless another set is chosen. |
| Measure every | 1, 2, 5, 10, 15, 30 or 60 minutes. Measure now measures at any time. |
| Icon | The colour of the icon tile: night, blue, teal, amber, red or purple. |
| Size on screen, Size | The size of the widget on each screen, from 75 % to 200 %: choose the screen (the widget's own comes first), then its size. It changes at once; each copy on another screen has the size chosen for its own screen. |
| Start Faro when I sign in to Windows | Adds Faro to the programs Windows starts (`HKCU\...\Run`). Not available in a portable copy, whose drive may not be there when Windows starts. |
| Keep the widget above other windows | Off: the widget stays on the desktop, under the windows. |
| Show the widget on every screen | A copy of the widget on each of the other screens. Each copy can be dragged on its own, and Faro remembers where it was left on each screen; a copy appears at once on a screen that is connected later. |
| Look for new versions of Faro once a day | See [Updates](#updates). |
| Reset position | Puts the widget (and each copy) back near the top right corner of its screen, for one lost out of sight. Also in the menu. |
| Session pings... | Opens the window that schedules the session pings: see [Session pings](#session-pings). |

<p align="center"><img src="docs/images/themes_en.png" width="620" alt="The eight themes: Night, Ocean, Paper, Sand, Retro dark, Retro light, High contrast black and High contrast white"></p>

The icon in six colours, each also at 256 px in [`docs/images`](docs/images) (`icon_<colour>.png`) for anyone who
wants to use it:

<p align="center"><img src="docs/images/icon_palette.png" width="620" alt="The icon in its six colours"></p>

## Session pings

The 5-hour window of the plan opens with the first message and resets five hours later, to the minute.
**Settings → Session pings...** sends that first message at times you choose, so that the windows open before your
day and reset inside it: each reset brings a fresh limit.

<p align="center"><img src="docs/images/pings_en.png" width="620" alt="The Session pings window, with its clock"></p>

- **Open the 5-hour windows at set times, from this computer** turns it on; the first time, Faro suggests the times
  for your hours.
- **Days** and **Your hours**: the days the pings run and the hours you work.
- **Pings:** up to six times. Each line names the window it opens and how much of it falls in your hours; a ping that
  comes while a window is already open says it sends nothing. **Suggest** makes the first window reset one hour into
  your day and puts each next ping a minute or more after a reset: for 09:00 to 18:00, 05:00, 10:01 and 15:03, which
  give three fresh limits instead of two.
- **The clock** shows a day, midnight at the top: the green band is your hours, and inside it the 5-hour windows, each
  in its colour, bright where it covers your hours; grey is a window your own first message opens. The red hand, and the
  time in red under the counts, are this computer's clock, which the pings follow. In the middle, how many fresh limits your hours get with the pings, and without them. Drag a dot to move its
  ping (in steps of five minutes; the time box under the list sets any minute), drag an end of the green band to
  change your hours, and double-click the clock to add a ping.
- **OK** keeps the plan and schedules it in the Windows Task Scheduler as `Faro session pings - <user>`, a task for each Windows user, which runs `faro.exe /ping` at each time while you are signed in to Windows, and wakes the computer from sleep when its
  power settings allow wake timers (usually only on mains power). A ping missed while the computer was off is not sent later: it would open the window at the wrong hour.
- **Each ping first measures this computer** and sends nothing when a window is already open, so two computers signed
  in to the same account never send it twice. Otherwise it runs `claude -p hi --model haiku`: one word, with the
  smallest model, without your settings or hooks and without keeping a session. On a computer that has just woken
  up, it waits a little for the network.
- **When the window it finds open ends at an awkward time**, the ping works out the day that follows, counting a
  window from your first message at any time of the working hours. If one more ping, in the minute after that window
  ends, gives the working hours more fresh limits than the plan alone, it leaves it in a task that runs once (`Faro
  session pings - <user> - once`) and that Windows then deletes. Changing the plan removes it. The log then says
  `open 06:00 retry 06:01`, and the Settings show that time.
- Under the clock, the last ping (`pings.log`, beside `faro.ini`): sent, nothing sent because a window was open until a given time, or
  failed and why. Uninstalling Faro removes the task.

## Privacy and how Faro measures

- Each computer measures **its own** Claude account. Faro sends it a short script (PowerShell for Windows, Python for
  Linux and macOS) over the program's standard input; the script reads the sign-in of Claude Code on that computer
  (`.credentials.json` in `~/.claude` or in the folder `CLAUDE_CONFIG_DIR` names, or the macOS keychain), asks `api.anthropic.com` for the usage from there, and
  sends back **only percentages and times**, as one line of JSON. The sign-in token never leaves its computer, and
  nothing is written there.
- When the token is about to expire, the script renews it the way Claude Code does, by running
  `claude -p /usage` on that computer (a local command that spends nothing from the plan).
- Measuring spends nothing from the plan. Session pings, when turned on, are the only messages Faro sends to
  Claude: one word each, through Claude Code, and only when no window is open. Faro talks to no other server, except GitHub for the update check if you
  allow it, which asks only for the number of the latest version.
- `faro.ini` (in `%APPDATA%\Faro`, or beside a portable `faro.exe`) keeps the settings and the list of computers (names,
  addresses, users, ports and the paths of key files; never a key, a password or a token). It is written in UTF-16, so
  names in any language are kept; one written in the ANSI code page by an earlier version is converted once, and the
  file as it was stays beside it as `faro.ini.ansi.bak`.

## Updates

- **Check for updates** in the menu asks GitHub for the latest release; if you said yes when Faro first started (Settings
  can change it), Faro does it by itself once a day.
- When the release is newer, one question: **Update now**, **What's new** (opens the release page) or **Later**.
- **Update now** downloads `Faro-Setup-<version>.exe` and the author's signature of it,
  `Faro-Setup-<version>.exe.sigv2` (ECDSA P-256, checked against two keys built into Faro). The signature is for this
  program, this version and this very file, so the setup of another program or of another version does not pass either;
  a file the signature does not validate is deleted and never run. The setup then runs in silence with the options
  chosen before, waits for Faro to close and starts it again.
- A **portable** copy only offers the download page, and so does a release without that signature.

## Command line

| Option | What it does |
|---|---|
| `/lang:en`, `/lang:ja` (or `jp`), `/lang:es` | The language of the interface, kept in `faro.ini`. The setup passes the one it ran in. |
| `/theme:night`, `ocean`, `paper`, `sand`, `retro-dark`, `retro-light`, `contrast-black` or `contrast-white` | The theme, kept in `faro.ini`. |
| `/opacity:<percent>` | The background's opacity, from 20 to 100 (solid); `0` goes back to the theme's. Kept in `faro.ini`. |
| `/colours:<n>` | The colour set, 1 to 6 in the order of Settings; `0` goes back to the theme's. Kept in `faro.ini`. |
| `/demo` | Shows three invented computers with invented numbers, beside a Faro that may already be running; measures nothing, and its settings go to a throw-away file. The pictures of this README are taken with it. |
| `/ping` | Measures this computer and, when no 5-hour window is open, sends the session ping; writes the result to `pings.log`. The scheduled task runs it. |
| `/picture <file.png>` | Draws the widget with the invented computers of `/demo` into a PNG at twice the size, and exits. |
| `/selftest <log>` | Checks without a window the reading of the probes' answers, times, plan names, ssh names, the session pings' windows, the versions, the release data and the signatures; writes the result to the log. Exit code = failures. |
| `/updated` | Passed by the setup after an update; it leaves the daily look for new versions on. |

<!-- end of the user guide -->

## Build

Needs mingw-w64 GCC on the `PATH` (and its `windres`), and Inno Setup 6 for the setup:

```bat
python tools\make_installer.py
rem -> build\faro.exe and out\Faro-Setup-<version>.exe
```

`tools\build.py` builds only `faro.exe`. The version is written only in `src/version.h`; the program, the setup and the
guides read it from there. The two probes (`src/probe_windows.ps1`, `src/probe_posix.py`) are built into `faro.exe` as
resources. The icons are drawn from `assets/icon.svg` by `tools/make_icon.py` (Microsoft Edge in headless mode draws
the SVG; Pillow writes the icons), the setup pictures by `tools/make_wizard.py`, and the guides by
`tools/make_guide.py` (python-docx, then LibreOffice for the PDF).

A release carries the setup and two signatures of it, each the base64 of an ECDSA P-256 / SHA-256 signature (r||s):

- `Faro-Setup-<version>.exe.sigv2`, which Faro checks, signs the line `faro-windows <version> <sha256>` in UTF-8, with
  one space between its parts and no line break at the end: the version is the tag without its `v`, and `<sha256>` the
  SHA-256 of the setup in lower-case hexadecimal;
- `Faro-Setup-<version>.exe.sig`, which Faro 1.2.2 and earlier check, signs the bytes of the setup.

Tested with Windows 11 Pro x64; built with mingw-w64 GCC 16.2.0 and binutils (windres) 2.47 (WinLibs r3); Inno Setup
6.7.3; Python 3.14.8 with Pillow 12.3.0, numpy 2.5.2 and python-docx 1.2.1; Microsoft Edge 159.0.4402.55 (icons);
LibreOffice 26.8.3.1 (guides to PDF); OpenSSH 10.6p1.

## Checks

| Check | What it proves |
|---|---|
| `faro.exe /selftest <log>` | The parts that need no network and no window: the probes' answers (good ones, model limits, no session, every error), ISO times with offsets and leap days, plan names, the names allowed on an ssh command line (no option can be slipped in), the windows the session pings open (counted from the minute that opens them, one inside an open window doing nothing, the evening's window still open after midnight, the extra ping an open window leaves only when it adds a fresh limit), the name of each user's scheduled task, the place Reset position gives the widget, a portable copy never starting with Windows, version comparison, the release JSON and the author's signature (known signatures; a changed byte, another program, another version or another setup refused). |
| `tools/audit_sources.py` | Copyright and licence header (GPL-2.0-only, SPDX) in every source file, comments in English, line endings, the version written only in `src/version.h`, every interface text in the three languages with the same placeholders, the same scheduled tasks and AppId in the setup as in the program, and no function or global left unused. |

## Licence

Free software under the **GNU General Public License, version 2 only** (GPL-2.0-only), with no warranty — see
[`LICENSE`](LICENSE). © 2026 Gabriel Castiglia. Plain C and the Win32 API, no third-party code.
Icon: a lighthouse drawn for Faro (2026), under the GPL-2.0 like the rest.
