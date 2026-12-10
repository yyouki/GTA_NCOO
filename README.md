# GTA NPC Climb Over Obstacles (NCOO)

A mobile port of the PC mod that lets NPCs climb over obstacles.

## Supported build targets

| ABI | Library | Android target |
|---|---|---|
| `armeabi-v7a` | `libNCOO.so` | 32-bit ARM |
| `arm64-v8a` | `libNCOO64.so` | 64-bit ARM |

The build keeps both ABIs. ARM64 is compiled against the public GTA:SA Android 2.10 declarations listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md); it no longer requires the private `RusJJ/GTASAAndroid_Structs` repository or an `SSH` secret.

## ABI and runtime safeguards

- The CI workflow pins the public GTA:SA 2.10 ABI reference to a specific commit.
- Compile-time assertions check the expected `CTaskComplexClimb` allocation layout for the selected ABI.
- Runtime symbol lookups are checked before the `CPed::ProcessControl` hook is installed.
- Missing game symbols prevent hook installation instead of leaving partially initialized function pointers.
- Task target access uses public accessors, including layout-neutral accessors added by `scripts/patch_abi_headers.py` to the pinned reference declarations. No task target is obtained by guessing a private field offset.
- NPC stuck-state checks and primary/secondary task priority follow the original mod's logic.

The intended runtime target is GTA:SA Android 2.10 with a matching 32-bit or 64-bit AndroidModLoader installation. Successful compilation and ELF verification do not by themselves prove in-game behavior; test the appropriate binary in the actual game process.

## Build

Open **Actions → AML Mod Compiler → Run workflow**. The artifact is named `gta-ncoo-android-libs` and contains both libraries plus the third-party GPL-3.0 license notice.

Original PC mod author: Cowboy69.
