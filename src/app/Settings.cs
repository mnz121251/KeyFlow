using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// KeyFlow settings — one JSON file, one source of truth.
// Location (Windows): %AppData%\KeyFlow\settings.json
// The TSF service reads the same file on Activate, so the settings app
// and the IME can never disagree about language / correction state.
// No settings are ever uploaded anywhere; the file stays local.
public sealed class AppSettings
{
    public string Language { get; set; } = "bn"; // "bn" or "en"
    public bool PredictionEnabled { get; set; } = true;
    public bool CorrectionEnabled { get; set; } = true;
    public string Theme { get; set; } = "system"; // "light" | "dark" | "system"
    public string AccentColor { get; set; } = "#0F766E";
    public string LanguageSwitchShortcut { get; set; } = "Ctrl+Space";
    public int ClipboardRetentionDays { get; set; } = 30; // v2 feature; stored now, used later
    public bool TelemetryEnabled { get; set; } = false; // always false by default; never silently on

    // Phase 3, Milestone 3 — full settings surface for the WPF app.
    public string PhoneticMode { get; set; } = "avro"; // "avro" | "bijoy" | "probhat"
    public bool ShowBothLanguages { get; set; } = true;
    public string SuggestionBarSize { get; set; } = "Medium"; // "Small" | "Medium" | "Large"
    public bool EmojiEnabled { get; set; } = true;
    public bool SmartPunctuation { get; set; } = false;
    public int MaxSuggestions { get; set; } = 5;
    public bool LearnFromTyping { get; set; } = true;
    public bool PersonalDictionaryEnabled { get; set; } = true;
    public bool CorrectEnglish { get; set; } = true;
    public bool CorrectBengali { get; set; } = true;
    public bool ProtectSensitiveFields { get; set; } = true;
    public bool ClipboardEnabled { get; set; } = true;
    public int ClipboardMaxItems { get; set; } = 100;
    public bool ExcludeSensitiveFromClipboard { get; set; } = true;
    // Milestone 6 (Phase 9): DPAPI-encrypt the clipboard history
    // file. True by default; turning it off writes plain JSON.
    public bool ClipboardEncrypted { get; set; } = true;
    public bool AiEnabled { get; set; } = false;
    public string AiProvider { get; set; } = "None"; // "None" | "OpenAI" | "Gemini" | "Claude"
    public string AiTone { get; set; } = "Formal"; // "Formal" | "Casual" | "Academic" | "Concise"
    public bool AiTranslateEnabled { get; set; } = false;
    public string AiShortcut { get; set; } = "Ctrl+Shift+A";
    public string ClipboardShortcut { get; set; } = "Ctrl+Shift+V";
    public string FontSize { get; set; } = "Medium"; // "Small" | "Medium" | "Large"
    public List<string> PersonalDictionary { get; set; } = new();
    public long WordsTyped { get; set; } = 0;
    public long CorrectionsMade { get; set; } = 0;
    public long PredictionsAccepted { get; set; } = 0;
    public string LastUpdateCheck { get; set; } = "";
    public bool AiApiKeySet { get; set; } = false;

    // Milestone 7 — voice typing. The TSF service reads the same
    // keys from settings.json (see KeyFlowTextService.cpp
    // ReloadSettings): VoiceLanguage "auto" follows the current
    // typing language; VoiceMinConfidencePercent is an integer
    // percent because the service's minimal JSON reader parses
    // integers only. The microphone is never started by saving
    // these settings — it starts only on the voice shortcut
    // (VoiceShortcut, default Ctrl+Shift+D) in the focused app.
    public bool VoiceEnabled { get; set; } = false;
    public string VoiceLanguage { get; set; } = "bn"; // "bn" | "en" | "auto"
    public string VoiceBackend { get; set; } = "windows"; // "windows" | "cloud"
    public int VoiceMinConfidencePercent { get; set; } = 60; // 0..100
    public bool VoicePushToTalk { get; set; } = true;
    public string VoiceShortcut { get; set; } = "Ctrl+Shift+D";

    // Phase 5, Milestone 5 — Phase 8 personalisation + statistics.
    // Every property here is loaded into / saved from the settings
    // UI; none of them is decorative. Counters below are the
    // settings-side display fallback — the live source is
    // %AppData%\KeyFlow\statistics.json (StatisticsStore), written
    // by the TSF service as typing happens.
    public string FontFamily { get; set; } = "Segoe UI";
    public string CustomAccentHex { get; set; } = ""; // empty = use AccentColor preset
    public int SuggestionBarOpacity { get; set; } = 90; // 70..100
    public bool SnippetsEnabled { get; set; } = true;
    public List<SnippetItem> SnippetList { get; set; } = new();
    public List<PhraseItem> PhraseList { get; set; } = new();
    public string EmojiPickerShortcut { get; set; } = "Ctrl+Shift+E";
    public bool UnicodePickerEnabled { get; set; } = true;
    public bool BengaliSmartPunctuation { get; set; } = false;
    public bool StatisticsEnabled { get; set; } = true;
    public long SuggestionsShown { get; set; } = 0;
    public long SnippetsExpanded { get; set; } = 0;
    public long ClipboardItemsSaved { get; set; } = 0;
    public long AiRuns { get; set; } = 0;
    public long WordsLearned { get; set; } = 0;

    public static string DefaultPath =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                     "KeyFlow", "settings.json");

    public static AppSettings Load(string? path = null)
    {
        path ??= DefaultPath;
        try
        {
            if (!File.Exists(path)) return new AppSettings();
            var json = File.ReadAllText(path);
            return JsonSerializer.Deserialize<AppSettings>(json) ?? new AppSettings();
        }
        catch
        {
            // Corrupt settings must never stop the keyboard from working.
            return new AppSettings();
        }
    }

    public void Save(string? path = null)
    {
        path ??= DefaultPath;
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        var json = JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true });
        // Write to a temp file then move: a crash mid-write must not
        // leave a half-written settings file behind.
        var tmp = path + ".tmp";
        File.WriteAllText(tmp, json);
        File.Move(tmp, path, overwrite: true);
    }

    // Backup / restore. Export writes this settings object to any path
    // the user picks; Import reads a previously exported file back into
    // this instance. Returns false (never throws) on a bad file.
    public void Export(string path)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(path))!);
        var json = JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true });
        var tmp = path + ".tmp";
        File.WriteAllText(tmp, json);
        File.Move(tmp, path, overwrite: true);
    }

    public bool Import(string path)
    {
        try
        {
            if (!File.Exists(path)) return false;
            var imported = JsonSerializer.Deserialize<AppSettings>(File.ReadAllText(path));
            if (imported is null) return false;
            Language = imported.Language;
            PredictionEnabled = imported.PredictionEnabled;
            CorrectionEnabled = imported.CorrectionEnabled;
            Theme = imported.Theme;
            AccentColor = imported.AccentColor;
            LanguageSwitchShortcut = imported.LanguageSwitchShortcut;
            ClipboardRetentionDays = imported.ClipboardRetentionDays;
            // Milestone 5 privacy fix: an imported settings file
            // must never silently re-enable telemetry. There is no
            // telemetry code in the app at all, but the flag is
            // forced off here so a crafted export cannot turn it on.
            TelemetryEnabled = false;
            PhoneticMode = imported.PhoneticMode;
            ShowBothLanguages = imported.ShowBothLanguages;
            SuggestionBarSize = imported.SuggestionBarSize;
            EmojiEnabled = imported.EmojiEnabled;
            SmartPunctuation = imported.SmartPunctuation;
            MaxSuggestions = imported.MaxSuggestions;
            LearnFromTyping = imported.LearnFromTyping;
            PersonalDictionaryEnabled = imported.PersonalDictionaryEnabled;
            CorrectEnglish = imported.CorrectEnglish;
            CorrectBengali = imported.CorrectBengali;
            ProtectSensitiveFields = imported.ProtectSensitiveFields;
            ClipboardEnabled = imported.ClipboardEnabled;
            ClipboardMaxItems = imported.ClipboardMaxItems;
            ExcludeSensitiveFromClipboard = imported.ExcludeSensitiveFromClipboard;
            ClipboardEncrypted = imported.ClipboardEncrypted;
            AiEnabled = imported.AiEnabled;
            AiProvider = imported.AiProvider;
            AiTone = imported.AiTone;
            AiTranslateEnabled = imported.AiTranslateEnabled;
            AiShortcut = imported.AiShortcut;
            ClipboardShortcut = imported.ClipboardShortcut;
            FontSize = imported.FontSize;
            PersonalDictionary = imported.PersonalDictionary ?? new List<string>();
            WordsTyped = imported.WordsTyped;
            CorrectionsMade = imported.CorrectionsMade;
            PredictionsAccepted = imported.PredictionsAccepted;
            LastUpdateCheck = imported.LastUpdateCheck;
            AiApiKeySet = imported.AiApiKeySet;
            // Milestone 7 — voice typing. Clamp/validate on import
            // (a crafted export must not smuggle in a bad language,
            // backend or confidence). The cloud backend is accepted
            // as a stored value but the service refuses to start it
            // (not implemented); the Voice page says so.
            VoiceEnabled = imported.VoiceEnabled;
            VoiceLanguage = imported.VoiceLanguage is "bn" or "en" or "auto"
                ? imported.VoiceLanguage : "bn";
            VoiceBackend = imported.VoiceBackend is "windows" or "cloud"
                ? imported.VoiceBackend : "windows";
            VoiceMinConfidencePercent = imported.VoiceMinConfidencePercent is >= 0 and <= 100
                ? imported.VoiceMinConfidencePercent : 60;
            VoicePushToTalk = imported.VoicePushToTalk;
            VoiceShortcut = string.IsNullOrWhiteSpace(imported.VoiceShortcut)
                ? "Ctrl+Shift+D" : imported.VoiceShortcut.Trim();
            FontFamily = string.IsNullOrWhiteSpace(imported.FontFamily) ? "Segoe UI" : imported.FontFamily;
            CustomAccentHex = imported.CustomAccentHex ?? "";
            SuggestionBarOpacity = imported.SuggestionBarOpacity is >= 70 and <= 100
                ? imported.SuggestionBarOpacity : 90;
            SnippetsEnabled = imported.SnippetsEnabled;
            SnippetList = imported.SnippetList ?? new List<SnippetItem>();
            PhraseList = imported.PhraseList ?? new List<PhraseItem>();
            EmojiPickerShortcut = imported.EmojiPickerShortcut ?? "Ctrl+Shift+E";
            UnicodePickerEnabled = imported.UnicodePickerEnabled;
            BengaliSmartPunctuation = imported.BengaliSmartPunctuation;
            StatisticsEnabled = imported.StatisticsEnabled;
            SuggestionsShown = imported.SuggestionsShown;
            SnippetsExpanded = imported.SnippetsExpanded;
            ClipboardItemsSaved = imported.ClipboardItemsSaved;
            AiRuns = imported.AiRuns;
            WordsLearned = imported.WordsLearned;
            return true;
        }
        catch
        {
            return false;
        }
    }
}
