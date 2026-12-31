# RadioHaptics

> [!IMPORTANT]
> **This mod has moved to [davehornik/gtaVI-mods](https://github.com/davehornik/gtaVI-mods/tree/main/radio-haptics).** New versions, downloads and issues are there. This repository is archived and gets no more updates.

![RadioHaptics](https://raw.githubusercontent.com/davehornik/radio-haptics/main/images/cover.png)

Feel the car radio. The bass of whatever is playing goes into the haptics of your DualSense.

## You need

- GTA VI 1.0.2.1 on larp-more-better
- VISE 1.2 or newer
- A DualSense controller, over USB or Bluetooth

## Install

1. Close the game.
2. Copy the folder `plugins` into `LarpMoreBetter/bin`.
3. Start the game, get into a car and turn the radio on.

## Settings

In the VISE menu, under Extensions & Custom Menus -> Radio Haptics:

- **Strength**: how strong the music is in your hands.
- **Punch**: 0 is all of the bass evenly, 200 only the hits.
- **Step Back For The Game**: how much the music steps back while the game itself shakes the pad.

The same settings, and the frequency band, are in `bin/plugins/RadioHaptics.ini`. The file is made on the first start, and changes are read while the game runs.

## Good to know

- Works with all of the game's stations, and with GTA VI Spotify Radio. That mod is not needed.
- It only does something in game build 1.0.2.1. In any other build it leaves the game alone.
- Do not use "Reload Eligible Plugins" in VISE while Spotify Radio is installed: song names disappear until a restart. That is not caused by this mod.

## Uninstall

Delete `RadioHaptics.asi` and `RadioHaptics.ini` from `bin/plugins`.

## Credits

- Mod by davehornik
- VISE by letilav0 (MIT, see `licenses/VISE.txt`)

Unofficial fan-made mod, not affiliated with Rockstar Games or Take-Two Interactive.

## Build it yourself

With [Zig](https://ziglang.org) 0.17.1 in Git Bash:

```sh
ZIG=/path/to/zig.exe sh build.sh
python make_test_sound.py                        # a plain beat for the test
cd build && ./test_menu.exe && rm -f RadioHaptics.ini && ./test_plugin.exe ./RadioHaptics.asi ../test/radio.f32
cd .. && python pack.py                          # makes dist/RadioHaptics-<version>.zip
```

## Licence

MIT, see `LICENSE`.
