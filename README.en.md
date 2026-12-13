<div align="center">
  <img src="Telegram/Resources/art/icon256.png" width="112" height="112" alt="LotusGram" />
  <h1>LotusGram Desktop</h1>
  <p>An unofficial Telegram client for Windows, Linux and macOS.</p>
  <p><a href="README.md">Русский</a> · <strong>English</strong></p>
  <p>
    <a href="https://github.com/awog4/LotusGram-Desktop/tree/lotus"><img src="https://img.shields.io/badge/branch-lotus-F78EB8?style=flat-square" alt="lotus" /></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--or--later-F78EB8?style=flat-square" alt="GPL-3.0-or-later" /></a>
  </p>
</div>

LotusGram is a fork of [Telegram Desktop](https://github.com/telegramdesktop/tdesktop). Three additions are planned for the desktop client.

| Planned feature | What it adds |
| --- | --- |
| **Ghost mode** | More control over which signs of activity other people can see. |
| **Custom player** | Redesigned playback controls inside Telegram. |
| **Discord Rich Presence** | An option to show LotusGram activity on your Discord profile. |

## Get LotusGram

Prebuilt Windows x64 binaries are not yet available. Check [Releases](https://github.com/awog4/LotusGram-Desktop/releases) for new builds.

## Build from source

Follow the guide for your platform to install the prerequisites. You’ll need your own [API ID and API hash](docs/api_credentials.md).

**[Windows](docs/building-win.md) · [Linux](docs/building-linux.md) · [macOS](docs/building-mac.md)**

The guides use the Telegram Desktop repository. Replace the `git clone` command in the guide with the following command to fetch the `lotus` branch and its submodules.

```sh
git clone --branch lotus --recursive https://github.com/awog4/LotusGram-Desktop.git tdesktop
```

The folder name `tdesktop` matches the paths in the guides. Continue with the library preparation step.

If you already cloned the repository without submodules, run this from its root directory

```sh
git submodule update --init --recursive
```

## License

LotusGram is distributed under the [GNU GPL version 3 or later](LICENSE) with an [OpenSSL linking exception](LEGAL).
