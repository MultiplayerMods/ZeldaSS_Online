# Build the optional Link and Linkle pack

This offline tool keeps Link's original resources and adds a second set for Linkle. It works with the [player variants loader](../../PLAYER_VARIANTS.md). All players who want to see and hear both characters should use the same inputs.

## What you need

- Python 3.10 or later (64-bit recommended) and at least 3 GiB free on the output drive. The Windows installer normally includes Tk for file dialogs. No pip packages, compiler or ModRelay checkout are required.
- An unmodified **Skyward Sword HD 1.0.1** RomFS from your own game. Select the folder containing `Object`, `Stage` and `Sound`. The replacement mods alone cannot supply Link's original assets.
- [Linkle on GameBanana](https://gamebanana.com/mods/646616) — download **`linkle_-_hw_3d306.zip`**. Leave it zipped.
- [Female Voice Mod on GameBanana](https://gamebanana.com/mods/676564) — open the author's [Google Drive folder](https://drive.google.com/drive/folders/1tp8g6Z-BKB-YkB36tt-1Pu6N3v_UY8G8) and use **Version2**. Select the downloaded sound file directly, even if it has a custom name. You can also select a ZIP containing one `WZSound` or `.brsar` file. If the folder offers multiple variants, choose one file directly. Use the same variant on all machines.

## Windows

Keep this entire `dual_pack` folder together. Double-click **Build.cmd**, select the requested inputs and choose a directory where the tool can create a new **DualPack** folder. Wait for **Done**. Compression can take several minutes, especially on ObjectPack.

For a build with no prompts, place the following items next to `Build.cmd` before double-clicking it.

```text
dual_pack/
  Build.cmd
  build.py and the other .py files
  romfs/
    Object/NX/ObjectPack.arc.LZ
    Sound/WZSound.brsar
    Stage/D003_8/NX/D003_8_stg_l0.arc.LZ
    Stage/S000/NX/S000_stg_l2.arc.LZ
    Stage/S100/NX/S100_stg_l2.arc.LZ
    Stage/S200/NX/S200_stg_l2.arc.LZ
    Stage/S300/NX/S300_stg_l2.arc.LZ
  linkle_-_hw_3d306.zip
  Version2.zip
```

Those are the only seven game files the tool reads. Instead of `Version2.zip`, you can use a `Version2` folder containing one archive, a file named `WZSound.brsar` or a file named `WZSound`. The tool never edits the inputs. It checks the stock sound and Linkle object pack hashes, validates the archive layouts and decompresses each new LZ11 archive for verification. It refuses to overwrite an existing output folder.

## Command line

Run from this folder on Windows, Linux or macOS. Substitute your own paths and use `py -3` on Windows if needed.

```sh
python3 build.py --romfs "/path/to/romfs" --linkle "linkle_-_hw_3d306.zip" --voice "/path/to/Version2/WZSound.brsar" --out "/path/to/DualPack"
```

The CLI also accepts the extracted Linkle directory. Run `python3 test_builder.py` for small synthetic tests without game files.

## Install

1. In Ryujinx, open the game's mod directory. Copy **DualLink** and **DualVoice** from inside `DualPack` alongside the online mod. Each folder should have its own `romfs` directly inside.
2. Disable the standalone Linkle and Female Voice replacements, old GuestLinkle overrides, legacy DoubleLink ExeFS patches and any mod replacing the same archives. Keep the online mod enabled.
3. In **Synchronization**, set **Play as Linkle** before loading a save. For a Link host and Linkle guests, only the guests enable it.

The result contains the main and Silent Realm outfits, the alternate clawshot and the 7,962-entry sound table. It leaves menus, text and cinematics alone. Keep the generated game data local. Share this builder and the original mod links with other players.
