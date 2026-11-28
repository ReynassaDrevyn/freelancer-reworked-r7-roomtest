# Freelancer Reworked — r7 roomtest

Source snapshot of the isolated r7 roomtest playtest from 25–26 November 2026. It uses the roomtest staging source, which displays VER 0.09.003 x64. It includes the Walk Mode, Manhattan, Newark, Rhino, tournament and Liberty State Building code.

## Build on Windows

Install Visual Studio 2022 with **Desktop development with C++**, the v143 toolset, the Windows SDK, and Python 3 on PATH. The reference toolchain is MSVC 14.43.34808 and SDK 10.0.22621.0.

From an **x64 Native Tools Command Prompt for VS 2022**, at the checkout root:

```cmd
msbuild src\Freelancer.sln /t:Build /m:1 /p:Configuration=Release /p:Platform=x64 /p:FreelancerWalkMode=1
cl /nologo /std:c++17 /EHsc /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /Isrc\include /Fo:bin64\PlaytestRecorder.obj /Fe:bin64\PlaytestRecorder.exe tools\diagnostics\recorder.cpp dbghelp.lib psapi.lib user32.lib
```

The solution builds the x64 engine and copies the checked-in configuration templates to `bin64/`. The second command builds the diagnostic launcher the client expects at startup. Both commands work with source files and the toolchain alone.

## Use a local runtime

Start with a separate working copy of your matching local r7 roomtest playtest installation. Keep its `DATA/`, `DATA_EXTRA/` and `EXE/` structure. Apply the rebuilt `freelancer.exe`, `PlaytestRecorder.exe`, engine DLLs and their matching PDBs from `bin64/` to its `EXE/`. Keep the local install's configuration, campaign templates and resource-only DLLs. Merge the supplied `DATA_EXTRA/` source files at the same relative paths if you edit them. Launch `freelancer.exe` with `EXE/` as the working directory.

The local install supplies the eight resource-only DLLs (`resources.dll`, `serverresources.dll`, `InfoCards.dll`, `MiscText.dll`, `MiscTextInfo2.dll`, `NameResources.dll`, `EquipResources.dll` and `OfferBribeResources.dll`), game data, art, and campaign and initial-world templates. Use the matching roomtest donor for the authored room scenes, models, collision files, and resource DLL containing the room and menu strings.

The export writes diagnostics to `%LOCALAPPDATA%\FreelancerReworked\sessions`, with the system temp directory as a fallback. It retains the original numeric version metadata and omits the stock executable icon.

## Attribution

This project builds on [Freelancer Decomp](https://github.com/FreelancerDecomp/Freelancer-Decomp). Its source license is preserved in [LICENSE](LICENSE). Vendored components keep their own license and copyright files alongside the source, including Lua, zlib, Qhull, FreeType, Dear ImGui and RmlUi. This export preserves the existing license notices and leaves the licensing of Reworked-specific contributions to their authors.

Keep game files and runtime assets in your local installation. The checkout is suitable for a private source repository.

