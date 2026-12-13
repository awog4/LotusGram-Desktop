<div align="center">
  <img src="Telegram/Resources/art/icon_round512@2x.png" width="112" height="112" alt="LotusGram Desktop" />
  <h1>LotusGram Desktop</h1>
  <p>An expressive, privacy-focused Telegram desktop client built on Telegram Desktop for Windows, Linux, and macOS.</p>
  <p><a href="README.md">Русский</a> · <strong>English</strong></p>
  <p>
    <a href="https://github.com/awog4/LotusGram-Desktop/releases"><img src="https://img.shields.io/badge/release-Beta_2-F472B6?style=flat-square&logo=github&logoColor=white" alt="Beta 2" /></a>
    <a href="https://github.com/awog4/LotusGram-Desktop/tree/lotus"><img src="https://img.shields.io/badge/branch-lotus-E974B4?style=flat-square" alt="lotus" /></a>
    <a href="https://github.com/telegramdesktop/tdesktop"><img src="https://img.shields.io/badge/tdesktop_base-7.5.3-2AABEE?style=flat-square&logo=telegram&logoColor=white" alt="Telegram Desktop 7.5.3" /></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--or--later-9C5BFF?style=flat-square" alt="GPL-3.0-or-later" /></a>
  </p>
</div>

---

**LotusGram Desktop** is the desktop companion to the **LotusGram** ecosystem, forked from [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) and synced with the LotusGram mobile client.

## Features

| Feature | Details |
| --- | --- |
| **Widescreen MD3 Audio Player** | Dedicated Material Design 3 desktop player window with dynamic album-art ambient glow, wavy MD3 scrubber with vertical pill thumb, morphing Play/Pause squircle, playback speed & volume controls, click-to-seek synced lyrics (LRCLIB), and a live clickable playlist queue. Click the top player bar or open from *Settings → LotusGram*. |
| **Profile Track Cover Art & Live Music RPC** | Displays a live **Now Playing** pill with rounded album cover art right in user profiles (resolved from embedded artwork or the LotusGram cover server with iTunes/Deezer fallback). Clicking opens an interactive MD3 Now Playing card with rotating lotus aura, animated equalizer, wavy progress bar, and synced lyrics — synced across Desktop and Android. |
| **Server-Side Community Badges** | Shared badge database with LotusGram Mobile (`Developer`, `Beta Tester`, `Supporter`, and custom roles). Rendered across chat lists, dialog headers, group message sender names, and user profiles with a clickable role info sheet. |
| **Ghost Mode** | Granular privacy controls: suppress read receipts, story views, online presence, typing indicators, auto-offline, and optional Now Playing suppression while Ghost Mode is active. |
| **Discord Rich Presence** | Broadcast your currently playing track or LotusGram status to Discord with a configurable Application ID. |
| **LotusGram Branding & Tray Icons** | Full LotusGram app icon and monochrome lotus tray icons across Linux, Windows, and macOS. |

## Download

Prebuilt **Linux x64** (`.tar.xz`) and **Windows x64** (`.zip`) releases are published in **[Releases](https://github.com/awog4/LotusGram-Desktop/releases)**.

## Build from source

Follow the guide for your platform to install the prerequisites. You’ll need your own [API ID and API hash](docs/api_credentials.md).

**[Windows](docs/building-win.md) · [Linux](docs/building-linux.md) · [macOS](docs/building-mac.md)**

Clone the `lotus` branch with all submodules:

```sh
git clone --branch lotus --recursive https://github.com/awog4/LotusGram-Desktop.git tdesktop
```

If you already cloned without submodules, run:

```sh
git submodule update --init --recursive
```

## License

LotusGram is distributed under the [GNU GPL version 3 or later](LICENSE) with an [OpenSSL linking exception](LEGAL).
