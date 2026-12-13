<div align="center">
  <img src="Telegram/Resources/art/icon256.png" width="112" height="112" alt="LotusGram" />
  <h1>LotusGram Desktop</h1>
  <p>Неофициальный клиент Telegram для Windows, Linux и macOS.</p>
  <p><strong>Русский</strong> · <a href="README.en.md">English</a></p>
  <p>
    <a href="https://github.com/awog4/LotusGram-Desktop/tree/lotus"><img src="https://img.shields.io/badge/branch-lotus-F78EB8?style=flat-square" alt="lotus" /></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--or--later-F78EB8?style=flat-square" alt="GPL-3.0-or-later" /></a>
  </p>
</div>

LotusGram — форк [Telegram Desktop](https://github.com/telegramdesktop/tdesktop). В планах проекта три дополнения к привычному интерфейсу.

| В планах | Что это даст |
| --- | --- |
| **Режим призрака** | Больше контроля над тем, какие признаки активности видят собеседники. |
| **Собственный плеер** | Обновлённый интерфейс управления воспроизведением в Telegram. |
| **Discord Rich Presence** | Возможность показывать активность из LotusGram в профиле Discord. |

## Скачать LotusGram

Готовые сборки для Windows x64 пока недоступны. Проверить наличие новых версий можно в разделе [Releases](https://github.com/awog4/LotusGram-Desktop/releases).

## Сборка из исходников

Открой инструкцию для своей системы и установи зависимости. Для сборки понадобятся собственные [API ID и API hash](docs/api_credentials.md).

**[Windows](docs/building-win.md) · [Linux](docs/building-linux.md) · [macOS](docs/building-mac.md)**

В инструкциях указаны исходники Telegram Desktop. На этапе клонирования замени команду `git clone` на эту, чтобы скачать ветку `lotus` со всеми подмодулями.

```sh
git clone --branch lotus --recursive https://github.com/awog4/LotusGram-Desktop.git tdesktop
```

Имя папки `tdesktop` совпадает с путями в инструкциях. Дальше переходи к подготовке библиотек.

Если репозиторий уже скачан без подмодулей, выполни в его корне

```sh
git submodule update --init --recursive
```

## Лицензия

LotusGram распространяется под [GNU GPL версии 3 или более поздней](LICENSE) с [исключением для OpenSSL](LEGAL).
