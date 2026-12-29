<img src="data/synaelle-launcher.svg" alt="Red penguin" width="96">

# Synaelle Launcher

> [!CAUTION]
> This app is still experimental and may lack features.

A game launcher for Arch Linux. It runs Windows games through Proton and sets launch options, FPS limits and MangoHud for each game, including those in Steam and Heroic.

It uses the same game list as [Faugus](https://github.com/Faugus/faugus-launcher), and both can be installed side by side.

## Install

Download the package from the [latest release](https://github.com/Synaelle/synaelle-launcher/releases/latest), then:

```bash
sudo pacman -U synaelle-launcher-*-x86_64.pkg.tar.zst
```

FPS limits, VSync, texture filtering and the overlay need `mangohud`, and `lib32-mangohud` for 32-bit games.

## Usage

**+** adds a game, or installs HoYoPlay or Battle.net. Their games then show up inside them.

The skull ends every running Windows program, including those started by Steam.

For a Steam game, set its launch options to:

```
soverlay %command%
```

In other launchers, use the `soverlay run` line shown below the game's options.

## Build from source

```bash
git clone https://github.com/Synaelle/synaelle-launcher
cd synaelle-launcher/packaging/arch
makepkg -si
```

## License

[MIT](LICENSE). The icons are from [Lucide](https://lucide.dev) (ISC), the fonts are Hanken Grotesk (OFL) and Ubuntu Mono (Ubuntu Font Licence).
