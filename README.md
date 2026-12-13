<div align="center">
  <img src="Telegram/Resources/art/icon_round512@2x.png" width="112" height="112" alt="LotusGram Desktop" />
  <h1>LotusGram Desktop</h1>
  <p>Выразительный и приватный десктопный клиент Telegram на базе Telegram Desktop для Windows, Linux и macOS.</p>
  <p><strong>Русский</strong> · <a href="README.en.md">English</a></p>
  <p>
    <a href="https://github.com/awog4/LotusGram-Desktop/releases"><img src="https://img.shields.io/badge/release-Beta_2-F472B6?style=flat-square&logo=github&logoColor=white" alt="Beta 2" /></a>
    <a href="https://github.com/awog4/LotusGram-Desktop/tree/lotus"><img src="https://img.shields.io/badge/branch-lotus-E974B4?style=flat-square" alt="lotus" /></a>
    <a href="https://github.com/telegramdesktop/tdesktop"><img src="https://img.shields.io/badge/tdesktop_base-7.5.3-2AABEE?style=flat-square&logo=telegram&logoColor=white" alt="Telegram Desktop 7.5.3" /></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--or--later-9C5BFF?style=flat-square" alt="GPL-3.0-or-later" /></a>
  </p>
</div>

---

**LotusGram Desktop** — десктопная версия экосистемы **LotusGram**, построенная на базе [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) и синхронизированная с мобильным клиентом LotusGram.

## Что уже реализовано

| Возможность | Описание |
| --- | --- |
| **MD3 аудиоплеер для мониторов** | Широкоформатное окно плеера в стиле Material Design 3: динамическое ambient-свечение из обложки трека, волнистый MD3-скроббер с вертикальным ползунком, морфинг-кнопка Play/Pause, скорость воспроизведения, громкость, синхронизированные тексты песен (LRCLIB с перемоткой по клику) и живая очередь треков. Открывается кликом по мини-плееру или из *Настройки → LotusGram*. |
| **Обложка трека и Live Music RPC в профиле** | В профиле отображается плашка **«Слушает · Трек»** с закруглённой обложкой альбома (подтягивается из файла или через сервер LotusGram с iTunes/Deezer). По клику открывается карточка Now Playing с вращающимся лотосом, анимацией эквалайзера, волнистым прогрессом и текстом песни — работает и для себя, и для других пользователей LotusGram. |
| **Серверные метки LotusGram** | Общая серверная база меток с мобильным LotusGram (`Developer`, `Beta Tester`, `Supporter` и кастомные метки). Отображаются в списке чатов, шапках диалогов, сообщениях в группах и профилях, а клик по метке в профиле открывает оформленную карточку роли. |
| **Режим призрака (Ghost Mode)** | Гибкий контроль приватности: скрытие прочтения сообщений и историй, подавление статуса «В сети» и «Печатает...», авто-офлайн и опция скрытия играющего трека при активном режиме призрака. |
| **Discord Rich Presence** | Трансляция текущего трека и статуса LotusGram в профиль Discord с настраиваемым Application ID. |
| **Фирменный стиль LotusGram** | Обновлённая иконка приложения и монохромные иконки лотоса в системном трее на Linux, Windows и macOS. |

## Скачать LotusGram Desktop

Готовые сборки для **Linux x64** (`.tar.xz`) и **Windows x64** (`.zip`) доступны в разделе **[Releases](https://github.com/awog4/LotusGram-Desktop/releases)**.

## Сборка из исходников

Открой инструкцию для своей системы и установи зависимости. Для сборки понадобятся собственные [API ID и API hash](docs/api_credentials.md).

**[Windows](docs/building-win.md) · [Linux](docs/building-linux.md) · [macOS](docs/building-mac.md)**

Клонирование ветки `lotus` со всеми подмодулями:

```sh
git clone --branch lotus --recursive https://github.com/awog4/LotusGram-Desktop.git tdesktop
```

Если репозиторий уже скачан без подмодулей, выполни в его корне:

```sh
git submodule update --init --recursive
```

## Лицензия

LotusGram распространяется под [GNU GPL версии 3 или более поздней](LICENSE) с [исключением для OpenSSL](LEGAL).
