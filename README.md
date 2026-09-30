<div align="center">

# 🦖 Dino Runner for Flipper Zero

**The Chrome "No internet" dinosaur game — 1:1 on your Flipper.**
Same rules, same physics, same randomness, same pixel art. Jump the cacti,
duck the pterodactyls and survive the night.

![Platform](https://img.shields.io/badge/platform-Flipper%20Zero-orange)
![Language](https://img.shields.io/badge/language-C-blue)
![Firmware](https://img.shields.io/badge/firmware-official%201.x-lightgrey)
![License](https://img.shields.io/badge/license-MIT%20%2B%20BSD-green)
[![Build](https://github.com/King-Kong-341/Flipper-Zero-Games_Dino_Runner/actions/workflows/build.yml/badge.svg)](https://github.com/King-Kong-341/Flipper-Zero-Games_Dino_Runner/actions/workflows/build.yml)

<img src="images/gameplay.gif" width="49%"> <img src="images/boot.gif" width="49%">

</div>

---

## 📁 What's in here?

| Folder | What it is | Who needs it |
|---|---|---|
| 📦 **[`Dino Runner/`](Dino%20Runner/)** | the finished game: **`dino_runner.fap`** | everyone — this is the file for your Flipper |
| 🧩 [`source/`](source/) | the C source code | only if you want to build or change the game |
| 🖼 [`images/`](images/) | the pictures on this page | — |

## 🎯 What is this?

You know it: no internet in Chrome, a little T-Rex appears — press space and
it starts running. This is that game for the Flipper Zero, as close to the
original as possible:

- **Ported line by line** from the official Chromium source code: gravity,
  jump speed, variable jump height, speed-up, obstacle gaps and the random
  choice of obstacles all use the original numbers and formulas.
- **The original pixel art** — T-Rex, cacti, pterodactyls, clouds, moon
  phases, stars and the bumpy ground — shown at half size.
- **Everything the original does:** small, large and grouped cacti,
  pterodactyls at three heights (from speed 8.5 on), a score flash with a
  sound every 100 points, night falls every 700 points for 12 seconds,
  the ground opens up after the first jump, "GAME OVER" with the restart
  button.

## 📥 Installation

1. Open the folder **[`Dino Runner`](Dino%20Runner/)** and click
   **`dino_runner.fap`** → **Download** (the ⬇ button on the right).
   It's also on the [Releases page](https://github.com/King-Kong-341/Flipper-Zero-Games_Dino_Runner/releases).
2. Open [qFlipper](https://flipperzero.one/update) on your computer and
   connect your Flipper via USB.
3. In qFlipper's **File Manager**, copy the file to **`SD Card/apps/Games/`**.
4. On the Flipper: **Menu → Apps → Games → Dino Runner**. Run!

> Made for the **official Flipper firmware 1.x**. If the app doesn't start
> on your firmware, build it yourself (see the end of this page).

## 🎮 How to play

| Key | In the game | In menus |
|---|---|---|
| **OK** or **▲ Up** | jump — **hold it to jump higher** | select (Up on the title screen: start right away) |
| **▼ Down** | duck — in the air: drop down fast | move |
| ◀ ▶ | — | move / change a value |
| **Back** | pause menu | go back · on the title screen: exit |

- Jump over the **cacti**. Low **pterodactyls**: jump. Middle ones: **duck**.
  High ones: just keep running.
- The game gets **faster and faster**. Every **100 points** the score flashes,
  at **700** the night falls.
- After a crash: **OK** (after a moment) starts a new run, **Back** goes to the menu.

## ✨ Features

- 🌐 **Boot animation** like the real thing: "Connecting…" → "No internet" →
  the dino walks onto the title screen (skippable, can be turned off)
- 🦖 **Title screen** with the waiting, blinking T-Rex — press PLAY and it
  hops off, just like pressing space in Chrome
- 🏆 **Top 10** with date and time, plus **stats**: games, total score,
  average, jumps, ducks, time played
- ⏸ **Pause menu**: resume, restart, back to the menu
- ⚙️ **Settings**: sound, volume, vibration, LED, **light / dark theme**
  (like Chrome's dark mode), intro, reset scores
- 🔊 **Sound, vibration & LED**: the original's jump, score and crash sounds
  on the Flipper's speaker, a buzz when you crash, green LED for every 100
  points and a new high score
- ❓ **Help pages** with little animations

## 🖼 Screens

| | | |
|:-:|:-:|:-:|
| <img src="images/no_internet.png"> | <img src="images/title.png"> | <img src="images/gameplay.png"> |
| "No internet" | Title screen | Running |
| <img src="images/birds.png"> | <img src="images/night.png"> | <img src="images/game_over.png"> |
| Pterodactyl | Night at 700 | Game over — new high score |
| <img src="images/top10.png"> | <img src="images/settings.png"> | <img src="images/dark_theme.png"> |
| Top 10 | Settings | Dark theme |

<sub>Screens and GIFs are rendered on a PC with the Flipper's real fonts —
pixel-accurate, but the orange is just for looks.</sub>

## 🔍 Good to know

The original plays in a 600 px wide window; the Flipper shows the same world
at half size, so you see a bit less of the road ahead. Chrome has its own rule
for narrow screens (like phones): the game **starts a little slower** and
speeds up from there — Dino Runner uses exactly that rule. On the very
highest jumps the dino's head touches the top of the screen for a moment.

## 🛠 Build it yourself

Only needed if the ready-made file doesn't work on your firmware or you want
to change something. You need [Python 3](https://www.python.org/downloads/):

```bash
pip install ufbt
cd source
python -m ufbt            # -> source/dist/dino_runner.fap
python -m ufbt launch     # or: build, install and start it on a connected Flipper
```

All original game constants are at the top of [`source/dino.h`](source/dino.h).

---

Based on the Chrome dino game by **The Chromium Authors** (BSD license) —
an independent fan port, not affiliated with Google. Port and extras by King-Kong-341,
MIT licensed. See [LICENSE](LICENSE).
