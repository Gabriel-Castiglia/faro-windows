# Changelog

**English** · [Español](CHANGELOG.es.md) · [日本語](CHANGELOG.ja.md)

## 1.2.6 — 2026-12-23

- **A computer that is switched off is shown in grey:** when the answer for a computer carries `"off":true`, its clock keeps
  the last numbers in grey and says when they were taken. The colours come back with the next normal answer.
- An answer may say when its numbers were taken (`"measured"`, in Unix time), and Faro shows that age.

## 1.2.5 — 2026-12-20

- **Session pings make up for a window opened at another time:** when a ping finds a window open, it
  works out the day that follows and, if one more ping in the minute after that window ends gives the working hours
  more fresh limits than the plan alone, it leaves that ping in a task that runs once and that Windows then deletes. The log says `open 06:00 retry 06:01`, and the
  Settings show the time of the extra ping. Changing the plan removes it.

## 1.2.4 — 2026-12-16

- **Session pings follow Claude's windows to the minute:** a 5-hour window now resets five hours after the message that
  opens it, not at the full hour, and the clock and the suggested times count it that way.
- **Measuring a Windows computer over SSH no longer hangs:** Faro hands the probe to PowerShell on the command line
  instead of on its input, which the SSH client of Windows did not always close.
- **Names in any language in an existing `faro.ini`:** a settings file made by an earlier version is turned into UTF-16
  once when Faro starts; the file as it was stays beside it as `faro.ini.ansi.bak`.
- A release numbered `2.1` and one numbered `2.1.0` count as the same version, as in Faro for Linux.

## 1.2.3 — 2026-12-16

- **Safer updates:** the author's signature now covers the program and its version as well as the file, so Faro installs
  only the very version it offered you. A release without the new signature (`.sigv2`) only offers the download page.
- **Session pings for every Windows user:** the scheduled task now has the name of its user, so several users of one
  computer can each have their own pings. Faro replaces the earlier task by itself.
- **Reset position** puts the widget in the corner of the screen it is on, not of the main one.
- **A portable copy no longer starts with Windows:** the option is off in Settings, which says why.

## 1.2.2 — 2026-12-16

- **Session pings spend less:** each one runs Claude Code without your settings or hooks and keeps no session, so it is
  only the one word it says it is. On a computer that has just woken up, a ping waits a little for the network instead
  of failing.
- **The daily look for new versions** also happens while Faro stays open for days, and one that fails for want of a
  network is tried again an hour later.
- **Clearer reasons when a measurement fails:** a sign-in that was revoked says to run `claude auth login`, and a
  Windows computer without a network says so. A warning printed by Claude Code while it renews the sign-in no longer
  makes the measurement fail.
- **Screens of different scales:** the widget's buttons and their names answer where they are drawn, and Settings, a
  computer, Session pings and About take the scale of the screen they are moved to. When the screens change, the
  widget stays in sight, and goes back to its place when its screen returns.
- Names and key files with characters of any language are kept as written in a new `faro.ini`.
- "Find out by itself" also recognises a Windows computer whose SSH server starts PowerShell.
- Computers measured at the same time no longer hold each other up, and a measurement that takes too long is stopped
  together with everything it started.
- **Session pings** keeps the plan only once Windows has accepted the schedule, and the box with the end of your hours
  shows the time Faro corrected it to.
- Opening Settings from the menu no longer discards the computer being edited; **Measure every** and **Background** show
  the nearest choice when `faro.ini` has another number; About closes with Enter and Esc; and **Browse...** no longer
  keeps the chosen folder in use.

## 1.2.1 — 2026-12-14

- **Two High contrast themes**, black and white: a solid background, full-strength text and bright colours for low,
  middle and high use, in Settings and in the menu.

## 1.2.0 — 2026-12-14

- **Session pings**, in Settings: one word to Claude at the times you choose, Monday to Friday or any days, so the
  5-hour windows open before your day and reset inside it. A 24-hour clock draws your hours and the windows the pings
  open, each in its colour, with how many fresh limits your hours get; its dots and the ends of your hours can be
  dragged, and **Suggest** picks the times for your hours. The pings run from the Windows Task Scheduler, and each one
  first measures this computer and sends nothing when a window is already open.
- **The pings' badge** on the widget, before the buttons: the time of the next ping, or "ping off"; a click on it
  opens Session pings.
- **Resizable windows:** Settings, a computer, Session pings and About grow from any border or corner up to about a
  third larger than their normal size, never smaller than it and never past their screen. About is now a window of
  its own, with the link to the project page.

## 1.1.1 — 2026-12-14

- **The background's opacity**, in Settings: as the theme, solid, or from 90 % down to 30 %.
- **Two Retro themes**, dark and light, drawn like the screen of an old handheld console: hard pixels, a monospaced
  font, a framed panel, and bars and rings made of blocks.
- **Colours**, in Settings: the three colours of low, middle and high use, as the theme or one of six sets.

## 1.1.0 — 2026-12-14

- **The size of the widget on each screen**, from 75 % to 200 %, in Settings: choose the screen, then its size. It
  changes at once, and each copy on another screen takes the size chosen for its own screen. A widget that grows past
  the edge of its screen is brought back inside it.
- User guides with pictures at a higher resolution.

## 1.0.0 — 2026-12-14

First release.

- A desktop widget that shows, for each computer in its list, how much of the Claude plan signed in there has been
  used: the 5-hour session, the week and each model's weekly limit (Fable, for example), with two rings and the times
  of the next resets.
- Measures this computer directly and other computers (Windows, Linux, macOS) over SSH; the sign-in token never leaves
  its computer, and only percentages and times come back. The order of the computers on the widget is yours.
- Warns three days ahead that the sign-in of Claude Code on a computer is about to end.
- Interface in English, Spanish and Japanese; four themes (Night, Ocean, Paper, Sand) and an icon in six colours.
- Optionally on every screen: a copy of the widget on each screen, each remembered where it was left; Reset position
  brings them back into sight.
- Starts with Windows, stays above other windows if asked, hides into the notification area, and closes completely.
- Setup for the user only (no administrator rights) or for all users, with the user guide in its language; updates
  itself, checking the author's signature of each new setup.
