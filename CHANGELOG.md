# Changelog

## Unreleased

- Deliberate holstering takes priority over automatic returns. Letting go to load a round requires Trigger to be up at the end of the update.
- The launcher shows an **Update** button when a newer version is out. One click downloads it, installs it and restarts the launcher. It is optional, and your settings and saves are kept.
- Added optional physical crouching and standing, off by default. It has not been tried in a headset.
- New option "Lighter edges of the view": less detail at the edges, where the lenses are blurry, to free the graphics card. GeForce GTX 16 and RTX cards. Off by default.
- New option "Lighter DLSS": a faster DLSS model, mainly for RTX 20 and 30 cards. Off by default. If preset E is rejected, DLSS returns to the default preset for the session.
- FSR uses one recording slot per eye by default. The `vr_fsrQueue` console option allows three slots with DirectX 12 interop. Changes wait for pending FSR work. A fence error turns FSR off for the session.
- The Ctrl+Shift+F8 report includes GPU timings for stereo frames submitted through OpenXR and OpenVR.

## 1.1.1

- A weapon you let go of away from your body goes back to a free slot, on your back or at your waist, instead of falling. A setting under Gameplay > Weapon interaction brings the drop back.
- Loading the rocket launcher and the grenade launcher under the barrel is easier: you can let go of Trigger just in front of the tube.

## 1.1.0

- Runs on more game versions: the February 2021 build (`MW2CR.exe` of 14,803,144 bytes) as well as the April 2020 one. Another build starts if its code matches. One player has played part of a mission on the February 2021 build.
- Runs on processors without AVX2.
- Bindings for Windows Mixed Reality controllers. A touchpad click replaces the upper face button. Not tested on a real controller.
- `setup.bat` no longer needs 7-Zip on Windows 10.
- The launcher installs NVIDIA DLSS in one click on GeForce RTX cards. You no longer need a special build.
- On AMD, Intel and older NVIDIA cards it offers AMD FSR instead.
- Both are downloaded from the vendor's official page and checked before use.
- Animated hands show the gesture beside its instruction: ice picks, the running jump in Cliffhanger, reloading, grenades, knife, ropes, goggles and thumb sticks. They hold your controllers, and the button to press lights up. They stay in place, so you can look at them from every side. They play in the training camp and at the first need in a mission. The gesture help switch turns them off. The training camp teaches the reload after the first shots.
- A weapon guide shows the next step when you are stuck, one step at a time: belt-fed machine guns such as the M240 in No Russian, grenade launchers and shotguns under the barrel (firing and loading), pump shotguns, bolt-action rifles, the revolver, break-open weapons and the rocket launcher. It leaves you alone once you have done a step twice.
- More tutorials for the campaign: snowmobile, mounted guns, the missile notebook, claymores, the heartbeat sensor, guided launchers, aiming, and the last scenes of Endgame.
- In every weapon tutorial the weapon keeps its place, and the finger lights up with the button it presses.
- Every tutorial can be watched again: pause during a mission, choose "VR tutorials", then a gesture. This works with the gesture help turned off too.
- Endgame: pulling the knife out also works by pulling your hand away, not only by twisting your wrist.
- Fixed the heartbeat sensor instruction, which named Grip instead of Trigger.
- Reloading the M240, MG4 and RPD is easier: the ammo box and the belt catch from much further away, and grabbing the belt no longer picks the open cover instead.
- Fixed the reload help from 1.0.0, which named the wrong button. You take a magazine at your waist with Trigger, and many weapons drop the old one with B or Y.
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
