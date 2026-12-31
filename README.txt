LeftHandedArcheryVR 1.0.0
========================

Left-handed archery without changing the way you play the rest of Skyrim VR.
The bow is held in the physical right hand and the arrow is drawn and
released with the left. When you select a different weapon or spell, the
normal right-handed mode returns. The left stick remains movement and the
right stick remains camera/turning. The plugin compensates the supported
face buttons, stick clicks, grip actions, and in-game interaction prompts.

Requirements
------------
Skyrim VR 1.4.15 and SKSE VR 2.0.12. Motion controllers using Skyrim's
Oculus input profile. The game must normally be configured right-handed.
This is a native Windows x64 SKSE plugin, tested through Proton on Linux.
Engine Fixes VR is not a hard dependency: the native allocator check
recognizes the vanilla allocator and the verified Engine Fixes VR pair.
Other allocator modifications are not verified.

Installation
------------
1. Back up your saves and existing settings. Close the game.
2. Install the mod archive through MO2 (or place SKSE/Plugins beneath Data).
3. Keep Skyrim VR in right-handed mode. Launch through SKSE VR.
4. In Simple Realistic Archery VR, if installed, select left-handed
   archery in its MCM for fetching arrows with the left hand. SRA is
   optional; this archive does not replace its files or its patches.
5. Keep the supplied INI defaults initially. No console command is
   required for normal use.

Compatibility
-------------
TESTED: Meta Quest 3, Linux/Proton (CachyOS), FUS:
  - SteamVR + Steam Link
  - WiVRn (Linux), confirmed by the maintainer on 1.0.0.
Tested in development with VRIK, HIGGS, PLANCK, SkyUI VR, Simple
Realistic Archery VR, conjured bows, and Spell Wheel VR 1.5.5plus3.
The Spell Wheel correction only activates when its recognized binary is
detected; other versions are not verified. Other mod configurations,
custom bindings, Windows (including Virtual Desktop) and other
controller/runtime combinations have not been independently validated.
The precise OpenVR translation layer used in the WiVRn test is not recorded.

The guard reads Skyrim's effective controller family, not the physical
headset name. The Oculus family is permitted only if the requested input
hooks were installed. Other or unknown profiles do not start automatic
switching. A headset presenting an Oculus-compatible profile may pass
the guard, but that does not prove compatibility. Valve Index, Vive,
Windows Mixed Reality, Pico, and other headsets are not certified.
Hardware swaps during play are not recommended. If an incompatible
profile is detected after the plugin has adopted a left-handed mode, the
plugin may attempt guarded restoration to right mode; unreadable VR
state blocks new native commands until readable again. These recovery
branches were unit-tested but not tested with other physical headsets.

Configuration
-------------
Data/SKSE/Plugins/LeftHandedArcheryVR.ini:
AutoSwitch=1 enables automatic handedness transitions. 0 disables them.
BaselineHandedness=Right is the supported baseline; Left is native
pass-through, not a reverse-archery feature.
SwitchDelayMs=25 and PollIntervalMs=10 are the validated default values.
These are scheduling parameters, not guaranteed end-to-end latency.
25/10 measured ~35 ms after initial equipment observation in testing.
50/25 is a previously validated slower configuration.
InteractionHand=Right retains right-hand targeting; Dynamic allows
native targeting. Leave other options at defaults unless troubleshooting.
FixSpellWheelVR=0 disables just the optional Spell Wheel correction.
See INI comments for advanced options. Restart Skyrim after editing.

Troubleshooting / removal
-------------------------
Check Documents/My Games/Skyrim VR/SKSE/LeftHandedArcheryVR.log.
On Proton this is within the game's Wine/Proton prefix. Look for the
version, CONTROLLER profile=Oculus ... supported=1 ... automatic=1,
Controlled switch verified, and any ERROR entries.
If a controller is not recognized or required hooks are unavailable, do
not bypass the guard. Report headset, runtime, controller type, game
version, mod list and relevant log lines (redact personal file paths).
If the game remains in left-handed mode, restore native right-handed
mode in Skyrim's VR settings. For removal, equip a non-bow weapon, wait
until the native right-handed mode returns, exit normally, then disable
the mod. If necessary, restore native right-handed mode manually after
disabling. Back up saves before changing mod lists.

Release status
--------------
1.0.0 is built from the tested 0.4.8 source; the only C-code changes are
the plugin version and startup version string. INI values are unchanged.
The 0.4.8 validation log contained 12 successful transitions, 33-40 ms
from observation to verification, averaging 35 ms, and no ERROR matches.
The re-versioned 1.0.0 DLL has been cross-compiled, unit-tested and
confirmed working in-game by the maintainer, including with WiVRn.
