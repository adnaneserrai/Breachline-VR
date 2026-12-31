# Breachline client overlay

This bundle requires a legally owned Windows installation of Call of Duty:
Modern Warfare 2 Campaign Remastered, a supported VR runtime with tracked controllers, and the
base H2-Mod data required by your installation. The game is not included.
Run `setup.bat` once to download the base mod data. `NOTICE` names its source.

1. Close the game before installing or updating.
2. Extract the bundle into the game directory, preserving its folder layout.
3. Run setup.bat once. It downloads the base files that are not included here.
4. Run breachline.exe. Then complete the launcher's first-use setup. A Debug bundle
   instead contains breachline-debug.exe.
5. Connect the headset and wake both controllers before entering the campaign.
   Steam Link requires SteamVR; Virtual Desktop can use VDXR or SteamVR according
   to its selected OpenXR runtime.

Keep openxr_loader.dll, the application manifest, steamvr/, vr_input/ and h2-mod/ resources beside
the executable. When a newer version is out, the launcher shows an **Update** button.
One click installs it and restarts the launcher. You can also extract a ZIP from
[this project's releases](https://github.com/adnaneserrai/Breachline-VR/releases) over the old files.
To look for a new version, the launcher reads the public list of releases on GitHub
each time it starts. As with any web page, GitHub sees your IP address. Nothing else is sent.

See the [project documentation](https://github.com/adnaneserrai/Breachline-VR/tree/main/docs)
for controls, settings, supported behavior and remaining compatibility work.
Report reproducible problems in the
[project issue tracker](https://github.com/adnaneserrai/Breachline-VR/issues).

The source and pinned dependencies are available from the
[source repository](https://github.com/adnaneserrai/Breachline-VR).
Preserve LICENSE, NOTICE, THIRD_PARTY_NOTICES.md and licenses/ when redistributing.

## Runtime selection

OpenXR is the default. The application-local loader is included; the vendor
runtime is installed separately. The client keeps the user's API choice:
OpenXR uses an OpenXR runtime such as VDXR or SteamVR, while OpenVR always uses
SteamVR and does not restrict the headset's connection method. Runtime/device
combinations still require separate in-game acceptance.

Within OpenXR, an explicit `XR_RUNTIME_JSON` takes priority. Otherwise, a
connected Steam Link headset can select the installed SteamVR/OpenXR runtime
for this initialization, even if the system default still points at VDXR.
Detection requires the actual `vrlink` driver and a connected HMD. The optional
remote client ID is reported for diagnosis, but does not gate connection detection.
Merely running SteamVR or the VD Streamer is insufficient.
VD and other ambiguous connections retain the configured runtime; VD is not
forced into VDXR when the user selected SteamVR. The system registration is
never changed. Connect before starting the game, or use `vr_reinit` after
connecting to repeat selection. There is no mid-frame runtime switch.

Run breachline.exe normally for the launcher; a Debug bundle contains
breachline-debug.exe. Select **VR Settings > Basics > VR backend**. OpenXR is
recommended and OpenVR is the manual backup. The selection saves immediately
and applies when you click Singleplayer in that same launcher session. No
launcher restart is needed, and changing the selection does not switch an
already running game.

Direct `-singleplayer` starts use the saved launcher choice. An explicit
`H2V_VR_BACKEND` is still available as a temporary diagnostic override for
that direct path, from a Command Prompt in the game directory:

~~~bat
set H2V_VR_BACKEND=openvr
breachline.exe -singleplayer
~~~

Use `openxr` to force OpenXR or clear the variable to return to the saved
preference. New profiles default to OpenXR; `steamvr` is an alias for the
OpenVR diagnostic override. The launcher selection takes precedence when
entering through the launcher UI. `vr_status` reports the actual backend and
errors, along with the selected manifest, override source and connection evidence.
No automatic API-backend switch hides a startup or frame failure.

`XR_RUNTIME_JSON` optionally overrides the runtime within OpenXR; it does not
select OpenVR. The current native bridge explicitly rejects independent eye
rotations. See [runtime contracts and acceptance](https://github.com/adnaneserrai/Breachline-VR/blob/main/docs/vr-runtime-rendering.md#openxr-frame-and-lifecycle-contracts).
