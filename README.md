# Left-Handed Archery VR

An SKSE VR plugin that enables left-handed archery in Skyrim VR while preserving the player's normal right-handed gameplay controls.

## Overview

Skyrim VR's native handedness setting affects the entire game rather than individual weapon types. Left-Handed Archery VR allows players to hold a bow in their physical right hand and draw and release arrows with their physical left hand, without permanently changing their movement, camera, interaction and combat controls.

## Features

- Automatic handedness switching based on the equipped weapon.
- Support for standard and conjured bows.
- Left thumbstick movement and right thumbstick turning.
- Face button, grip, sprint, stick-click and menu input compensation.
- Right-hand interaction targeting, HUD placement and matching button prompts.
- Handedness reconciliation after saving, loading, restarting and death.
- Optional compatibility with the verified Spell Wheel VR build.
- Controller-profile detection and safeguards for unsupported profiles.
- Configurable transition timing.

## How it works

Rather than replacing Skyrim VR's archery system, this plugin uses the game's native left-handed mode when a bow is equipped. Input and interaction compensation layers preserve the intended physical controller behavior. When switching away from a bow, the plugin restores the normal right-handed baseline.

Native transitions run through the SKSE UI task queue with equipment stability checks, runtime validation and post-transition verification.

**You may briefly see the bow appear in your left hand before moving to your right hand. This is expected.** Skyrim initially equips the weapon according to its current native handedness, then the plugin performs the optimized transition. No console command or manual switching is required during normal gameplay.

## Performance

The validated default settings are:

```ini
SwitchDelayMs=25
PollIntervalMs=10
```

In the final development validation log (v0.4.8), all 12 recorded transitions were verified. The elapsed time between initial equipment observation and verification averaged 35 ms (33–40 ms), with no errors reported in the supplied log.

Actual end-to-end latency also depends on equipment detection, game scheduling and frame timing. The v1.0.0 release retains the same transition logic and settings.

## Requirements

- Skyrim VR 1.4.15.
- SKSE VR 2.0.12.
- Motion controllers using Skyrim's recognized Oculus input profile.

Simple Realistic Archery VR, Spell Wheel VR and Engine Fixes VR are optional. The tested native allocator paths include the vanilla allocator and the recognized Engine Fixes VR pair.

## Compatibility

### Validated platforms

| Headset | Platform | Runtime / streaming | Status |
| --- | --- | --- | --- |
| Meta Quest 3 | Linux / Proton (CachyOS) | SteamVR + Steam Link | Tested |
| Meta Quest 3 | Linux / Proton (CachyOS) | WiVRn | Tested |
| Meta Quest 3 | Windows | SteamVR + Steam Link | Not tested |
| Meta Quest 3 | Windows | Virtual Desktop | Not tested |
| Other headsets and controllers | Any | Any | Not verified |

The precise OpenVR translation layer used during the WiVRn test has not been recorded.

The plugin checks Skyrim VR's effective controller family rather than the physical headset model. Automatic switching is permitted only for the recognized Oculus input profile when required enabled input hooks are available. Unsupported or unknown profiles cannot initiate automatic handedness switching.

A headset presenting an Oculus-compatible profile may pass the guard, but that does not guarantee full compatibility. Other headsets, custom bindings and runtimes require independent testing. Feedback is welcome.

### Mod compatibility

Development and gameplay testing were performed using the FUS modlist with mods including:

- VRIK Player Avatar
- HIGGS
- PLANCK
- SkyUI VR
- Simple Realistic Archery VR
- Simple Realistic Archery VR Attribute Cost Reload Fix
- Spell Wheel VR
- Swap Drop and Hold

The optional Spell Wheel VR correction specifically targets the verified 1.5.5plus3 build; other versions are not validated. The mod does not redistribute or replace the files of any of these mods.

## Installation

1. Back up your saves and settings, then close Skyrim VR.
2. Download the compiled mod archive from the [Releases page](https://github.com/Urzawrym/LeftHandedArcheryVR/releases).
3. Install it with your preferred mod manager, such as Mod Organizer 2.
4. Keep Skyrim VR configured in right-handed mode.
5. Launch Skyrim VR through SKSE VR.
6. If Simple Realistic Archery VR is installed, set its handedness option to Left in the MCM for left-handed arrow retrieval.

The installed files should be located at:

```text
Data/
└── SKSE/
    └── Plugins/
        ├── LeftHandedArcheryVR.dll
        └── LeftHandedArcheryVR.ini
```

The supplied INI is already configured for the tested setup.

## Configuration

Edit `Data/SKSE/Plugins/LeftHandedArcheryVR.ini` with Skyrim closed.

- `AutoSwitch=1`: enable automatic transitions.
- `BaselineHandedness=Right`: supported right-handed gameplay baseline.
- `SwitchDelayMs=25` and `PollIntervalMs=10`: validated default timing.
- `InteractionHand=Right`: retain right-hand interaction targeting.
- `FixSpellWheelVR=1`: enable the optional verified Spell Wheel correction.

See the INI comments and [installation documentation](README.txt) for other options. The earlier 50/25 ms timing pair is also validated.

## Building from source

The project is written in C and cross-compiled for Windows x86-64.

On Linux, the build requires Python 3, Zig via `ziglang==0.17.1`, a native C compiler and Bash:

```bash
python -m pip install ziglang==0.17.1
bash Source/LeftHandedArcheryVR/build.sh
```

The DLL is written to `SKSE/Plugins/LeftHandedArcheryVR.dll`.

The project includes 11 unit-test executables covering transition policy, timing, activation, hand IDs, targeting, HUD stubs, load refresh, menu inputs, Spell Wheel and controller-profile protection. These tests do not run Skyrim VR or establish compatibility with untested hardware.

See [BUILD.md](BUILD.md) for details and [CHANGELOG.md](CHANGELOG.md) for release history.

## Troubleshooting and issue reporting

Please include your plugin version, headset and controllers, operating system, VR runtime, mod list, reproduction steps and relevant log excerpts.

Log location:

```text
Documents/My Games/Skyrim VR/SKSE/LeftHandedArcheryVR.log
```

On Linux, this directory is inside the game's Proton prefix. Redact personal paths before sharing logs. Do not bypass the controller guard when an unsupported profile is reported.

Before disabling or uninstalling the plugin, equip a non-bow weapon and allow native right-handed mode to return, then close the game. If necessary, restore right-handed mode manually in the Skyrim VR settings.

## Credits and license

Created by **Urzawrym**, with AI-assisted implementation and extensive in-game validation.

Thanks to the developers of SKSE VR, CommonLibVR, Engine Fixes VR, FUS, Simple Realistic Archery VR, VRIK, HIGGS, PLANCK and Spell Wheel VR. See [CREDITS.md](CREDITS.md) and [ThirdPartyNotices](ThirdPartyNotices/) for acknowledgements.

The project's original source is licensed under the [MIT License](LICENSE). This independent modification is not affiliated with Bethesda or the referenced third-party mods. No Skyrim game files, third-party mod binaries or SKSE binaries are distributed here.
