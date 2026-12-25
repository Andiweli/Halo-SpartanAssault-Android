# Halo: Spartan Assault for Android and OUYA

Unofficial Android launcher for the iOS version of **Halo: Spartan Assault**. It loads the original game code from
**your own IPA file** and replaces the Apple system functions with Android ones. The game is not emulated and not rebuilt.

[![Release](https://img.shields.io/github/v/release/Andiweli/Halo-SpartanAssault-Android?label=release)](https://github.com/Andiweli/Halo-SpartanAssault-Android/releases/latest)
![OS](https://img.shields.io/badge/Android-4.1%2B-green)
![Architecture](https://img.shields.io/badge/architecture-32bit-orange)
![Controls](https://img.shields.io/badge/Controls-Gamepad%20%2F%20Touch-blueviolet)
![AI](https://img.shields.io/badge/AI-assisted%20coding-6e7781)

[![Join The Lair on Discord](https://img.shields.io/badge/Discord-The%20Lair-5865F2?logo=discord&logoColor=white)](https://discord.gg/AB3WVBqD5G)



**[Download the latest version](https://github.com/Andiweli/Halo-SpartanAssault-Android/releases/latest)** (APK for Android and OUYA)

> [!IMPORTANT]
> **You need your own copy of the game.** Nothing here contains game files, and this project does not offer, link to or
> help to find them. Please don't share the files the app makes from your copy.

## Features

- Runs the original iOS game code, 32-bit and 64-bit
- Made for Android 4.1 and newer, including the **OUYA**
- One-time import of the game files from your IPA, with the textures converted for the device
- Controller support in the menus and in the game, with the game's own button symbols; on the OUYA they show **O, U, Y, A**
- The game's own touch controls; it switches to whatever you used last, touch or controller
- Films with subtitles, which can be skipped
- Starts straight into the main menu, without a Microsoft account or sign-in

## Where it stands

As of version 1.0, tested with the builds right before the release:

| Part | State |
|---|---|
| Menus, sound, films | Work on the Retroid Pocket Flip 2 and the OUYA |
| Import of the IPA | Works on the Retroid Pocket Flip 2 (50 seconds) and the OUYA (five and a half minutes) |
| Missions | All 30 start and run on both devices; none of them has been checked systematically to the end |
| Controller | Menus, moving, aiming, shooting and the other buttons work |
| Touch | Works in the menus; moving, aiming and shooting work, two fingers at the same time are not tested |
| 64-bit | Import, films, menus and mission A-1 work, the other missions are not tested yet. It keeps its own saves and can't read those of the 32-bit version |
| Achievements and leaderboards | Not available, they need Xbox Live |

### Speed

Measured at 720p with the 32-bit version:

| Device | Main menu | Missions |
|---|---|---|
| OUYA (Android 4.1.2, Tegra 3) | 60 FPS | 32 FPS on average; slowest F-1 and F-2 with about 23, fastest B-2 with about 51 |
| Retroid Pocket Flip 2 (Android 13) | 60 FPS | 60 FPS |

Measured in the first 20 seconds or so of each mission. Other devices have not been tested yet.

## Requirements

- An ARM device with Android 4.1 or newer and OpenGL ES 2.0
- About 700 MB of free space for the imported game files, plus room for the IPA itself during the import if it is
  not on a USB drive
- A game controller or a touchscreen
- Your own IPA file of Halo: Spartan Assault, **iOS version 1.1.1**

Other versions of the game don't work. An IPA that is encrypted by the App Store can't be used either; the app checks both
and tells you.

## First start

1. **Copy your IPA file to the device**, for example to the `Download` folder. On the OUYA, a USB drive is best.
2. **Install the APK** from the [latest release](https://github.com/Andiweli/Halo-SpartanAssault-Android/releases/latest).
3. **Start the app.** It looks for the file by itself. If it is not listed, pick it with *Choose a file …*
   (Android 4.4 and newer).
4. **Wait for the import.** It takes about a minute on a fast device and longer on older ones. After that the game starts.

The import happens only once. The IPA is not needed afterwards and can be removed from the device.

## Controls

| Button | OUYA | In the menus |
|---|---|---|
| D-pad | D-pad | Move |
| A | O | Select |
| B | A | Back; in the main menu: quit the game |
| L1, R1 | L1, R1 | Previous, next |

The buttons for the missions are shown in the game itself, in its settings under the controls.

## Building

You need the Android SDK (platform 36), NDK 23.2.8568313, CMake 3.22.1 and JDK 17 or newer. This NDK is the last one that
supports Android 4.1.

```
./gradlew assembleDebug
```

The result is `app/build/outputs/apk/debug/app-debug.apk`. It contains no game files.

## Legal

This is a non-commercial fan project. It is not affiliated with, endorsed by or sponsored by Microsoft, Xbox Game Studios,
Halo Studios (formerly 343 Industries) or Vanguard Games.

Halo, Halo: Spartan Assault and Xbox are trademarks of Microsoft. The game, its code, art, music, sound and films belong to
their owners. All other trademarks belong to their owners as well. They are named here only to say which game and which
devices this project is about.

## License

The project's own source code: [MIT](LICENSE).

The license does not cover the game, its files, its trademarks or pictures that show Halo artwork, such as the app icons.
