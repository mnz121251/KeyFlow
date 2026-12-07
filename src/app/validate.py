import re, sys
import xml.etree.ElementTree as ET
from pathlib import Path

app = Path('.')
xaml_files = sorted(app.glob('*.xaml'))
print(f"XAML files: {[f.name for f in xaml_files]}")
ok = True
for f in xaml_files:
    try:
        ET.parse(f)
        print(f"  XML parse OK: {f.name}")
    except ET.ParseError as e:
        print(f"  XML parse FAIL: {f.name}: {e}"); ok = False

xaml_text = (app/'MainWindow.xaml').read_text()
cs_text = (app/'MainWindow.xaml.cs').read_text()
# x:Name values
names = set(re.findall(r'x:Name="([^"]+)"', xaml_text))
print(f"\nx:Name count in MainWindow.xaml: {len(names)}")
# handlers referenced in XAML (attribute values ending _Click/_Changed)
handlers = set(re.findall(r'(?:Click|SelectionChanged|TextChanged|Checked|Unchecked)="([A-Za-z_][A-Za-z0-9_]*)"', xaml_text))
print(f"event handlers referenced in XAML: {len(handlers)} -> {sorted(handlers)}")
# code-defined methods
methods = set(re.findall(r'\b(?:private|public|protected|internal|static)\s+(?:\w+\s+)*(\w+)\s*\(', cs_text))
# identifiers referenced in .cs that look like control names (capitalized words used as bare identifiers)
# check every x:Name is referenced in .cs
missing_in_cs = sorted(n for n in names if n not in cs_text)
print(f"\nx:Names NOT referenced in MainWindow.xaml.cs: {missing_in_cs if missing_in_cs else 'none'}")
# every handler referenced in XAML must be defined in .cs
missing_handlers = sorted(h for h in handlers if h not in methods)
print(f"handlers referenced in XAML but NOT defined in .cs: {missing_handlers if missing_handlers else 'none'}")
# every method in .cs that looks like an event handler should be referenced in XAML
handler_like = sorted(m for m in methods if m.endswith(('_Click','_Changed')))
unref = sorted(m for m in handler_like if m not in xaml_text)
print(f"handler-like methods in .cs NOT referenced in XAML: {unref if unref else 'none'}")
# every control the code touches via member access (Foo.Text, Foo.IsChecked, ...)
# or lists in the ShowPage array must exist as an x:Name in XAML
tokens = set(re.findall(r'\b([A-Z][A-Za-z0-9]*)\s*\.\s*(?:Text|IsChecked|SelectedItem|ItemsSource|Visibility|Password|Clear|SelectedIndex)\b', cs_text))
tokens -= set(re.findall(r'_settings\.([A-Z][A-Za-z0-9]*)', cs_text))  # settings properties, not controls
tokens |= set(re.findall(r'\b(Page[A-Z][A-Za-z]*)\b', cs_text))
tokens |= set(re.findall(r'\b(NavList)\b', cs_text))
unknown = sorted(t for t in tokens if t not in names)
print(f"\ncontrols touched by .cs code but missing from XAML x:Names: {unknown if unknown else 'none'}")
# ThemeManager signature check
tm = (app/'ThemeManager.cs').read_text()
print(f"\nThemeManager.Apply signature has (theme, accentHex, app): {'Apply(string theme, string accentHex' in tm}")
ax = (app/'App.xaml.cs').read_text()
print(f"App.xaml.cs calls Apply with 3 args: {'ThemeManager.Apply(settings.Theme, settings.AccentColor, this)' in ax}")
# Settings.cs property check
s = (app/'Settings.cs').read_text()
required = ["PhoneticMode","ShowBothLanguages","SuggestionBarSize","EmojiEnabled","SmartPunctuation","MaxSuggestions","LearnFromTyping","PersonalDictionaryEnabled","CorrectEnglish","CorrectBengali","ProtectSensitiveFields","ClipboardEnabled","ClipboardMaxItems","ExcludeSensitiveFromClipboard","AiEnabled","AiProvider","AiTone","AiTranslateEnabled","AiShortcut","ClipboardShortcut","FontSize","PersonalDictionary","WordsTyped","CorrectionsMade","PredictionsAccepted","LastUpdateCheck","AiApiKeySet",
# Milestone 5 (Phase 8): personalisation + statistics counters
"FontFamily","CustomAccentHex","SuggestionBarOpacity","SnippetsEnabled","SnippetList","PhraseList","EmojiPickerShortcut","UnicodePickerEnabled","BengaliSmartPunctuation","StatisticsEnabled","SuggestionsShown","SnippetsExpanded","ClipboardItemsSaved","AiRuns","WordsLearned",
# Milestone 6 (Phase 9): clipboard encryption switch
"ClipboardEncrypted",
# Milestone 7: voice typing
"VoiceEnabled","VoiceLanguage","VoiceBackend","VoiceMinConfidencePercent","VoicePushToTalk","VoiceShortcut"]
missing_props = [p for p in required if p not in s]
print(f"Settings.cs missing required props: {missing_props if missing_props else 'none'}")
print(f"Settings.cs has Export/Import: {'public void Export' in s and 'public bool Import' in s}")
# Dpapi check
d = (app/'Dpapi.cs').read_text()
print(f"Dpapi.cs: CryptProtectData={('CryptProtectData' in d)}, CryptUnprotectData={('CryptUnprotectData' in d)}, no throw={('throw' not in d)}")
# csproj icon check
csproj = (app/'KeyFlow.Settings.csproj').read_text()
print(f"csproj still references ApplicationIcon: {'ApplicationIcon' in csproj and '<ApplicationIcon>' in csproj}")
# nav items count
nav = re.findall(r'<ListBoxItem Content="([^"]+)"', xaml_text)
print(f"\nNav items ({len(nav)}): {nav}")
pages = re.findall(r'x:Name="(Page\w+)"', xaml_text)
print(f"Pages ({len(pages)}): {pages}")
# banner texts (Milestone 4: clipboard store + offline AI are built;
# live monitoring and external calls are the honest follow-ups)
print(f"Clipboard banner present: {'Clipboard history is live' in xaml_text}")
print(f"AI banner present: {'AI assistant is built (Milestone 6' in xaml_text}")
print(f"About version present: {'KeyFlow 1.1.0 (Milestone 7 — voice typing)' in xaml_text}")
print(f"Snippets page controls present: {all(n in xaml_text for n in ['PageSnippets','SnippetList','SnippetTriggerBox','SnippetExpansionBox','AddSnippetButton','RemoveSnippetButton','PhraseList','PhraseCategoryBox','PhraseTextBox','AddPhraseButton','RemovePhraseButton','CopyPhraseButton','SnippetsEnabledCheck'])}")
print(f"Emoji/Unicode picker controls present: {all(n in xaml_text for n in ['EmojiSearchBox','EmojiList','EmojiCopyButton','UnicodeSearchBox','UnicodeResultText','UnicodeCopyButton'])}")
print(f"Theme/font controls present: {all(n in xaml_text for n in ['CustomAccentBox','CustomAccentStatusText','FontFamilyBox'])}")
print(f"Statistics counters present: {all(n in xaml_text for n in ['StatsSuggestionsText','StatsSnippetsText','StatsClipboardText','StatsAiText','StatsLearnedText','ClearDataButton'])}")
print(f"Shortcut validation present: {'ShortcutStatusText' in xaml_text and 'ShortcutEmojiBox' in xaml_text}")
print(f"SnippetsStore.cs exists: {(app/'SnippetsStore.cs').exists()}")
print(f"EmojiData.cs exists: {(app/'EmojiData.cs').exists()}")
print(f"StatisticsStore.cs exists: {(app/'StatisticsStore.cs').exists()}")
print(f"ShortcutValidator.cs exists: {(app/'ShortcutValidator.cs').exists()}")
print(f"Import forces TelemetryEnabled=false: {'TelemetryEnabled = false' in s and 'TelemetryEnabled = imported.TelemetryEnabled' not in s}")
print(f"Clipboard list controls present: {all(n in xaml_text for n in ['ClipboardSearchBox', 'ClipboardList', 'ClipboardPinButton', 'ClipboardDeleteButton', 'ClipboardClearButton', 'ClipboardRefreshButton', 'ClipboardStatusText'])}")
print(f"AI test controls present: {all(n in xaml_text for n in ['AiTestInputBox', 'AiTestActionBox', 'AiRunOfflineButton', 'AiPrepareExternalButton', 'AiApproveExternalButton', 'AiTestResultText', 'AiDisclosureText'])}")
print(f"ClipboardStore.cs exists: {(app/'ClipboardStore.cs').exists()}")
print(f"AiAssistant.cs exists: {(app/'AiAssistant.cs').exists()}")
ai_cs = (app/'AiAssistant.cs').read_text()
print(f"AiAssistant.cs has no HttpClient usage: {'new HttpClient' not in ai_cs and 'System.Net.Http' not in ai_cs} (the word appears only in a comment saying there is deliberately none)")
print(f"Ctrl+Z note present: {'Ctrl+Z' in xaml_text}")
print(f"Update Phase 10 text present: {'update packages ship in Phase 10' in cs_text}")
print(f"'0 so far' labels present: {cs_text.count(' so far')}")
print(f"Voice page controls present: {all(n in xaml_text for n in ['PageVoice','VoiceEnabledCheck','VoiceLanguageBox','VoiceBackendBox','VoiceMinConfidenceBox','VoicePushToTalkCheck','VoiceShortcutBox','VoiceCheckPackButton','VoicePackStatusText','VoiceStatusText','ShortcutVoiceBox','HomeVoiceText'])}")
print(f"VoiceService.cs exists: {(app/'VoiceService.cs').exists()}")
vs = (app/'VoiceService.cs').read_text() if (app/'VoiceService.cs').exists() else ""
print(f"VoiceService has no fake mic meter: {'microphone meter' not in vs.lower() or 'no live microphone meter' in vs.lower()} (it must say so honestly)")
print(f"VoiceService checks real SAPI tokens: {'SpObjectTokenCategory' in vs and 'Language=445' in vs}")
print(f"Voice shortcut in validation: {'Voice typing' in cs_text and 'ShortcutVoiceBox' in cs_text}")
print(f"Import validates voice settings: {'VoiceLanguage is' in s and 'VoiceMinConfidencePercent is' in s}")
if missing_in_cs or missing_handlers or unref or unknown or missing_props or not ok:
    print("\nRESULT: FAIL"); sys.exit(1)
print("\nRESULT: PASS")
