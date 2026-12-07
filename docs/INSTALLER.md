# KeyFlow — How to Install (double-click, no coding)

This is the install guide for the user. No commands, no coding, no
build tools. If you can double-click a file, you can install KeyFlow.

## What you need first

- A Windows 10 or Windows 11 PC, 64-bit.
- The file **`KeyFlow-Setup-1.1.0.exe`**. This is the installer.
  It is **not** in the source zip — see "Where the Setup exe comes
  from" below.

## Install — 4 steps

1. **Double-click `KeyFlow-Setup-1.1.0.exe`.**
   Windows will ask "Do you want to allow this app to make changes
   to your device?" — click **Yes**. (KeyFlow must register itself
   as a keyboard, and only an administrator install can do that.)
2. **SmartScreen warning (expected, not an error).**
   Because the installer is unsigned, Windows shows a blue box:
   "Windows protected your PC". This is normal for KeyFlow v1.1.0.
   Click **"More info"**, then click **"Run anyway"**.
3. **Follow the installer:** click **Next**, **Next**, **Install**,
   **Finish**. Leave "Open KeyFlow Settings" ticked — the settings
   window opens so you can see the 15 pages (language, prediction,
   voice typing, and the rest).
4. **Done.** A "KeyFlow Settings" icon is now on your Desktop and
   in the Start Menu.

## Check that the keyboard is there

1. Open **Settings > Time & Language > Language & region >
   Keyboard** (on Windows 10: **Settings > Time & Language >
   Language > Keyboard**).
2. You should see **"KeyFlow — Bengali (Phonetic)"** and
   **"KeyFlow — English"** in the keyboard list.
3. Open Notepad. Press **Win + Space** until the language bar
   shows KeyFlow, then press **Ctrl + Space** to switch between
   Bengali and English inside KeyFlow.
4. Type `ami` — you should get **আমি**. Type `taim` — you should
   get **টাইম** (Bengali mode) or **Time** (English mode).

If KeyFlow is not in the keyboard list, the registration failed:
run the installer again (right-click the exe > "Run as
administrator") and report the exact message you saw. Do not
try to fix the registry by hand.

## If Settings will not open

KeyFlow Settings needs the **.NET 8 Desktop Runtime** (free,
from Microsoft). The installer warns you if it is missing.
Install it from `dotnet.microsoft.com/download` (".NET 8 Desktop
Runtime", x64), then open KeyFlow Settings again. The keyboard
itself works without it — only the settings window needs it.

## Voice typing

Hold **Ctrl+Shift+D** and speak. Bengali dictation needs the
Bengali speech pack: **Settings > Time & Language > Language >
Bengali > Options > Speech** — install it first. Without the
pack, Bengali dictation stays off by design (it never sends
your voice anywhere). English needs the English (US) pack.
Full voice test: Test 6 in `tests/acceptance-checklist.md`.

## Uninstall

- **Settings > Apps > Installed apps > KeyFlow > Uninstall**,
  or Start Menu > KeyFlow > Uninstall KeyFlow.
- The uninstaller unregisters the keyboard (regsvr32 /u),
  removes the language profiles, and deletes the KeyFlow
  program folder.
- After uninstalling, check **Settings > Time & Language >
  Keyboard**: KeyFlow must be gone. If it is still listed,
  report it — that is a failed uninstall (acceptance Test 5).
- Your personal files in `%AppData%\KeyFlow` (settings,
  learned words, clipboard history) are **not** deleted by
  the uninstaller, so a reinstall keeps them. Delete that
  folder by hand if you want a fully clean removal.

## Where the Setup exe comes from (read this — it matters)

The source zip contains **code only, no Setup exe**. The exe is
produced by running the build on a Windows machine, in one of
two ways — both do exactly the same steps, and neither needs
the user to type anything:

1. **GitHub Actions (recommended):** put the `project/` folder
   at the root of a GitHub repository, open Actions >
   "Build KeyFlow installer (Windows)" > Run workflow, then
   download the `KeyFlow-Setup-1.1.0` artifact. The workflow
   is `.github/workflows/windows-build.yml` — it uses only
   public setup actions, no secrets, no credentials, no
   code signing.
2. **On a Windows PC:** run `build/build-installer.ps1` once
   (PowerShell). It builds the DLL, publishes the settings
   app, runs Inno Setup, and verifies the exe exists. Full
   steps: `build/WINDOWS_BUILD.md` (Step 7 is now the
   preferred route; the manual commands are the fallback).

The exe was **not** built on the Linux VM where the code was
written — that machine has no Windows, no MSVC, and no .NET,
so it cannot produce a Windows installer. Nothing in this
milestone claims otherwise.

## What is still untested

Nothing is marked COMPLETE until the acceptance checklist
passes on a real Windows 10 PC (`tests/acceptance-checklist.md`,
Tests 1–6): typing in Notepad/Word/Chrome, backspace/cursor/
selection, mid-sentence language switch, reopen-apps stability,
clean uninstall, and live voice dictation. The installer
itself (`iscc` + install/uninstall) has never been run yet —
that is the first thing the Windows build must prove.
