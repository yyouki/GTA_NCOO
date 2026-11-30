# GTA NPC Climb Over Obstacles (NCOO)

A port of the PC mod that lets NPCs climb over obstacles.

## Android architectures

The NDK build produces both ARM ABIs:

| ABI | Library | Architecture |
|---|---|---|
| `armeabi-v7a` | `libNCOO.so` | 32-bit ARM |
| `arm64-v8a` | `libNCOO64.so` | 64-bit ARM |

Install the library that matches the ABI of the running GTA: San Andreas process. These are native AML mod libraries, not APKs.

GitHub Actions verifies the ELF machine type for both outputs and uploads them in the `gta-ncoo-android-libs` artifact.

## Build requirements

The workflow downloads the AndroidModLoader mod template and retrieves the GTA:SA structure headers from the private `RusJJ/GTASAAndroid_Structs` repository. To build from this fork, configure a repository Actions secret named `SSH` containing an SSH private key that has read access to that private repository. Do not commit the key to the repository.

The minimum Android API level is 21, which is required for the 64-bit Android target.

## 64-bit source path

The source already selects `GTASA_STRUCTS_210.h` when compiled for AML64 and uses the AArch64-mangled `CTask::operator new` symbol. The 64-bit build therefore targets the GTA:SA 2.10 structure layout. Successful compilation does not guarantee compatibility with every game version; verify it in the actual 64-bit game process with a matching 64-bit AML installation.

Original PC mod author: Cowboy69.
