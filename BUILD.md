# Build

The source is in `Source/LeftHandedArcheryVR`.

On Linux, use Python 3, Zig via `ziglang==0.17.1`, a host C compiler,
and Bash:

```bash
python -m pip install ziglang==0.17.1
bash Source/LeftHandedArcheryVR/build.sh
```

The build script cross-compiles the x86-64 Windows DLL to
`SKSE/Plugins/LeftHandedArcheryVR.dll` and runs 11 host unit-test
executables. Tests cover policy, timing, activation, hand IDs, targeting,
HUD stubs, load refresh, menu inputs, Spell Wheel and controller guard.
The unit tests do not run Skyrim VR or prove compatibility with other
hardware. Package only the DLL, INI and release documentation for MO2.
PDB/import library build artifacts are not distributed in the mod archive.

A license for this project's original source must be chosen by its
maintainer before public source distribution. Third-party reference
notices are retained separately.
