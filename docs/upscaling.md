# DLSS and FSR

Both render each eye at a lower resolution, then rebuild it at full size with much
smoother edges. In VR this is the best cure for shimmering fences, nets and cables.

| Your graphics card | What the launcher offers |
| --- | --- |
| GeForce RTX | NVIDIA DLSS |
| AMD Radeon, Intel Arc, GeForce GTX and other cards with DirectX 12 | AMD FSR |

Without either one, the mod works as before.

## Install

1. Start `breachline.exe`. The launcher checks your graphics card and offers the right one.
2. Choose **Install**. It downloads the files, checks them and sets everything up.
3. Start the game.

If you chose **Not now**, the same button is in **VR Settings > Basics > Performance**.

The files come straight from the vendor's official GitHub page: about 32 MB from
[NVIDIA](https://github.com/NVIDIA-RTX/Streamline) or 58 MB from
[AMD](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK). They are signed
by the vendor and under its own licence, which the launcher shows before the
download. The launcher keeps a file only if it is identical to the one that was
published. They go into `h2-mod\dlss` or `h2-mod\fsr`. To remove them, turn the option off and
delete that folder. Turning it off also restores the render scale and the
game's own anti-aliasing.

## Settings

Installing, or using the switch later, turns the option on, sets the VR render scale
to 77% and switches off the game's own anti-aliasing. Only one of the two runs at a time. To adjust the result:

- **VR render scale:** 67% is lighter on the graphics card, 100% gives the best image.
- **FidelityFX CAS sharpening:** 50% makes a DLSS picture crisper. FSR has its own
  setting, `vr_fsr3Sharpness`.
- **Lighter DLSS:** uses an earlier and faster DLSS model. In NVIDIA's own figures it
  takes 1.30 ms instead of 3.50 ms for a 4K picture on an RTX 2080 Ti. The picture is a
  little less clean in motion. `vr_dlssPreset` overrides it. If the driver rejects
  preset E selected by this option, DLSS returns to the default preset for the session.
- **FSR queue (`vr_fsrQueue`):** uses three recording slots per eye with DirectX 12
  interop. The default is off, with one slot per eye. Changing the setting waits for
  pending FSR work before switching.
- Never change the game's anti-aliasing during a mission: it can crash the game.

DLSS needs NVIDIA driver 512.15 or newer. The launcher tells you when yours is older.

## Is it running?

Enter a mission, open the console with the key above Tab and type `vr_dlss_status`
or `vr_fsr3_status`. The line should end with `reason=ok`. If something is wrong,
the mod carries on without it and the same line gives the reason.

DLSS takes a few seconds to load after the game starts.

| Reason | What to do |
| --- | --- |
| `the DLSS files are not installed` | Choose **Install** in the launcher settings. |
| `the DLSS files are incomplete` | Delete `h2-mod\dlss`, then install again. |
| `DLSS could not start on this GPU or driver` | Update the NVIDIA driver, then restart the PC. |
| `not available with the Vulkan renderer` | Turn off the Vulkan renderer in the launcher. |
| `waiting for motion vectors` | Enter a mission: menus do not provide them. |

## Limits

- Both follow your head movement, not the movement of hands, weapons or
  characters, so these can leave slight trails.
- Neither is offered with the Vulkan renderer.
- DLSS has been played on an RTX 2060 and an RTX 4080 Super. FSR has been
  played in a headset and
  tried on one AMD card. No Intel card has been tested yet.
  Reports are welcome with the
  "It works on my PC" form in the
  [issues](https://github.com/adnaneserrai/Breachline-VR/issues).

NVIDIA, DLSS and GeForce RTX are trademarks of NVIDIA Corporation. AMD, Radeon and
FSR are trademarks of Advanced Micro Devices, Inc. This project is not affiliated
with or endorsed by either company.
