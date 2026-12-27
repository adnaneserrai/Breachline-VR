# Changelog

## 1.1.0

- The launcher installs NVIDIA DLSS in one click on GeForce RTX cards. You no longer need a special build.
- On AMD, Intel and older NVIDIA cards it offers AMD FSR instead.
- Both are downloaded from the vendor's official page and checked before use.
- Animated hands show the gesture beside its instruction: ice picks, the running jump in Cliffhanger, reloading, grenades, knife, ropes, goggles and thumb sticks. They hold your controllers, and the button to press lights up. They stay in place, so you can look at them from every side. They play in the training camp and at the first need in a mission. The gesture help switch turns them off. The training camp teaches the reload after the first shots.
- The game window on the PC shows the smooth DLSS or FSR picture too.
- Turning DLSS or FSR off gives the game's own anti-aliasing back, and the launcher says when an NVIDIA driver is too old for DLSS.
- FSR has a switch in the launcher, and keeps subtitles and on-screen text sharp like DLSS does.
- The launcher has a "Support the mod" button for optional tips. They unlock nothing.

## 1.0.0

- Runs on game build 1.1.2.1279292.
- New frame pacing for Quest Link, which ends the drop to about 6 fps.
- Optional NVIDIA DLSS for each eye, with a switch in the launcher.
- Asynchronous Spacewarp is turned off when the game starts on Quest Link.
- No text console opens behind the game. Start with `-console` to get it back.
- `setup.bat` checks the game version and downloads the base files.
- Gesture help in the headset for ice climbing and reloading, in every game language.
- Fixed the left stick swapping left and right after the headset has been tilted past vertical.
- Fixed the same fault blocking the big jump in Cliffhanger: the game now sees you facing the gap.
- With DLSS, subtitles and on-screen text are drawn at full resolution after upscaling, so they stay sharp when you move your head.
- The sharpening setting now also works with DLSS.
- Higher frame rate by default: the game's separate depth pass is skipped in VR, with a switch in the launcher.
- The launcher tells you when `setup.bat` has not been run yet.
- Diagnostic files no longer show your Windows user folder.
- New launcher design, artwork and icon.
- Scenery no longer vanishes at the edges of the view: tight culling is off by default.
