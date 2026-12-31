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

### Movement

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Physical crouch | On or off | Crouch and stand in-game by lowering and raising your body. Off by default. | `vr_physicalCrouch` |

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

### Performance

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| VR render scale | Number | Scales VR eye rendering resolution from 50% to 120% (default: 100%). Lower to 80%–90% to improve frame rate in heavy outdoor levels. Applies on game restart or with vr_reinit. | `vr_renderScale` |
| NVIDIA DLSS | On or off | For GeForce RTX cards, once DLSS is installed. Works best with VR render scale at 77%. Applies the next time you start the game. | `vr_dlss` |
| Lighter DLSS | On or off | Uses a faster DLSS model. It saves the most on RTX 20 and 30 cards; the picture is a little less clean in motion. Applies the next time you start the game. | `vr_dlssFast` |
| AMD FSR | On or off | For other recent cards, once FSR is installed. Works best with VR render scale at 77%. DLSS is used instead when both are on. Applies the next time you start the game. | `vr_fsr3` |
| FidelityFX CAS sharpening | Number | Applies AMD FidelityFX CAS spatial sharpening to recover detail (0% to 100%, default: 0%). Applies immediately. | `vr_sharpening` |
| OpenXR hidden area mesh | On or off | Masks invisible OpenXR lens corners in depth so edge pixels are skipped during rendering. Improves GPU performance; on by default. | `vr_hiddenAreaMesh` |
| Skip the depth pass | On or off | Skips a preparation step that costs more than it saves in VR. Raises the frame rate; on by default. Turn it off if scenery flickers. | `vr_skipDepthPass` |
| Lighter edges of the view | Choice | Draws the edges of the view with less detail, where the lenses are blurry. Raises the frame rate on GeForce GTX 16 and RTX cards; other cards are not affected. Off by default. | `vr_foveation` |
| Scope PIP rendering | Choice | Controls whether magnified scopes render an extra 3D scene pass. Choosing Thermal only uses a lightweight same-eye zoom on regular scopes while keeping native thermal optics active, saving major CPU/GPU cost when aiming. | `vr_scopeRenderMode` |

## Calibration

### World scale

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| World size | Number | 100% is the default size. Higher values make the world look larger; lower values make it look smaller. Also affects tracked movement and interaction reach. Applies on the next game launch. | `vr_worldScale` |

### Hands and weapon size

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Hands and weapon size | Number | Sizes first-person hands, weapons, grips and reload parts together. 100% is the original size, 80% is 0.8x and 20% is 0.2x. Tracked wrist positions stay fixed. Applies on the next game launch. | `vr_firstPersonScale` |

### Controller compatibility

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Controller pose pipeline | Choice | Standard uses OpenXR grip and aim coordinates. Legacy restores the previous implementation. Each keeps separate hand calibration. Changing the pipeline takes effect on the next game launch. | `vr_controllerPoseMode` |

### Controller alignment

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Inward | Number |  | `vr_standardHandOffsetInward` |
| Inward | Number |  | `vr_handOffsetInward` |
| Backward | Number |  | `vr_standardHandOffsetBack` |
| Backward | Number |  | `vr_handOffsetBack` |
| Upward | Number |  | `vr_standardHandOffsetUp` |
| Upward | Number |  | `vr_handOffsetUp` |
| Adjust hands separately | On or off | Set angles for each physical controller. First use copies the shared angles; switching modes keeps your saved hand settings. | `vr_standardHandAnglesIndependent` |
| Adjust hands separately | On or off | Set angles for each physical controller. First use copies the shared angles; switching modes keeps your saved hand settings. | `vr_handAnglesIndependent` |
| Pitch | Number |  | `vr_standardHandAnglePitch` |
| Pitch | Number |  | `vr_handAnglePitch` |
| Yaw | Number |  | `vr_standardHandAngleYaw` |
| Yaw | Number |  | `vr_handAngleYaw` |
| Roll | Number |  | `vr_standardHandAngleRoll` |
| Roll | Number |  | `vr_handAngleRoll` |
| Pitch | Number |  | `vr_standardLeftHandAnglePitch` |
| Pitch | Number |  | `vr_leftHandAnglePitch` |
| Yaw | Number |  | `vr_standardLeftHandAngleYaw` |
| Yaw | Number |  | `vr_leftHandAngleYaw` |
| Roll | Number |  | `vr_standardLeftHandAngleRoll` |
| Roll | Number |  | `vr_leftHandAngleRoll` |
| Pitch | Number |  | `vr_standardRightHandAnglePitch` |
| Pitch | Number |  | `vr_rightHandAnglePitch` |
| Yaw | Number |  | `vr_standardRightHandAngleYaw` |
| Yaw | Number |  | `vr_rightHandAngleYaw` |
| Roll | Number |  | `vr_standardRightHandAngleRoll` |
| Roll | Number |  | `vr_rightHandAngleRoll` |

## Gameplay

### Aiming

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Near-eye sight attraction | On or off | Move compatible sights smoothly toward your eye when aiming with both hands. Turn off to keep the tracked weapon position. Automatic ADS and scope zoom remain available. On by default. | `vr_adsComfort` |
| Allow sprint while aiming | On or off | Keep aiming down sights when starting or continuing a sprint. Stamina, stance and mission restrictions still apply. On by default. | `vr_adsSprint` |
| Aim assist strength | Number |  | `vr_aimAssistStrength` |

### Enemy close combat

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Enemy melee damage multiplier | Number | 0.1–2.0× · Default 0.5×. Includes dog bites. 1× restores original damage. | `vr_enemyMeleeDamageScale` |
| Prevent dog knockdowns | On or off | On by default. Dogs still bite, but do not pin the player down. | `vr_disableDogPounce` |

### Throwables

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Throw speed multiplier | Number |  | `vr_grenadeThrowSpeedScale` |

### Challenge

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Single-hand penalty | Choice | Control the extra recoil when firing one-handed. | `vr_recoilPenalty` |
| Discard ammo penalty | On or off | Lose all remaining rounds in discarded magazines. Release held magazines at your waist to recover their rounds. Off by default. | `vr_discardAmmoPenalty` |

### Climbing

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Physical ladder climbing | On or off | Grip a rung and pull to climb. Release both hands to let go. Turn off to use native ladder controls. On by default. | `vr_physicalLadders` |

### Weapon interaction

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Weapon grip mode | Choice | Hold: release Grip to let go. Toggle: press Grip to pick up or support a gun, then press again to let go. Other equipment and mechanical parts still require holding. | `vr_weaponGripMode` |
| Keep support grip attached | On or off | Keep an acquired support hand attached even when the controller moves away. Hold mode: release Grip to let go. Toggle mode: press Grip again. Turn off to restore spatial release. Reload parts keep their own controls. | `vr_supportGripLock` |
| Return released weapons to your body | On or off | A weapon you let go of away from your body goes back to a free slot instead of falling: the back for large guns, the waist for small ones. It still falls if no slot is free. Turn off to drop weapons. | `vr_returnReleasedWeapon` |
| Waist quick reload | On or off | Hold an empty, compatible weapon at your waist for 1 second to reload from reserves. Chamber manually. | `vr_quickReload` |
| Chambering guide | On or off | Highlight chambering controls in opaque yellow when a loaded weapon needs chambering. Off by default. | `vr_chamberingGuide` |
| Smart ammo selection | On or off | At your waist, prioritize a missing primary magazine or an empty primary feed; otherwise choose a grenade for an empty, sufficiently open M203 or empty GP-25, or a shell when the underbarrel shotgun tube has room. Hold Grip for the other ammo type. On by default. | `vr_smartAmmoSelection` |
| Shoulder holster spacing | Number | Horizontal distance from center to each left/right shoulder holster (0.10 to 0.40 m, default: 0.20 m). Allows stowing one two-handed weapon on each shoulder. | `vr_holsterBackWidth` |

## Personalization

### Melee weapon

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Chest melee weapon | Choice | Default allows the game's Green Beret cheat to replace the weapon. The baton has longer reach but deals less damage. | `vr_meleeWeapon` |

### Tracers

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Tracer style | Choice | Native does not add tracers to every round. All other styles trigger tracers on every shot. | `vr_tracerStyle` |

## Cheats

### Player attributes

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Invincibility mode | Choice | Demigod lets you take damage but prevents normal death. God mode prevents normal damage. Neither prevents scripted deaths. | `vr_cheatHealth` |
| Invisibility mode | Choice | Enemies ignore you as a target. Uses native notarget behavior; your character remains visible and scripted events can still occur. | `vr_cheatNotarget` |

### Weapon handling

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Infinite ammo mode | Choice | Infinite reserves keeps reserve ammo at 500; reloading and chambering still apply. Infinite ammo keeps loaded weapons ready after firing. Empty weapons still need to be loaded first. | `vr_cheatAmmo` |
| No recoil | On or off | Disable muzzle recoil when firing. | `vr_recoil` |

### Fun features

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| EXO Punch | On or off | Boost your physical melee damage and launch enemies on lethal hits. Bullets and explosions are unaffected. Requires ragdolls in Advanced Graphics. | `vr_exoPunch` |
| High-explosive ammo | On or off | Adds a small explosion to ordinary bullet impacts. Shotguns, M200, WA2000 and Barrett fire underbarrel grenades instead, using the original ammunition and reload mechanics. | `vr_heiRound` |

## Other

### Weapon feedback

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Hit / kill audio | Choice | Choose hit and kill sounds. MW2019 is the default. Combat audio and music briefly lower during feedback; dialogue is preserved. | `vr_killfeedStyle` |

### Subtitles

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Subtitles | On or off | Show dialogue subtitles. Changes apply the next time you start the game. | `vr_subtitles` |

### Gesture help

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Gesture help | On or off | Shows a short instruction in the headset when a gesture is needed, such as climbing with ice picks or reloading. | `vr_helpHints` |

### Live stream preview mode

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Live stream preview mode | On or off | Show the capture angle in both eyes with a white frame, dimmed surroundings and a hint below. The left eye approximates the right-eye capture. These guides stay outside the desktop capture. | `vr_recordingMode` |
| Preview exterior dimming (%) | Number | 0 keeps exterior brightness; 100 makes it fully black. Default: 65. Applies while live stream preview is enabled. | `vr_recordingDim` |

### Hide all HUD

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Hide all HUD | On or off | Hide game HUD and 3D HUD. Menus remain visible. | `vr_hideHud` |

## Debug

### Diagnostic probes

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Detailed view diagnostics | On or off |  | `vr_debugViewProbes` |
| Automatic diagnostic reports | On or off |  | `vr_debugAutoSnapshots` |
| CPU performance capture | On or off |  | `vr_debugPerfCapture` |
| CPU wait timing | On or off | Measure key lock waits, lock hold times and VR/desktop frame waits. Included in vr_status and diagnostic packages. Applies on the next game start. | `vr_debugWaitTiming` |
| Audio output diagnostics | On or off | Record the game output device, volume and mute state to investigate missing audio. Requires a game restart. | `vr_debugAudioOutput` |
| Sun-shadow capture | On or off | Include sun-shadow evidence when collecting diagnostics with Ctrl+Shift+F8. Collection takes about 29 seconds. Applies on the next game start. | `vr_debugSunShadowCapture` |
| Scene surface diagnostics | On or off |  | `vr_debugSceneModels` |

### Input and weapon events

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Menu input recording | On or off | Record 30-second menu input windows at startup and after tracking recovery; save CSV reports automatically. | `vr_debugMenuInput` |
| Weapon event recording | On or off | Record native ammunition, reload and equipment transitions for status and diagnostic reports. | `vr_debugWeaponEvents` |
| Vehicle steering recording | On or off | Keep recent snowmobile steering samples. Export with vr_vehicle_steering_trace. | `vr_debugVehicle` |

### Interaction geometry

| Setting | Type | What it does | Variable |
| --- | --- | --- | --- |
| Magazine well geometry | On or off | Show magazine insertion bounds and the simulation decision in both eyes. | `vr_reloadWellDebug` |
| Handle slap geometry | On or off | Show hand contacts, the motion cone and the latest handle slap decision. | `vr_hkSlapDebug` |
| Bolt and handle geometry | On or off | Show the handle path, ejection threshold, rear stop and hand eligibility. | `vr_boltDebug` |
| Feed cover geometry | On or off | Show cover contact and rearm regions with the authoritative push decision. | `vr_coverPushDebug` |
