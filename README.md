# C200 Studio

Adjust the Anker PowerConf C200 on Linux. See changes in the live preview. The app follows Omarchy's theme and language.

![C200 Studio showing the camera controls](docs/preview.png)

## Install on Arch or Omarchy

For up-to-date Arch or Omarchy on x86_64. Run the same command to update, then reopen the app.

```sh
curl -fLO https://github.com/macvinny/c200-studio/releases/latest/download/c200-studio-x86_64.pkg.tar.zst && sudo pacman -U ./c200-studio-x86_64.pkg.tar.zst && bash /usr/share/c200-studio/install-papercraft
```

On Omarchy, this also installs an icon that follows your theme in the Papercraft icon set.

Open **C200 Studio** from the launcher or run `c200-studio`.

## Use

- **Image** adjusts color, white balance, and anti-flicker.
- **Lens** adjusts exposure and focus.
- **Framing** adjusts field of view, zoom, position, and horizontal flip.

Edits go straight to the camera and stay when you close the app. **Restore defaults** applies the camera's reported defaults and the verified 78° field of view. The app keeps settings whose defaults it cannot verify.

If another app is using the camera, close its preview and click **Retry preview**. Press **?** for shortcuts.

Supported camera: Anker PowerConf C200 (USB `291a:3369`).

## Build from source

Requires a C/C++ compiler, CMake, and Qt 6 Base, Declarative, and Multimedia.

```sh
bin/test
./build/c200-studio
```

MIT. Camera controls use [Eran Sandler's C200 library](https://github.com/erans/anker-powerconf-c200-linux-tools/tree/1912f8690802346557f6bc1d1024e31dec1c7273). The desktop integration comes from the Omarchy app templates.
