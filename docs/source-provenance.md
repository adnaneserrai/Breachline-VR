# Source and asset provenance

This repository omits `data/zone/`, `data/zonetool/` and the voice-over files
under `data/cdata/`, because they contain or derive from game assets. Players get
them by running `setup.bat`. The notes below on those paths describe the
upstream project.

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

## Fonts

These five font files contain SIL Open Font License 1.1 declarations in their
SFNT name metadata. They remain under OFL, not the project's GPL.

| File under data/zonetool/ | Embedded family | Evidence / remaining work |
| --- | --- | --- |
| ara_h2_mod_font_default_bold/defaultBold.ttf | IBM Plex Sans Arabic SemiBold | Embedded copyright: 2019 IBM Corp.; retain the Plex notice and OFL. |
| fonts/bank.ttf | H*-Mod Mix Gothic | Recover component font copyrights/source inventory before redistribution. |
| fonts/default.otf | H*-Mod Mix Med | Recover component font copyrights/source inventory before redistribution. |
| fonts/mix.ttf | H*-Mod Mix Med | Recover component font copyrights/source inventory before redistribution. |
| fonts/defaultBold.otf | H*-Mod Mix Open | Recover component font copyrights/source inventory before redistribution. |

The official Plex notice and full OFL text are in licenses/IBM-Plex-OFL.txt.
Preserve embedded notices. A license identifier alone does not recover missing
copyright attribution for a merged font.

The launcher embeds no font. It uses the fonts installed with Windows.

## Other inherited assets and tools

- assets/icon/, assets/steamvr/, src/client/resources/icon.png and the launcher
  background were made for Breachline VR and are under the project license.
- data/zonetool/ contains source textures, font files and asset descriptions
  inherited from H2-Mod. Confirm the origins and redistribution rights of image
  resources before publishing them or compiled fastfiles. The code license is
  not blanket permission for original game artwork.
- data/cdata/ also contains six inherited voice-over FLAC files. Confirm their
  redistribution rights before publishing the source or a client overlay; the
  package helper currently collects `.flac` files from this directory.
- The pinned deps/shader-tool checkout has no standalone license file. Confirm
  its applicable permission before redistributing its code or linked
  implementation; a submodule URL does not supply missing permission.

  The runtime scripts adapt the prototype's damage/death feedback and ducking;
  its LUI settings and experimental recoil model are not included.
- `data/zone/h2_vr_melee.ff` is the requested curated melee resource zone. It
  combines operator-selected H1 multiplayer baton/karambit sources with H2
  common/ending knife sources and the H2 shader provider. The optional offline
  conversion/build workflow and runtime boundaries are documented in
  [melee customization](vr-melee-customization.md). Game artwork/recordings
  retain their original provenance; the code license does not relicense them.
- Proprietary game executables, game archives, local asset-export directories,
  captures and minidumps are excluded. Only the explicitly curated compiled
  VR sound/melee resource zones are client package inputs.

These are explicit review items, not a claim that every inherited asset has
already received complete legal clearance.
