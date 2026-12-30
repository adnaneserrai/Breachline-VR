# Breachline VR

![Breachline VR](assets/steamvr/cover.png)

Play the **Call of Duty: Modern Warfare 2 Campaign Remastered** campaign in VR, with your own hands.

Breachline VR runs on several versions of the game and is tuned for Meta Quest Link.

## Features

- **Full motion controls.** Aim, reload, throw grenades and climb with your hands.
- **Help in the headset.** When a gesture is needed, animated hands show it in 3D and light up the button to press. You can walk around them, or turn them off.
- **Smooth on Quest Link.** A frame pacer built for Meta's software removes the stalls that can drop the game to 6 frames per second.
- **DLSS and FSR in one click.** They smooth the shimmering edges of fences, nets and cables. The launcher picks the right one for your graphics card and installs it.
- **A clean picture on the PC.** The game window shows the same smooth DLSS or FSR picture as the headset, for friends or recordings.
- **A launcher for every setting.** Turning, comfort, height, weapons and graphics, in nine languages.
- **Quest Link at full rate.** The mod turns off Asynchronous Spacewarp when the game starts, because it can hold the game at half the headset's refresh rate.

## What Breachline adds to Overlord

Breachline VR is built on [Overlord](https://github.com/Aeka0/Overlord) 0.8.0-beta by Aeka0, which makes the campaign playable in VR. On top of it, Breachline adds:

- One-click DLSS and FSR
- Frame pacing made for Quest Link, which ends the drops to 6 fps
- Tutorials in 3D, with animated hands and your controllers, that you can watch again
- Support for the April 2020 version of the game as well as the February 2021 one
- A smooth picture in the PC window

## Is my game compatible?

**Several versions of the game work**, not only one: April 2020 and February 2021. The mod recognizes yours by itself. You can see it by right-clicking `MW2CR.exe` in the game folder and opening **Properties**.

| Size of `MW2CR.exe` | Version | State |
| --- | --- | --- |
| 14,803,528 bytes | April 2020 | Played in a headset |
| 14,803,144 bytes | February 2021 | Works for one player, in part of a mission |
| Another size | Unknown | The mod checks the game's code. It starts if the code matches, and stops with a message if not. |

**You bought the game and changed some of its files?** It may work too. The mod starts if the game's code still matches one of these versions. We have not tested a modified game yet, so tell us how it goes.

If the mod refuses your version, please open an [issue](https://github.com/adnaneserrai/Breachline-VR/issues) with that size and the store you bought the game from.

You also need:

- Windows 10 or 11, 64-bit
- A legally owned copy of the game
- A PC VR headset with OpenXR or SteamVR, and motion controllers: Meta Touch, Valve Index, HTC Vive or Windows Mixed Reality. We test on a Quest 3S over Link. One player has also played part of a mission on a Quest 3 over Virtual Desktop.
- An NVIDIA, AMD or Intel graphics card with DirectX 11. NVIDIA RTX cards and one AMD card have been tested, no Intel card yet.

## Install

https://github.com/user-attachments/assets/d251004f-ae3c-401e-8fb1-7fd57999d6b3

1. Make a backup of your game folder.
2. Download the ZIP from the [Releases](https://github.com/adnaneserrai/Breachline-VR/releases) page and extract it into the game folder.
3. Run `setup.bat` once. It shows your game version and downloads the base files that are not included here.
4. Connect your headset and open its PC VR home.
5. Run `breachline.exe`.

To update from 1.0.0, close the game, back up your saves and extract the new ZIP over the old files.

## DLSS and FSR

The first time you open the launcher, it looks at your graphics card and offers the right upscaler: **DLSS** on GeForce RTX, **FSR** on AMD, Intel and older NVIDIA cards. Choose **Install** and it sets everything up. The files come straight from NVIDIA or AMD, under their own licence.

DLSS and FSR have both been played in a headset. The mod has also been tried on one AMD card. Intel cards have not been tested yet. The [upscaling guide](docs/upscaling.md) has the details.

## Better frame rate

**Skip the depth pass** in the launcher settings is on by default. It gave the largest gain in the test scene, from 36 to 44 fps. To go further, try these one at a time:

- Turn off ambient occlusion, depth of field and motion blur in the video options.
- Lower the headset resolution if your graphics card is the limit.

Change anti-aliasing from the main menu, never during a mission: it can crash the game.

## How to play

The [player guide](docs/guide/README.md) explains the controls, every weapon and the special moments of the campaign. The same help is in the launcher. The guide is also available in [French](docs/guide/fr/README.md), [Spanish](docs/guide/es/README.md) and [German](docs/guide/de/README.md).

## Common problems

- **The game stays flat on the monitor:** open your headset's PC VR home before starting the game, or type `vr_reinit` in the console.
- **It is locked at 36 fps on Quest Link:** restart the game. Link turns Spacewarp back on each time it restarts, and the mod only turns it off when the game starts. To leave your Link settings alone, delete `quest-link-asw-off.txt`.
- **The ice climb in Cliffhanger starts over again and again:** hold the trigger while the pick hits the ice, and keep holding it. Then do the same with the other hand.
- **VR stops after changing the graphics:** turn off supersampling (SSAA), then restart the game.
- **You need the text console:** start `breachline.exe -console`.
- **Your hands look offset:** redo the controller calibration in the VR settings.

More cases are in the [troubleshooting guide](docs/troubleshooting.md). Still stuck? Press **Ctrl+Shift+F8** in the game and attach the ZIP it creates to an [issue](https://github.com/adnaneserrai/Breachline-VR/issues). Its text files hide your Windows user folder, but crash dumps can still contain it.

## Status

Experimental. Only part of the campaign has been played on this version. Back up your saves, and expect some bugs.

The [technical notes](docs/porting-1279292.md) explain the game version, the frame pacer and how to port a newer release.

## Support the mod

Breachline VR is free. If you enjoy it, you can [leave a tip](https://ko-fi.com/breachline_vr). It is optional and unlocks nothing: everyone gets the same mod.

## License

Made by [Adnane Serrai](https://github.com/adnaneserrai) and released under the [GPL-3.0](LICENSE). See [NOTICE](NOTICE) and the [third-party notices](THIRD_PARTY_NOTICES.md).

This is an unofficial community project, not affiliated with Activision or Infinity Ward. It includes no game executable, archive, sound or artwork.
