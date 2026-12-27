# Launcher settings

Every setting of the launcher's VR page, in the order the launcher shows them.
The name in the last column is the console variable, for use in `config.cfg`.

This page is written by `tools/build_settings_guide.py` from the launcher's own
texts. Run the tool again after changing a setting.

## Basics

### VR backend

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| VR backend | Choice | OpenXR is recommended; OpenVR is a backup. Saved immediately and used when you enter the game; no launcher restart needed. | `vr_runtimeBackend` |

### Turning

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Turn style | Choice |  | `vr_turnMode` |
| Turn speed | Number |  | `vr_turnSpeed` |
| Snap angle | Number |  | `vr_snapAngle` |

### Handedness

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Default weapon hand | Choice | Choose the hand for weapons equipped on spawn or by scripts. You can still switch hands freely. Asymmetric weapons keep their grip rules; the left hand may only support them. | `vr_handedness` |

### Body posture

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Equipment positioning | Choice | Body estimation reduces chest and holster movement during small head turns and leans. Follow head moves equipment immediately with headset position and horizontal heading. Both keep equipment upright when looking up, down or tilting your head. | `vr_bodyPoseMode` |
