# Source and asset provenance

This repository and its releases leave out `data/zone/`, `data/zonetool/` and the
voice-over files under `data/cdata/`, because they contain or derive from game
assets. Players get them from the upstream H2-Mod based release by running
`setup.bat`.

## Code

Breachline VR includes code derived from H2-Mod, with VR rendering, input and
gameplay adaptations. `NOTICE` lists the copyright notices. The parent project's GPLv3 license
and existing source notices are retained. See THIRD_PARTY_NOTICES.md for the
applicable project and dependency notices.
A new Git root does not change ownership or third-party license terms.

The .gitmodules file and Git tree pin dependency sources. Dependencies retain
their own histories and notices. Bundled OpenVR source and the application-local OpenXR loader are recorded in
THIRD_PARTY_NOTICES.md. The bundled Premake executable identifies itself as
5.0.0-beta2; its upstream license is retained under licenses/.

## Fonts and other assets

- The launcher embeds no font. It uses the fonts installed with Windows.
- `licenses/IBM-Plex-OFL.txt` covers the IBM Plex font inside the base files that
  `setup.bat` downloads.
- `assets/icon/`, `assets/steamvr/`, `src/client/resources/icon.png` and the
  launcher background were made for Breachline VR and are under the project
  license.
- `src/client/resources/gesture_models.bin` is written by
  `tools/build_gesture_models.py`. The controllers and the hand come from
  `@webxr-input-profiles/assets` (see THIRD_PARTY_NOTICES.md). The mannequin and
  the objects are made by the script; no game model is used.
- Game executables, game archives, asset exports, captures and minidumps are
  never part of the source or a release.
