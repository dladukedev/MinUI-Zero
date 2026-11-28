# MinUI Zero

MinUI Zero is a fork of [MinUI](https://github.com/shauninman/MinUI) for handheld retro gaming. It keeps the simple launcher and tunes CPU speed around each game's frame timing. The TrimUI Brick is the main target for battery and performance tuning. Zero also runs on other TrimUI models, the Miyoo Mini family, and Anbernic H700 handhelds.

<p>
  <img src="docs/img/brickpro-menu.png" width="275" alt="MinUI Zero main menu" />
  <img src="docs/img/brickpro-focus-mode.png" width="275" alt="Focus mode showing a selected list" />
  <img src="docs/img/brickpro-ingame-menu-v2.png" width="275" alt="MinUI Zero in-game menu" />
</p>

## Download and install

Back up your card before starting, especially `Roms/`, `Bios/`, `Saves/`, and the hidden `.userdata/` folder. Use the download for your device family. [Original MinUI Zero releases](https://github.com/Zero-Labs-CFW/MinUI-Zero/releases/latest)

| Device | Download |
|---|---|
| TrimUI Brick, Brick Pro, Smart Pro | `MinUI-Zero-trimui-*.zip` |
| Miyoo Mini, Mini Plus, Mini Flip | `MinUI-Zero-miyoo-*.zip` |
| Anbernic H700 models listed below | Anbernic `.img.xz` for a fresh install and `*-update.zip` for updates |
| Anbernic RG28XX already running BaseOS | A separate RG28XX BaseOS frontend ZIP is required. See [BaseOS setup](#anbernic-rg28xx-with-baseos). |

### TrimUI and Miyoo

1. Use a microSD card formatted as FAT32 with an MBR partition table.
2. Extract the downloaded release ZIP and copy its contents directly to the card root, including any hidden folders. Keep the inner `MinUI.zip` zipped. The card should have `MinUI.zip` beside `trimui/` on TrimUI or the `miyoo*` boot folders on Miyoo.
3. Add games to `Roms/` and any required BIOS files to `Bios/`. Safely eject the card, insert it, and power on. Let the first-boot installer finish.
4. To update, extract the new release and copy its inner `MinUI.zip` to the card root. Restart the handheld to install it.

The Mini Plus has been tested on hardware. The original Mini and the Mini Flip are less tested. This build supports the **Mini Flip** model family. The separately named **Miyoo Flip** requires a different build.

TrimUI builds include Zero’s Linux kernel. Before switching to another firmware, put `restore-boot-env.txt` at the card root and boot once to restore the stock boot settings. To enable the Zero kernel again, use `enable-zero-kernel.txt`. [TrimUI kernel details](docs/trimui-kernel.md) · [Kernel source](https://github.com/Zero-Labs-CFW/zero-kernel-source)

### Anbernic H700 standalone

The standalone image includes an operating system. It covers the RG35XX Plus, RG35XX 2024, RG35XX H, Pro and SP, RG40XX H and V, RG34XX and RG34XX SP, RG SP, RG CubeXX, and RG28XX. The RG35XX Plus and H have the most on-device testing on this image, including suspend to RAM. The universal image is a beta.

1. Write the Anbernic `.img.xz` to your microSD card using a tool such as Raspberry Pi Imager. **Flashing erases the selected card.** If your tool requires an uncompressed image, extract the `.xz` first.
2. Insert the card in **TF1** and power on. Wait for the model picker. If the screen is dark or garbled, leave it to cycle through the screen types. The list can take several minutes to appear. Pressing a button restarts the wait.
3. Select your exact model and hold **START**. Allow any setup restart to finish and confirm the screen if prompted.
4. Shut down and put your games and BIOS files on the card's visible data partition. Use its `Roms/` and `Bios/` folders.

To update an existing standalone installation, copy the Anbernic update ZIP to the root of the visible data partition as `MinUI.zip`, keep it zipped, and restart. If the updater asks for a newer base system, back up your data and flash the new image. Check the release notes for versions that require a fresh flash.

On the standalone RG35XX Plus and H, Zero configures its fast boot loader automatically and falls back to stock if startup fails. To restore stock boot, put `fast-boot-off.txt` on the card root and boot once. Remove the file to re-enable fast boot.

### Anbernic RG28XX with BaseOS

This development frontend was built for **RG28XX with BaseOS 1.4.0**. It requires a separate RG28XX BaseOS frontend ZIP. The standard Anbernic release assets are for the standalone installation. The BaseOS frontend ZIP is currently a development artifact and has no public release download.

1. If the RG28XX already has BaseOS 1.4.0, open the visible `BASEOS` volume on its TF1 card. For a new BaseOS card, download `baseos-rg28xx-1.4.0.img.zip`, extract the `.img`, and flash it to TF1. Start the device once to let BaseOS expand the card. At **ADD FRONTEND TO SD CARD**, power off and open the visible `BASEOS` volume on your computer. [BaseOS 1.4.0 release](https://github.com/pvaibhav/BaseOS/releases/tag/v1.4.0) · [BaseOS installation guide](https://github.com/pvaibhav/BaseOS/wiki/BaseOS-Install-Guide)
2. Extract the **RG28XX BaseOS frontend ZIP** on your computer. Copy its contents to the root of the `BASEOS` volume, including the hidden `.system/` folder. The volume should contain `baseos.conf` and `System/launch_frontend.sh`. If you previously installed a custom `System/frontend` binary, back it up and move it off the card so BaseOS uses the launch script.
3. Copy games into `Roms/`, eject the card, insert it in TF1 with TF2 empty, and power on. On the RG28XX, tap **M** to return to the launcher. For libretro games, hold **M** for at least half a second and release it to open the in-game menu.

On Linux or macOS you can run the installer from this checkout with your mounted `BASEOS` volume and the frontend ZIP.

```sh
sh tools/install-rg28xx-baseos.sh "/path/to/BASEOS" "/path/to/RG28XX-BaseOS-frontend.zip"
```

To update the BaseOS frontend, install the newer frontend ZIP the same way. BaseOS itself has a separate `.bosupd` update process. If Zero fails to start, check `baseos-boot.log` and `.userdata/h700/logs/baseos-frontend.log` on the card.

## Add games and PICO-8 carts

Use the existing folders under `Roms/` for Game Boy Color, Game Boy Advance, NES, SNES, Sega Genesis, and PlayStation. You can change the display name of a folder as long as its tag stays at the end. For example, `Roms/Nintendo (FC)/` uses the `FC` emulator pak. Put BIOS files in `Bios/<TAG>/`, such as `Bios/PS/psxonpsp660.bin` for PlayStation. Games and BIOS files are supplied by the owner.

The builds also include paks for Game Boy (`GB`), mGBA (`MGBA`), Super Game Boy (`SGB`), Game Gear (`GG`), Master System (`SMS`), TurboGrafx-16 (`PCE`), and Virtual Boy (`VB`). Create a tagged folder for each system you want. For additional emulators, install a compatible pak under `Emus/tg5040/`, `Emus/miyoomini/`, or `Emus/h700/` for your device. [Pak guide](PAKS.md)

### PICO-8 with fake-08

Create `Roms/Pico-8 (P8)/` on the card and put `.p8` or `.p8.png` carts in it. Select a cart in the launcher. The bundled fake-08 emulator requires no purchase or extra runtime.

### Native PICO-8 on RG28XX with BaseOS

Use a BaseOS frontend ZIP that includes the native PICO-8 bridge. Purchase PICO-8 and extract the **Raspberry Pi** download from your account. [Lexaloffle PICO-8](https://www.lexaloffle.com/pico-8.php)

1. Copy `pico8_64` and `pico8.dat` from that download into `Bios/P8/` on the card.
2. Copy `.system/h700/runtime/zero-loader.exe` from the installed frontend into the same `Bios/P8/` folder. This loader comes from the frontend ZIP.
3. Place local carts in `Roms/Pico-8 (P8)/` and launch one from the menu. The RG28XX pak selects native PICO-8 when it finds the bridge launcher, loader, and runtime files.

You can also pass the extracted Raspberry Pi PICO-8 folder as the third argument to `tools/install-rg28xx-baseos.sh`. Native saves and configuration are stored under `Saves/P8/native/`. Tap **M** to return to MinUI. This setup launches local cartridges.

## Launcher settings and media

- Press **SELECT + START** in the launcher to open Settings. Adjust brightness with **Left/Right**. The RG28XX also shows a Settings entry on the main menu when Focus is off.
- Highlight a game and press **Y** to edit its lists. Press **A** to toggle membership. Add custom lists in `lists.txt` at the card root, one name per line. Favorites is always available.
- To make a small library the home screen, choose **Settings → Focus List**, select a list with at least one available item, and turn **Focus** on. Turn **Recents** off to stop recording plays and hide Recently Played.
- **Lists Lock** prevents list editing. **Menu Hints** controls whether button hints take up a row. **Media Icons** controls where the launcher shows icons for games, movies, and music.
- For optional artwork, put a PNG or JPEG in a `.res/` folder beside the game. Use the full game filename as the base, such as `.res/Example.gba.png`.
- The optional H700 Media Player opens MP4 movies from `Roms/Movies (MEDIA)/` and music albums from `Roms/Music (MEDIA)/`. The RG28XX BaseOS development frontend includes the player in its media-enabled packages. [Media setup and controls](PAKS.md#native-media-player-for-h700)

**Optimize CPU** is an optional per-chip undervolting tool on TrimUI. The original Brick can power down its GPU while browsing the menu. Suspend to RAM is available on supported TrimUI devices and the standalone Anbernic RG35XX Plus and H. Battery and thermal measurements are device-specific. [Benchmarks](docs/bench/README.md) · [Design decisions](docs/DECISIONS.md)

On a supported device running standalone Zero, create `wifi.txt` at the card root with one `SSID:password` per line to configure Wi-Fi. Use `wifi.txt.example` from the release as a template. Keep that file private. If you started from BaseOS, use BaseOS's network settings. [BaseOS configuration](https://github.com/pvaibhav/BaseOS#settings)

## Support and credits

Share bugs and device reports in [GitHub Issues](https://github.com/Zero-Labs-CFW/MinUI-Zero/issues). Include the handheld model, build version, install method, and steps to reproduce. Review logs for personal information before attaching them.

Built on Shaun Inman's MinUI, with contributions and techniques from zhaofengli's MinUI, MyMinUI, NextUI, RetroArch, spruceOS, and muOS. Thanks to BaseOS for the frontend interface on Anbernic. MinUI Zero is independently maintained and provided as-is. [License](LICENSE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
