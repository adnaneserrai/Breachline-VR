# Troubleshooting

Find the message or the problem you see, then follow the steps. If nothing helps,
press **Ctrl+Shift+F8** in the game and attach the ZIP it creates to an
[issue](https://github.com/adnaneserrai/Breachline-VR/issues).

## Installation

### setup.bat says MW2CR.exe is not here

The files were extracted to another folder. Extract the ZIP into the folder that
contains `MW2CR.exe`, then run `setup.bat` again.

### setup.bat says the download is damaged or has changed

The downloaded file is not the expected one, so nothing from it was installed.
Run `setup.bat` again later.

### setup.bat could not open the archive

Install 7-Zip from [7-zip.org](https://www.7-zip.org), then run `setup.bat` again.

### setup.bat does not know the game version

The script goes on, and the mod checks the game code when it starts. See
[Game builds](game-builds.md) for the known versions.

### The launcher says the base files are not installed

Close the launcher, run `setup.bat` in the game folder, then start
`breachline.exe` again.

## Launcher

### A required game file is missing or invalid

Restore the file named in the message from your own game installation. The mod
does not include game files.

### The OpenXR loader is missing

Choose **Fix** in the launcher. It puts back `openxr_loader.dll`, which must stay
beside `breachline.exe`.

### The game configuration could not be read

Check that you can write to the game folder, and that the configuration is a text
file under 4 MiB.

### Settings are not saved

Check the folder permissions and the free disk space. The launcher must also be in
a supported game folder.

### The launcher warns about SSAA

VR needs SSAA at 1×, which means off. Choose **Fix** in the launcher, or turn SSAA
off in the graphics options and restart the game.

### The launcher warns about shader preloading

Preloading shaders can crash the game while it loads. Choose **Fix** to turn it
off.

### The launcher warns about shadow caching

Cached shadows can look wrong in VR. Choose **Fix** to turn off the sun and spot
shadow caches.

### The launcher warns about video memory

Filling the remaining video memory slows down streaming and other VR software.
Choose **Fix** to turn the option off.

## DLSS and FSR

### The NVIDIA driver is too old for DLSS

Update it to version 512.15 or newer on [nvidia.com](https://www.nvidia.com),
then restart the PC.

### The DLSS or FSR download failed

Check your internet connection, then try again. The game can be played without
DLSS or FSR in the meantime.

### The DLSS or FSR files could not be saved

Close the game, check the free disk space, then try again.

### DLSS or FSR is on but the picture does not change

Type `vr_dlss_status` or `vr_fsr3_status` in the console. The reason is explained
in [DLSS and FSR](upscaling.md).

## In the headset

### The game stays flat on the monitor

Open your headset's PC VR home before starting the game, or type `vr_reinit` in the
console.

### The headset is on Steam Link

Steam Link needs SteamVR. Connect the headset before starting the game. See
[Runtime selection](client-installation.md#runtime-selection).

### OpenXR does not work with my headset

Choose OpenVR in **VR Settings > Basics > VR backend**. It uses SteamVR. The choice
applies the next time you click Singleplayer.

### The game is locked at 36 fps on Quest Link

Restart the game. Link turns Spacewarp back on each time it restarts, and the mod
only turns it off when the game starts.

### The hands look offset

Redo the controller calibration in the VR settings. The settings are listed in
[Launcher settings](settings.md#calibration).

### An object does not respond

Release the buttons, move the hand closer and press again. More cases are in the
[player guide](guide/world-trouble.md).

### The ice climb starts over again and again

Hold the trigger while the pick hits the ice, and keep holding it. Then do the same
with the other hand. See [ice-pick climbing](guide/climbing.md).
