<p align="center"><img alt="Buckle" src="/program_info/io.github.higer1ch.Buckle.svg" width="128"></p>

<h1 align="center">Buckle</h1>

<p align="center">
  A personal fork of <a href="https://github.com/ElyPrismLauncher/Launcher">PineconeMC (ElyPrismLauncher)</a>, which is a fork of <a href="https://github.com/PrismLauncher/PrismLauncher">Prism Launcher</a>.<br />
  It is <b>not</b> endorsed by or affiliated with PineconeMC, Prism Launcher, Ely.by or TLauncher.
</p>

<p align="center"><img alt="The main window of Buckle" src="docs/screenshots/main-window.png" width="800"></p>

## Что это

Лаунчер Minecraft для тех, кто переходит с TLauncher. От PineconeMC отличается тем, что:

- **переносит сборки из TLauncher**: моды, настройки, миры, ресурспаки. Сам TLauncher при этом не меняется;
- **переносит сборки из официального лаунчера**: версию, загрузчик модов, миры, моды, настройки и память. Официальный лаунчер тоже не меняется;
- **показывает скины TLauncher**: мод скинов ставится сам, если включить галочку. Нужен Fabric, Quilt или Forge;
- офлайн-аккаунт добавляется сразу, по одному нику, входы через Ely.by и Microsoft тоже работают. Каталог CurseForge тоже доступен сразу, свой ключ можно указать в разделе «Службы» в настройках;
- **красивый вид главного окна**: кожаный ремень, кнопка «Играть» в виде пряжки, скриншоты сборок на фоне и кот. Разделы открываются в том же окне, есть шесть палитр. У новых пользователей включён сразу, переключается в «Параметры» → «Внешний вид»;
- своя тема пиксельных иконок «Buckle». Остальные темы остались в настройках;
- **Horizon** — Minecraft 26.3, заново написанный на Rust проектом [Horizon](https://github.com/horizon-rust/horizon): «Добавить сборку» → Horizon. Buckle сам скачивает Horizon, проверяет подписи и готовит игру из ваших файлов Minecraft. Есть каталог модов, шейдеров и ресурспаков Horizon. Запускается только с аккаунтом Microsoft, на котором куплен Minecraft: Java Edition. Нативные моды Horizon пока не поддерживаются;
- не сбивает адрес серверов при закрытии настроек, из-за чего могла появляться ошибка загрузки метаданных.

## What is different from PineconeMC

- **Import from TLauncher**: Add Instance → TLauncher copies mods, configs, worlds and packs into a new instance. TLauncher's files are only read.
- **Import from the official launcher**: Add Instance → Minecraft Launcher copies an installation with its version, mod loader, worlds, mods, settings and memory. The official launcher's files are only read.
- **TLauncher skins**: an optional setting installs and updates TLauncher's skin mod (TLSkinCape). It is downloaded from TLauncher's servers and is not part of this repository.
- **Pretty main window**: a leather belt with the play button as its buckle, screenshots of the instances in the background and a cat. Sections open inside the same window, and there are six color palettes. On by default for new users, can be switched in Settings → Appearance.
- **Buckle icon theme**: pixel leather and metal icons, on by default for new users. The other themes are still there.
- **Horizon**: Add Instance → Horizon makes an instance of [Horizon](https://github.com/horizon-rust/horizon), Minecraft 26.3 rewritten in Rust by the Horizon project. Buckle downloads it from Horizon's signed release list, prepares it from the player's own Minecraft files and launches it with the session on standard input. Mods, shader packs and resource packs come from Horizon's signed mod index; native mods are not supported yet. It starts only with a Microsoft account that owns Minecraft: Java Edition. Horizon is not part of this repository and is not affiliated with it.
- Automatically selected servers are kept when the settings are closed.

Ely.by, Microsoft and offline accounts work right away. The Microsoft login uses the client ID of Prism Launcher, so Microsoft shows that name when you sign in. CurseForge works right away too; you can set your own API key in the settings (Services page).

## Screenshots

<p align="center">
  <img alt="Add Instance: Horizon" src="docs/screenshots/add-horizon.png" width="800"><br />
  <i>Add Instance → Horizon</i>
</p>
<p align="center">
  <img alt="Horizon's mod catalog" src="docs/screenshots/horizon-catalog.png" width="800"><br />
  <i>Horizon's mod catalog, checked against its signed index</i>
</p>

## Installation

Windows x64: download the portable zip from [Releases](https://github.com/higer1ch/buckle-launcher/releases), unpack it and run `buckle.exe`. All data is stored in the same folder.

Linux x86_64: download `Buckle-Linux-x86_64.AppImage` from [Releases](https://github.com/higer1ch/buckle-launcher/releases), allow it to run (`chmod +x`) and open it. The data is stored in `~/.local/share/Buckle`. There is also a portable `tar.gz`: unpack it and run `Buckle`, the data stays in the same folder.

There are no builds for macOS.

## Building

See the [build instructions](https://prismlauncher.org/wiki/development/build-instructions) of Prism Launcher.

## Bugs

Please report problems with this fork [here](https://github.com/higer1ch/buckle-launcher/issues), not to PineconeMC or Prism Launcher.

## License

All launcher code is available under the GPL-3.0-only license, see [LICENSE](LICENSE) and [COPYING.md](COPYING.md).
The logo of Prism Launcher and related assets are under the CC BY-SA 4.0 license.
