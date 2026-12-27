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

### Stabilization

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Desktop preview eye | Choice | Choose the left or right eye for the desktop preview. The default is the right eye. The headset view is unchanged. | `vr_desktopEye` |
| Desktop spectator stabilization | On or off | Smooth turning, pitching and rolling in the desktop view. Reserves 15% of the tangent extent for stabilization. | `vr_desktopStabilization` |
| Desktop spectator stabilization strength | Number |  | `vr_desktopStabilizationStrength` |
| Headset micro-jitter filter | On or off | Light position and rotation filtering. May add tracking lag or discomfort; reduce strength or switch off if uncomfortable. | `vr_headStabilization` |
| Headset micro-jitter filter strength | Number |  | `vr_headStabilizationStrength` |
| Hand stabilization | On or off | Smooth hands, held weapons, aiming and interactions together. Fast movements reduce filtering. | `vr_handStabilization` |
| Hand stabilization strength | Number |  | `vr_handStabilizationStrength` |

### Visual comfort

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Disable UI blur | On or off | Disable fullscreen UI, menu and HUD background blur. Depth of field and motion blur have separate switches. | `vr_disableBlur` |
| Depth of field | On or off | Blur near and distant objects outside the focus area. Turn off for a clearer view. Changes apply the next time you start the game. | `r_dof_limit` |
| Motion blur | On or off | Add blur to movement. Turn off to reduce visual distraction while moving. Changes apply the next time you start the game. | `r_mbLimit` |
| Disable lens flares | On or off | Reduce bright lens effects in VR. These effects can be particularly distracting in Takedown and The Hornet's Nest. | `vr_disableLensFlare` |
| Movement camera bob | On or off | Walking, running, crouching and crawling motion, including empty hands and knife. | `vr_cameraBob` |
