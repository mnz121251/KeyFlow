# KeyFlow — Windows Build Guide (Windows 10 64-bit)

This guide is for the user's Windows 10 PC. Nothing in it can run on
the Linux VM where the code was written — that is the environment
limit recorded in `PROJECT_STATUS.md`.

Version: **1.1.0** (Milestone 7 — voice typing). New since 1.0.0:
voice typing (`src/tsf/VoiceTyping.h/.cpp` portable pipeline,
`src/tsf/VoiceTypingWin.h/.cpp` Windows SAPI backend,
`src/common/voice/voice_typing.py` Python twin,
`src/app/VoiceService.cs` + the 15th settings page), with the
voice shortcut (Ctrl+Shift+D, push-to-talk), the sensitive-field
dictation guard, spoken punctuation, and the cloud backend
prepared but not sending. The SAPI backend cross-compiles under
mingw-w64 — see `build/CROSS_COMPILE.md` (bugs #12–#15, all fixed).
**No live microphone has ever been run against it** — Test 6 in
`tests/acceptance-checklist.md` is the first real dictation test.

## Step 0 — What you need on the Windows PC

| Tool | Version | Where to get it |
|---|---|---|
| Windows 10 | 64-bit, 19041 or later (22H2 recommended) | already installed |
| Visual Studio 2022 | Community (free), workload **Desktop development with C++** | visualstudio.microsoft.com |
| Windows SDK | 10.0.19041.0 (installed with the workload above; verify in the VS Installer) | VS Installer > Individual components |
| .NET 8 SDK | 8.0.x, **.NET Desktop Runtime** included | dotnet.microsoft.com/download |
| Inno Setup 6 | 6.2 or later (for the installer, Phase 10) | jrsoftware.org |
| Git | any recent version | git-scm.com |
| Microphone + speech packs (voice Test 6 only) | A working microphone; **Bengali speech pack** (Settings > Time & Language > Language > Bengali > Options > Speech) and **English (US) speech pack** for dictation. Without a pack, that language's dictation is unavailable by design — the service reports it, it never falls back to sending audio anywhere. | Windows Settings |

Check the versions first — open a terminal on the PC and run:

```cmd
cl
dotnet --version
iscc /?
```

`cl` must print the MSVC compiler version (19.3x). If `cl` is not
found, open the **x64 Native Tools Command Prompt for VS 2022**
from the Start menu instead of a normal Command Prompt.

## Step 1 — Get the code

Copy the whole `keyflow/project/` folder to the PC, for example to
`C:\KeyFlow\`. Keep the folder structure exactly as it is — the
installer script uses relative paths (`..\src\tsf\...`).

## Step 2 — GUIDs (already generated — do NOT regenerate them)

The GUIDs were generated on 2026-12-07 (Phase 1, Milestone 2) with
uuid4 and are already in the code. **Do not generate new ones for a
rebuild** — the same CLSID and profile GUIDs must be used every time,
or Windows will treat the rebuild as a different keyboard and leave
the old registration behind. Regenerate ONLY for a completely fresh
product identity (new name / new AppId), and then replace all five
together and uninstall the old registration first.

| What | GUID | Where |
|---|---|---|
| Class ID (`CLSID_KeyFlowTextService`) | `03C06D6B-BD4E-4DE3-81FA-12EAFF0CAFDE` | `src/tsf/KeyFlowTextService.h` |
| Bengali profile (`GUID_KeyFlowProfileBn`) | `8CA7C845-5A59-4817-AD15-79EA84BD5F8F` | `src/tsf/DllMain.cpp` |
| English profile (`GUID_KeyFlowProfileEn`) | `03A154BC-D331-4A08-8517-A672CC05AC03` | `src/tsf/DllMain.cpp` |
| Visual Studio project GUID | `CAD7005C-1A43-45A6-9387-534BB1F33CF8` | `src/tsf/KeyFlowTSF.vcxproj` |
| Installer AppId | `B12183D5-5F6C-40A1-AD18-8967293DA984` | `installer/keyflow.iss` |

Verify before building that the GUIDs in the files match this table
(a quick search for `03C06D6B` in `src/tsf/` should find the class
GUID in both `KeyFlowTextService.h` and `DllMain.cpp`'s registration
calls). You will need the class GUID again in Test 5 of the
acceptance checklist.

## Step 3 — Build the TSF DLL

```cmd
cd C:\KeyFlow\src\tsf
msbuild KeyFlowTSF.vcxproj /p:Configuration=Release /p:Platform=x64
```

Expected output: `x64\Release\KeyFlowTSF.dll`.
If the build fails, copy the exact error text — do not guess at a fix.

## Step 4 — Build the settings app

```cmd
cd C:\KeyFlow\src\app
dotnet publish -c Release -r win-x64 --self-contained false
```

Expected output: `bin\Release\net8.0-windows\win-x64\publish\KeyFlow.Settings.exe`.
Run it once — the settings window must open, and changing the
language and clicking Save must write
`%AppData%\KeyFlow\settings.json`.

## Step 5 — Register the IME by hand (first test only)

Run Command Prompt **as Administrator**:

```cmd
regsvr32 "C:\KeyFlow\src\tsf\x64\Release\KeyFlowTSF.dll"
```

Expected: "DllRegisterServer in KeyFlowTSF.dll succeeded."
Then open **Settings > Time & Language > Language > Keyboard** — you
should see "KeyFlow — Bengali (Phonetic)" and "KeyFlow — English".
If they are not there, the registration failed: check that you ran
as admin and that the GUIDs in Step 2 were replaced.

To unregister (after testing, or before rebuilding):

```cmd
regsvr32 /u "C:\KeyFlow\src\tsf\x64\Release\KeyFlowTSF.dll"
```

## Step 6 — Run the acceptance checklist

Open `tests/acceptance-checklist.md` and work through Tests 1–5 in
Notepad, Word, and Chrome, then Test 6 (voice typing — needs the
microphone + speech packs from Step 0). Record PASS / FAIL /
NOT TESTED in the results log at the bottom of that file, with your
Windows build number (`winver`).

**Do not skip Test 5.** A keyboard that cannot be cleanly uninstalled
is not shippable.

## Step 7 — Build the installer (preferred route, Milestone 8)

**Preferred: one command.** From PowerShell (run as administrator
is not needed for the build itself — the installer only needs
admin when it is *run*):

```powershell
cd C:\KeyFlow
.\build\build-installer.ps1
```

The script builds the TSF DLL (Step 3), publishes the settings
app (Step 4), runs Inno Setup on `installer/keyflow.iss`, and
verifies the output exists. It stops loudly on the first failing
step and prints the exact error — it never claims success unless
`release\KeyFlow-Setup-1.1.0.exe` actually exists.

**Preferred if no Windows PC is available: GitHub Actions.**
Put this `project/` folder at the root of a GitHub repository,
open Actions > "Build KeyFlow installer (Windows)" > Run
workflow, and download the `KeyFlow-Setup-1.1.0` artifact when
the run is green. The workflow is
`.github/workflows/windows-build.yml` (public setup actions
only, no secrets, no credentials). No GitHub account or repo
was created on the Linux VM — creating the repo is the one
step that needs a person with a GitHub account.

**Manual fallback** (only if the script cannot run):

```cmd
cd C:\KeyFlow\installer
iscc keyflow.iss
```

Expected output in all three routes: `release\KeyFlow-Setup-1.1.0.exe`.
Note: the installer is unsigned in v1, so Windows SmartScreen will
warn on first run. That is expected until a code-signing certificate
is bought (see `PROJECT_STATUS.md`, Known issues). The user installs
it by double-clicking — see `docs/INSTALLER.md`.

## Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| `cl` not found | Normal Command Prompt, not the VS one | Use "x64 Native Tools Command Prompt for VS 2022" |
| `msbuild` fails: Windows SDK not found | SDK 10.0.19041.0 not installed | VS Installer > Individual components > check it |
| `dotnet` not found | .NET 8 SDK not installed | Install it, then reopen the terminal |
| regsvr32 fails with 0x80070005 | Not running as admin | Right-click Command Prompt > Run as administrator |
| KeyFlow not in the keyboard list | Profile registration failed | Check the GUIDs in Step 2 match the files, then re-run Step 5; check `DllRegisterServer` returned S_OK. Do NOT generate new GUIDs to fix this — that creates a second registration. |
| Typing inserts roman letters, not Bengali | Wrong language mode, or the TIP is not active | Switch with Ctrl+Space; check the language bar shows KeyFlow |
| Chrome address bar shows nothing | Chrome rejected the composition | Record it as a FAIL in Test 1 and report it — this is the known browser risk in `docs/ARCHITECTURE.md` §6 |
| Voice: "No Bengali speech recogniser is installed" | Bengali speech pack missing | Settings > Time & Language > Language > Bengali > Options > Speech — install it, then press the voice shortcut again. Dictation stays off until then, by design. |
| Voice: nothing is inserted when speaking | Low confidence, interim result, sensitive field, or a composition in progress | Speak clearly and hold the shortcut the whole time; dictate into a plain text field (not a password box); finish or cancel any half-typed word first. Check the minimum-confidence setting on the Voice page (default 60%). |
| Voice shortcut does nothing | Voice is disabled, or the shortcut was changed | Enable voice typing on the Voice page and press Save; check the shortcut there (default Ctrl+Shift+D) and that no other action uses it (Shortcuts page). |
