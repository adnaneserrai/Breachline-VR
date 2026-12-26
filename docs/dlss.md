# DLSS on GeForce RTX cards

DLSS renders each eye at a lower resolution, then rebuilds it at full size with
much smoother edges. In VR it is the best cure for shimmering fences, nets and
cables.

The DLSS code is part of this repository. NVIDIA's files are not, and the ZIP on
the Releases page is built without them: the mod is under GPL-3.0, and the NVIDIA
licence does not allow the SDK to fall under an open source licence. You can make
your own build, for your own use, with one of the two methods below.

## Method 1: let GitHub build it

You need a free GitHub account and nothing to install.

1. Read the [NVIDIA DLSS SDK licence](https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt).
2. Open [github.com/new/import](https://github.com/new/import) and paste
   `https://github.com/adnaneserrai/Breachline-VR`. Choose **Private**. A fork will not
   work, because forks of a public repository are public.
3. In your copy, open **Actions**, choose **Build with DLSS**, then **Run workflow**.
   Tick the licence box and start it.
4. Wait for the build, usually 30 to 60 minutes. It uses your account's free
   Actions minutes.
5. Open the finished run and download `breachline-vr-dlss-personal`.
6. Follow the normal [installation steps](../README.md#install), with this ZIP
   instead of the one from Releases.

Keep the result for yourself. Do not publish it or make your copy public.

## Method 2: build it on your PC

You need Git, Python, Node.js and Visual Studio 2022 with the C++ workload.

```powershell
git clone --recursive https://github.com/adnaneserrai/Breachline-VR.git
cd Breachline-VR
powershell -ExecutionPolicy Bypass -File tools\get_dlss_sdk.ps1 -AcceptLicense
.\tools\premake5.exe vs2022
msbuild build\breachline.sln /t:client /m:2 /p:Configuration=Release /p:Platform=x64
```

Run the last command from a Developer PowerShell for Visual Studio. Then install
the normal release and replace `breachline.exe` with the one from
`build\bin\x64\Release`. Copy `deps\ngx\nvngx_dlss.dll` next to it.

## Turn it on

Start the game, stay in the **main menu**, open the console with the key above Tab
and enter these one at a time:

```text
r_postAA None
vr_renderScale 0.77
vr_dlss 1
```

You can also switch DLSS on or off in the launcher, under **VR Settings > Basics > Performance**.

Restart the game, then enter a mission. `vr_dlss_status` should show
`built=1 enabled=1` and `reason=ok`.

- `vr_renderScale 0.67` is lighter on the graphics card, and `1` gives the best image.
- Never change `r_postAA` during a mission: it can crash the game.
- `vr_sharpening 0.5` makes the picture crisper. `0` turns sharpening off, `1` is the strongest.
- `vr_dlss 0` turns DLSS off.

## Limits

- GeForce RTX only, with the OpenXR backend. If DLSS cannot start, the mod carries
  on without it and `vr_dlss_status` gives the reason.
- DLSS follows your head movement, not the movement of hands, weapons or
  characters, so they can leave slight trails.
- Tested on one PC: RTX 2060, Quest 3S over Link, first mission.

NVIDIA, DLSS and GeForce RTX are trademarks of NVIDIA Corporation. This project is
not affiliated with or endorsed by NVIDIA.
