# KeyFlow Settings App — Validation (Phase 3, Milestone 3, Part C)

Date: 2026-12-07. Validated on the Linux VM with Python 3 (no .NET SDK
here, so no Windows compilation was possible — see "Not tested" below).
Re-run any time with: `python3 validate.py` (in this folder).

## What was checked

1. **XML well-formedness** — `xml.etree.ElementTree` parsed every `.xaml`
   file in this folder.
2. **x:Name ↔ code cross-check (both directions)** — every `x:Name` in
   `MainWindow.xaml` must be referenced in `MainWindow.xaml.cs`; every
   control the code touches via member access (`Foo.Text`, `.IsChecked`,
   `.SelectedItem`, `.ItemsSource`, `.Visibility`, `.Password`, `.Clear`,
   `.SelectedIndex`) and every page in the `ShowPage` array must exist as
   an `x:Name` in the XAML.
3. **Event-handler cross-check (both directions)** — every handler named
   in XAML (`Click`, `SelectionChanged`, `TextChanged`, `Checked`,
   `Unchecked`) must be defined in `MainWindow.xaml.cs`, and every
   handler-like method in the code-behind must be referenced in XAML.
4. **Settings surface** — all 29 required `AppSettings` properties
   present, plus `Export(path)` / `Import(path)`.
5. **ThemeManager signature** — `Apply(string theme, string accentHex,
   Application app)` and the matching 3-argument call in `App.xaml.cs`.
6. **Dpapi.cs** — `CryptProtectData` / `CryptUnprotectData` P/Invoke
   present, no `throw` anywhere in the file.
7. **csproj icon line** — no `<ApplicationIcon>` element remains.
8. **Content checks** — 13 nav items, 13 pages, clipboard/AI honesty
   banners, About version string, Ctrl+Z note, Phase 10 update text,
   "0 so far" statistics labels.

## Results — PASS (all checks)

| Check | Result |
|---|---|
| XML parse: `App.xaml` | OK |
| XML parse: `MainWindow.xaml` | OK |
| x:Name count in `MainWindow.xaml` | 67 |
| x:Names not referenced in code-behind | none |
| Controls touched by code but missing from XAML | none |
| Event handlers referenced in XAML | 15, all defined in code-behind |
| Handler-like methods in code not referenced in XAML | none |
| Required `AppSettings` properties missing | none (29/29 present) |
| `Export` / `Import` methods | present |
| `ThemeManager.Apply(theme, accentHex, app)` | present; `App.xaml.cs` calls it with 3 args |
| `Dpapi.cs` CryptProtectData / CryptUnprotectData / no-throw | yes / yes / yes |
| `<ApplicationIcon>` in csproj | removed |
| Nav items | 13: Home, Keyboard, Language, Theme, Prediction, Correction, Clipboard, AI Assistant, Dictionary, Shortcuts, Statistics, Update, About |
| Pages | 13: PageHome, PageKeyboard, PageLanguage, PageTheme, PagePrediction, PageCorrection, PageClipboard, PageAi, PageDictionary, PageShortcuts, PageStatistics, PageUpdate, PageAbout |
| Clipboard banner ("arrives in v2 … saved now and will apply then") | present |
| AI banner ("arrives in v2 … only sent … after you enable it and review each change") | present |
| About: "KeyFlow 0.3.0 (Phase 3, Milestone 3)" | present |
| Correction page Ctrl+Z undo note | present |
| Update button text ("Checked just now — update packages ship in Phase 10") | present |
| Statistics "0 so far" labels | 3 (words / corrections / predictions) |

## Milestone 4 addendum (2026-12-07)

Re-validated after the clipboard + AI wiring: **PASS**.

| Check | Result |
|---|---|
| x:Name count in `MainWindow.xaml` | 81 (was 67 — 14 new: clipboard search/list/pin/delete/clear/refresh/status, AI test input/action/run/prepare/approve/result/disclosure) |
| Event handlers referenced in XAML | 23, all defined in code-behind (was 15 — 8 new clipboard/AI handlers) |
| Clipboard banner | now "Clipboard history store is built (Milestone 4)…" (was "arrives in v2") |
| AI banner | now "Offline assistant is built (Milestone 4)…" (was "arrives in v2") |
| About | "KeyFlow 0.4.0 (Phase 3/4, Milestone 4)" |
| New checks in `validate.py` | clipboard list controls present, AI test controls present, `ClipboardStore.cs` exists, `AiAssistant.cs` exists, no `HttpClient` usage in `AiAssistant.cs` (the word appears only in a comment saying there is deliberately none) |

## Milestone 5 addendum (2026-12-07)

Re-validated after the Phase 8 wiring: **PASS**.

| Check | Result |
|---|---|
| x:Name count in `MainWindow.xaml` | 113 (was 81 — 32 new: Snippets page, emoji/Unicode pickers, custom accent + font family, suggestion-bar opacity, shortcut validation status, 5 extra statistics lines, Clear data button) |
| Event handlers referenced in XAML | 37, all defined in code-behind (was 23 — 14 new) |
| Nav items / pages | 14 / 14 (Snippets added between Shortcuts and Statistics) |
| Required `AppSettings` properties | 44/44 (was 29 — 15 new Phase 8 / statistics properties) |
| About | "KeyFlow 1.0.0 (Milestone 6 - final code milestone)" |
| New checks in `validate.py` | Snippets page controls, emoji/Unicode picker controls, theme/font controls, statistics counters, shortcut validation controls, `SnippetsStore.cs` / `EmojiData.cs` / `StatisticsStore.cs` / `ShortcutValidator.cs` exist, `Import()` forces `TelemetryEnabled=false` |
| Statistics "0 so far" labels | 8 (was 3 — words, corrections, predictions, suggestions shown, snippets expanded, clipboard items saved, AI runs, words learned) |

## Milestone 10 addendum (2026-12-10)

GitHub Actions run #5 failed Step 2 with 71 C# errors from one
cause: `var fixed` in `AiAssistant.cs:186` used the reserved
keyword `fixed` as a variable name. Fixed by renaming it to
`corrected`, rewriting line 190 in bulletproof form, and
sweeping the whole `src/app` tree for index-from-end /
pattern-combinator syntax (all rewritten; grep finds zero
left). NU1301 was a transient runner network blip — no
`PackageReference` exists anywhere, so restore fetches
nothing. **Not compiled on Linux** (no .NET SDK here); the
next GitHub run is the proof. Full re-run PASS: Python
119/119, 38/38, 44/44, 10/10, 29/29, 21/21, 18/18, 28/28,
11/11, 56/56; C++ 91/91, 26/26, 29/29, 17/17, 29/29, 18/18,
28/28, 11/11, 37/37; WPF validate.py PASS; mingw all 14 TSF
sources rc=0.

## Milestone 7 addendum (2026-12-07)

Re-validated after the voice typing wiring: **PASS**.

| Check | Result |
|---|---|
| x:Name count in `MainWindow.xaml` | 127 (was 115 in Milestone 6 — 12 new: HomeVoiceText, PageVoice + 10 voice controls, ShortcutVoiceBox) |
| Event handlers referenced in XAML | 41, all defined in code-behind (was 38 — 3 new: `VoiceCheckPackButton_Click`, `VoiceShortcutBox_TextChanged`, `ShortcutVoiceBox_TextChanged`) |
| Nav items / pages | 15 / 15 (Voice Typing added after AI Assistant) |
| Required `AppSettings` properties | 50/50 (was 44 — 6 new voice properties) |
| About | "KeyFlow 1.1.0 (Milestone 7 — voice typing)" |
| New checks in `validate.py` | Voice page controls present, `VoiceService.cs` exists, no fake mic meter (the file says so honestly), real SAPI token check (`SpObjectTokenCategory`, `Language=445`), voice shortcut in validation, `Import()` validates voice settings |
| Voice page honesty | Banner states live microphone recognition has NOT been tested in this build; no live meter, no test recording |

- Two static banner `TextBlock`s (`AiBanner`, `ClipboardBanner`) carried
  `x:Name`s that nothing in the code-behind referenced. The names were
  removed (the banners are static text; no code needs to touch them),
  so the cross-check is now exact with zero unreferenced names.
- The validator's control-token heuristic initially flagged
  `_settings.PersonalDictionary.Clear()` as a missing control; that is a
  settings property, not a control. The script now excludes
  `_settings.*` member accesses (fixed in `validate.py`).

## Icon-line fix (recorded as required)

- `KeyFlow.Settings.csproj` referenced `Assets\keyflow.ico`, but no
  `Assets` folder exists in this project. The `<ApplicationIcon>` line
  was removed and replaced with a comment explaining why, so the first
  Windows build does not fail on the missing file. Re-add the line when
  a real `keyflow.ico` lands in `src/app/Assets/`.

## Not tested on Windows (cannot be tested on this Linux VM)

- **No compilation**: there is no .NET SDK here. The first
  `dotnet build -c Release` on Windows is still needed and may surface
  C# / WPF errors the XML + name cross-checks cannot catch (e.g. event
  delegate variance, `PasswordBox.Clear()`, `SaveFileDialog` behaviour).
- **No runtime test**: navigation, theme/accent application, dictionary
  add/remove/export/import, DPAPI key save, statistics reset, and the
  update check have not been run. DPAPI failure handling (show error,
  store nothing) is code-only until a Windows run. The voice "Check
  speech pack" button (SAPI token enumeration) has not run on Windows
  either — no SAPI, no speech packs, no microphone in this VM.
- **No visual check**: layout, scrolling, and the 190 px nav column have
  not been seen on screen.
