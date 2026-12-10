using Microsoft.Win32;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;

namespace KeyFlow.Settings;

// Phase 3, Milestone 3 — 15-page settings window (Voice Typing
// added in Milestone 7).
// Every control loads from AppSettings and writes back into it.
// The Save button persists everything; the per-page action buttons
// (dictionary, API key, statistics, update check) act immediately
// and save at once. No button here is dead: clipboard and AI
// features arrive in v2, and their pages say so honestly.
public partial class MainWindow : Window
{
    private readonly AppSettings _settings;
    private readonly ClipboardStore _clipboard;
    private readonly AiService _ai;
    private readonly SnippetsStore _snippets;
    private readonly StatisticsStore _statsStore;
    private PendingExternalRequest? _pendingExternal;
    private AiAssistantPanel? _aiPanel;
    private bool _loading = true;
    private bool _syncingShortcut;

    // Global shortcut (Phase 7, Milestone 6): the AI assistant
    // panel opens on the user's AiShortcut (default Ctrl+Shift+A)
    // from anywhere in Windows. Registered in OnSourceInitialized,
    // unregistered in OnClosed. RegisterHotKey is the documented
    // Win32 API for this; a failed registration is not fatal — the
    // panel still opens from the AI page's button.
    private const int WM_HOTKEY = 0x0312;
    private const int HOTKEY_ID_AI_PANEL = 1;

    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool RegisterHotKey(IntPtr hWnd, int id, uint fsModifiers, uint vk);
    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool UnregisterHotKey(IntPtr hWnd, int id);

    public MainWindow()
    {
        InitializeComponent();
        _settings = AppSettings.Load();
        // Milestone 4: the clipboard store and the AI service are
        // created before LoadIntoUi so RefreshHome can show the real
        // stored-item count and the AI page can run offline tests.
        // Milestone 5: the snippets store and the statistics store
        // are created the same way, for the Snippets and Statistics
        // pages (both read real files, never invented numbers).
        // Milestone 6: the store is DPAPI-encrypted by default
        // (ClipboardEncrypted setting); a plain pre-1.0 file still
        // loads and is migrated on the next save.
        _clipboard = new ClipboardStore(encrypted: _settings.ClipboardEncrypted);
        _ai = new AiService(_settings);
        _snippets = new SnippetsStore();
        _statsStore = new StatisticsStore();
        LoadIntoUi();
        RefreshClipboardList();
        RefreshSnippetsList();
        RefreshEmojiList();
        _loading = false;
        ShowPage(0);
        // Milestone 6: the clipboard list reloads whenever the
        // window is activated, so copies made by the live monitor
        // while the window was closed appear without Refresh.
        Activated += (_, _) => { RefreshClipboardList(); RefreshHome(); };
    }

    protected override void OnSourceInitialized(EventArgs e)
    {
        base.OnSourceInitialized(e);
        var source = HwndSource.FromHwnd(new WindowInteropHelper(this).Handle);
        source?.AddHook(WndProcHook);
        RegisterAiHotKey();
    }

    protected override void OnClosed(EventArgs e)
    {
        try { UnregisterHotKey(new WindowInteropHelper(this).Handle, HOTKEY_ID_AI_PANEL); }
        catch { /* window is closing; nothing to do */ }
        base.OnClosed(e);
    }

    private IntPtr WndProcHook(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, ref bool handled)
    {
        if (msg == WM_HOTKEY && wParam.ToInt32() == HOTKEY_ID_AI_PANEL)
        {
            OpenAiPanel();
            handled = true;
        }
        return IntPtr.Zero;
    }

    private void RegisterAiHotKey()
    {
        if (ShortcutValidator.Validate(_settings.AiShortcut) is not null) return;
        if (!TryParseShortcut(_settings.AiShortcut, out var modifiers, out var vk)) return;
        try
        {
            RegisterHotKey(new WindowInteropHelper(this).Handle,
                           HOTKEY_ID_AI_PANEL, modifiers, vk);
        }
        catch { /* not fatal — the panel button still works */ }
    }

    // "Ctrl+Shift+A" -> (MOD_CONTROL|MOD_SHIFT, VK_A). Returns
    // false for anything ShortcutValidator rejects.
    private static bool TryParseShortcut(string shortcut, out uint modifiers, out uint vk)
    {
        modifiers = 0;
        vk = 0;
        var parts = shortcut.Split('+', StringSplitOptions.RemoveEmptyEntries)
                            .Select(p => p.Trim()).ToArray();
        if (parts.Length < 2) return false;
        foreach (var mod in parts.Take(parts.Length - 1))
        {
            modifiers |= mod.ToLowerInvariant() switch
            {
                "ctrl" => 0x0002u,
                "alt" => 0x0001u,
                "shift" => 0x0004u,
                "win" => 0x0008u,
                _ => 0u,
            };
        }
        var key = parts[parts.Length - 1];
        if (key.Length == 1 && char.IsLetterOrDigit(key[0]))
        {
            vk = (uint)char.ToUpperInvariant(key[0]);
            return modifiers != 0;
        }
        vk = key.ToLowerInvariant() switch
        {
            "space" => 0x20u, "tab" => 0x09u, "enter" => 0x0Du, "escape" => 0x1Bu,
            "up" => 0x26u, "down" => 0x28u, "left" => 0x25u, "right" => 0x27u,
            "backspace" => 0x08u, "delete" => 0x2Eu, "home" => 0x24u, "end" => 0x23u,
            "pageup" => 0x21u, "pagedown" => 0x22u,
            "f1" => 0x70u, "f2" => 0x71u, "f3" => 0x72u, "f4" => 0x73u,
            "f5" => 0x74u, "f6" => 0x75u, "f7" => 0x76u, "f8" => 0x77u,
            "f9" => 0x78u, "f10" => 0x79u, "f11" => 0x7Au, "f12" => 0x7Bu,
            _ => 0u,
        };
        return modifiers != 0 && vk != 0;
    }

    private void OpenAiPanel()
    {
        if (_aiPanel is null || !_aiPanel.IsLoaded)
        {
            _aiPanel = new AiAssistantPanel(_settings, _ai);
            _aiPanel.Closed += (_, _) => _aiPanel = null;
        }
        _aiPanel.Show();
        _aiPanel.Activate();
    }

    private void AiOpenPanelButton_Click(object sender, RoutedEventArgs e) => OpenAiPanel();

    // ----- page navigation -----

    private void NavList_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (NavList.SelectedIndex >= 0) ShowPage(NavList.SelectedIndex);
    }

    private void ShowPage(int index)
    {
        var pages = new[]
        {
            PageHome, PageKeyboard, PageLanguage, PageTheme, PagePrediction,
            PageCorrection, PageClipboard, PageAi, PageVoice, PageDictionary, PageShortcuts,
            PageSnippets, PageStatistics, PageUpdate, PageAbout
        };
        for (var i = 0; i < pages.Length; i++)
            pages[i].Visibility = i == index ? Visibility.Visible : Visibility.Collapsed;
    }

    // ----- load / read -----

    private void LoadIntoUi()
    {
        SelectByTag(LanguageBox, _settings.Language);
        SelectByTag(PhoneticModeBox, _settings.PhoneticMode);
        ShowBothLanguagesCheck.IsChecked = _settings.ShowBothLanguages;
        KeyboardShortcutBox.Text = _settings.LanguageSwitchShortcut;
        ShortcutLanguageBox.Text = _settings.LanguageSwitchShortcut;
        SelectByTag(SuggestionBarSizeBox, _settings.SuggestionBarSize);
        EmojiCheck.IsChecked = _settings.EmojiEnabled;
        SmartPunctuationCheck.IsChecked = _settings.SmartPunctuation;
        SelectByTag(ThemeBox, _settings.Theme);
        SelectByTag(AccentColorBox, _settings.AccentColor);
        CustomAccentBox.Text = _settings.CustomAccentHex;
        CustomAccentStatusText.Text = string.IsNullOrWhiteSpace(_settings.CustomAccentHex)
            ? "Using the preset accent above."
            : "Custom accent: " + ThemeManager.EffectiveAccent(_settings.CustomAccentHex, _settings.AccentColor);
        SelectByTag(FontFamilyBox, _settings.FontFamily);
        SelectByTag(FontSizeBox, _settings.FontSize);
        ApplyFontFamily();
        PredictionCheck.IsChecked = _settings.PredictionEnabled;
        SelectByTag(MaxSuggestionsBox, _settings.MaxSuggestions.ToString());
        LearnFromTypingCheck.IsChecked = _settings.LearnFromTyping;
        PersonalDictionaryEnabledCheck.IsChecked = _settings.PersonalDictionaryEnabled;
        CorrectionCheck.IsChecked = _settings.CorrectionEnabled;
        CorrectEnglishCheck.IsChecked = _settings.CorrectEnglish;
        CorrectBengaliCheck.IsChecked = _settings.CorrectBengali;
        ProtectSensitiveFieldsCheck.IsChecked = _settings.ProtectSensitiveFields;
        ClipboardEnabledCheck.IsChecked = _settings.ClipboardEnabled;
        SelectByTag(ClipboardRetentionBox, _settings.ClipboardRetentionDays.ToString());
        SelectByTag(ClipboardMaxItemsBox, _settings.ClipboardMaxItems.ToString());
        ExcludeSensitiveCheck.IsChecked = _settings.ExcludeSensitiveFromClipboard;
        ClipboardEncryptedCheck.IsChecked = _settings.ClipboardEncrypted;
        AiEnabledCheck.IsChecked = _settings.AiEnabled;
        SelectByTag(AiProviderBox, _settings.AiProvider);
        SelectByTag(AiToneBox, _settings.AiTone);
        AiTranslateCheck.IsChecked = _settings.AiTranslateEnabled;
        ShortcutAiBox.Text = _settings.AiShortcut;
        ShortcutClipboardBox.Text = _settings.ClipboardShortcut;
        ShortcutEmojiBox.Text = _settings.EmojiPickerShortcut;
        // Milestone 7 — voice typing.
        VoiceEnabledCheck.IsChecked = _settings.VoiceEnabled;
        SelectByTag(VoiceLanguageBox, _settings.VoiceLanguage);
        SelectByTag(VoiceBackendBox, _settings.VoiceBackend);
        SelectByTag(VoiceMinConfidenceBox, _settings.VoiceMinConfidencePercent.ToString());
        VoicePushToTalkCheck.IsChecked = _settings.VoicePushToTalk;
        VoiceShortcutBox.Text = _settings.VoiceShortcut;
        ShortcutVoiceBox.Text = _settings.VoiceShortcut;
        VoiceStatusText.Text = VoiceService.DescribeBackend(_settings.VoiceBackend, _settings.VoiceLanguage);
        VoicePackStatusText.Text = "Speech pack not checked yet — press 'Check speech pack' to ask Windows which recognisers are installed.";
        SnippetsEnabledCheck.IsChecked = _settings.SnippetsEnabled;
        BengaliSmartPunctuationCheck.IsChecked = _settings.BengaliSmartPunctuation;
        SelectByTag(SuggestionBarOpacityBox, _settings.SuggestionBarOpacity.ToString());
        ValidateShortcuts();
        AiApiKeyStatusText.Text = _settings.AiApiKeySet
            ? "An API key is already saved (encrypted). Enter a new key to replace it."
            : "No API key saved yet.";
        RefreshDictionaryList();
        RefreshHome();
        RefreshStats();
        RefreshUpdateText();
    }

    private void ReadFromUi()
    {
        _settings.Language = SelectedTag(LanguageBox, "bn");
        _settings.PhoneticMode = SelectedTag(PhoneticModeBox, "avro");
        _settings.ShowBothLanguages = ShowBothLanguagesCheck.IsChecked == true;
        _settings.LanguageSwitchShortcut = FirstNonEmpty(ShortcutLanguageBox.Text, KeyboardShortcutBox.Text, "Ctrl+Space");
        _settings.SuggestionBarSize = SelectedTag(SuggestionBarSizeBox, "Medium");
        _settings.EmojiEnabled = EmojiCheck.IsChecked == true;
        _settings.SmartPunctuation = SmartPunctuationCheck.IsChecked == true;
        _settings.Theme = SelectedTag(ThemeBox, "system");
        _settings.AccentColor = SelectedTag(AccentColorBox, "#0F766E");
        _settings.CustomAccentHex = CustomAccentBox.Text.Trim();
        _settings.FontFamily = SelectedTag(FontFamilyBox, "Segoe UI");
        _settings.FontSize = SelectedTag(FontSizeBox, "Medium");
        _settings.SnippetsEnabled = SnippetsEnabledCheck.IsChecked == true;
        _settings.BengaliSmartPunctuation = BengaliSmartPunctuationCheck.IsChecked == true;
        _settings.SuggestionBarOpacity = SelectedInt(SuggestionBarOpacityBox, 90);
        _settings.PredictionEnabled = PredictionCheck.IsChecked == true;
        _settings.MaxSuggestions = SelectedInt(MaxSuggestionsBox, 5);
        _settings.LearnFromTyping = LearnFromTypingCheck.IsChecked == true;
        _settings.PersonalDictionaryEnabled = PersonalDictionaryEnabledCheck.IsChecked == true;
        _settings.CorrectionEnabled = CorrectionCheck.IsChecked == true;
        _settings.CorrectEnglish = CorrectEnglishCheck.IsChecked == true;
        _settings.CorrectBengali = CorrectBengaliCheck.IsChecked == true;
        _settings.ProtectSensitiveFields = ProtectSensitiveFieldsCheck.IsChecked == true;
        _settings.ClipboardEnabled = ClipboardEnabledCheck.IsChecked == true;
        _settings.ClipboardRetentionDays = SelectedInt(ClipboardRetentionBox, 30);
        _settings.ClipboardMaxItems = SelectedInt(ClipboardMaxItemsBox, 100);
        _settings.ExcludeSensitiveFromClipboard = ExcludeSensitiveCheck.IsChecked == true;
        _settings.ClipboardEncrypted = ClipboardEncryptedCheck.IsChecked == true;
        _settings.AiEnabled = AiEnabledCheck.IsChecked == true;
        _settings.AiProvider = SelectedTag(AiProviderBox, "None");
        _settings.AiTone = SelectedTag(AiToneBox, "Formal");
        _settings.AiTranslateEnabled = AiTranslateCheck.IsChecked == true;
        _settings.AiShortcut = FirstNonEmpty(ShortcutAiBox.Text, "Ctrl+Shift+A");
        _settings.ClipboardShortcut = FirstNonEmpty(ShortcutClipboardBox.Text, "Ctrl+Shift+V");
        _settings.EmojiPickerShortcut = FirstNonEmpty(ShortcutEmojiBox.Text, "Ctrl+Shift+E");
        // Milestone 7 — voice typing. The two shortcut boxes (Voice
        // page and Shortcuts page) are synced like the language
        // switch boxes; the Shortcuts page box wins when both have
        // text, exactly like FirstNonEmpty does for language.
        _settings.VoiceEnabled = VoiceEnabledCheck.IsChecked == true;
        _settings.VoiceLanguage = SelectedTag(VoiceLanguageBox, "bn");
        _settings.VoiceBackend = SelectedTag(VoiceBackendBox, "windows");
        _settings.VoiceMinConfidencePercent = SelectedInt(VoiceMinConfidenceBox, 60);
        _settings.VoicePushToTalk = VoicePushToTalkCheck.IsChecked == true;
        _settings.VoiceShortcut = FirstNonEmpty(ShortcutVoiceBox.Text, VoiceShortcutBox.Text, "Ctrl+Shift+D");
    }

    private static string FirstNonEmpty(params string[] values)
    {
        foreach (var v in values)
            if (!string.IsNullOrWhiteSpace(v)) return v.Trim();
        return values.Length > 0 ? values[values.Length - 1] : "";
    }

    private static void SelectByTag(ComboBox box, string tag)
    {
        foreach (ComboBoxItem item in box.Items)
        {
            if ((string?)item.Tag == tag) { box.SelectedItem = item; return; }
        }
        box.SelectedIndex = 0;
    }

    private static string SelectedTag(ComboBox box, string fallback) =>
        (box.SelectedItem as ComboBoxItem)?.Tag as string ?? fallback;

    private static int SelectedInt(ComboBox box, int fallback)
    {
        var tag = (box.SelectedItem as ComboBoxItem)?.Tag as string;
        return tag is not null && int.TryParse(tag, out var value) ? value : fallback;
    }

    // ----- live change handlers (in-memory; Save persists) -----

    private void Setting_Changed(object sender, RoutedEventArgs e)
    {
        if (_loading) return;
        ReadFromUi();
        ValidateShortcuts();
    }

    // ----- theme / font (Milestone 5) -----

    private void ApplyFontFamily()
    {
        try { FontFamily = new System.Windows.Media.FontFamily(_settings.FontFamily); }
        catch { FontFamily = new System.Windows.Media.FontFamily("Segoe UI"); }
    }

    private void CustomAccentBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading) return;
        var effective = ThemeManager.EffectiveAccent(CustomAccentBox.Text, _settings.AccentColor);
        CustomAccentStatusText.Text = string.IsNullOrWhiteSpace(CustomAccentBox.Text)
            ? "Using the preset accent above."
            : effective == _settings.AccentColor && !string.Equals(CustomAccentBox.Text.Trim(), _settings.AccentColor, StringComparison.OrdinalIgnoreCase)
                ? "That hex does not parse — using the preset accent above."
                : "Custom accent: " + effective;
        _settings.CustomAccentHex = CustomAccentBox.Text.Trim();
        ThemeManager.Apply(_settings.Theme, effective, Application.Current);
    }

    private void FontFamilyBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading) return;
        _settings.FontFamily = SelectedTag(FontFamilyBox, "Segoe UI");
        ApplyFontFamily();
    }

    private void ThemeBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading) return;
        _settings.Theme = SelectedTag(ThemeBox, "system");
        ThemeManager.Apply(_settings.Theme, _settings.AccentColor, Application.Current);
    }

    private void AccentColorBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading) return;
        _settings.AccentColor = SelectedTag(AccentColorBox, "#0F766E");
        ThemeManager.Apply(_settings.Theme, _settings.AccentColor, Application.Current);
    }

    private void KeyboardShortcutBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading || _syncingShortcut) return;
        _syncingShortcut = true;
        ShortcutLanguageBox.Text = KeyboardShortcutBox.Text;
        _syncingShortcut = false;
        ReadFromUi();
    }

    private void ShortcutLanguageBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading || _syncingShortcut) return;
        _syncingShortcut = true;
        KeyboardShortcutBox.Text = ShortcutLanguageBox.Text;
        _syncingShortcut = false;
        ReadFromUi();
        ValidateShortcuts();
    }

    private void SaveButton_Click(object sender, RoutedEventArgs e)
    {
        ReadFromUi();
        _settings.Save();
        RefreshHome();
        RefreshStats();
        StatusText.Text = "Saved.";
    }

    // ----- Home / Statistics / Update refresh -----

    private void RefreshHome()
    {
        HomeLanguageText.Text = "Language: " + (_settings.Language == "bn" ? "Bengali (বাংলা)" : "English")
            + "  •  Phonetic mode: " + _settings.PhoneticMode;
        HomePredictionText.Text = "Prediction: " + OnOff(_settings.PredictionEnabled)
            + "  •  Max suggestions: " + _settings.MaxSuggestions;
        HomeCorrectionText.Text = "Correction: " + OnOff(_settings.CorrectionEnabled)
            + "  •  English: " + OnOff(_settings.CorrectEnglish)
            + "  •  Bengali: " + OnOff(_settings.CorrectBengali);
        HomeThemeText.Text = "Theme: " + _settings.Theme + "  •  Font size: " + _settings.FontSize;
        HomeAiText.Text = "AI assistant: " + OnOff(_settings.AiEnabled)
            + "  •  Provider: " + _settings.AiProvider + "  •  Tone: " + _settings.AiTone;
        HomeClipboardText.Text = "Clipboard: " + OnOff(_settings.ClipboardEnabled)
            + "  •  " + _clipboard.Count + " item(s) stored"
            + "  •  Keeps up to " + _settings.ClipboardMaxItems + " items for "
            + _settings.ClipboardRetentionDays + " days";
        // Milestone 7 — voice typing (honest: live microphone
        // recognition has not been tested in this build).
        HomeVoiceText.Text = "Voice typing: " + OnOff(_settings.VoiceEnabled)
            + "  •  Language: " + (_settings.VoiceLanguage == "auto" ? "Auto (follows typing)" : _settings.VoiceLanguage == "bn" ? "Bengali (বাংলা)" : "English")
            + "  •  Shortcut: " + _settings.VoiceShortcut
            + (_settings.VoiceEnabled ? "  •  Not yet tested live — see the Voice page." : "");
    }

    private static string OnOff(bool value) => value ? "on" : "off";

    private void RefreshStats()
    {
        // Milestone 5: the live source is statistics.json, written
        // by the TSF service as typing happens. The settings fields
        // are only the fallback for a fresh install with no file yet
        // (then every counter is 0, as it should be).
        _statsStore.Load();
        var words = _statsStore["words_typed"] > 0 ? _statsStore["words_typed"] : _settings.WordsTyped;
        var corrections = _statsStore["corrections_made"] > 0 ? _statsStore["corrections_made"] : _settings.CorrectionsMade;
        var predictions = _statsStore["predictions_accepted"] > 0 ? _statsStore["predictions_accepted"] : _settings.PredictionsAccepted;
        StatsWordsText.Text = "Words typed: " + words + " so far";
        StatsCorrectionsText.Text = "Corrections made: " + corrections + " so far";
        StatsPredictionsText.Text = "Predictions accepted: " + predictions + " so far";
        StatsSuggestionsText.Text = "Suggestions shown: " + _statsStore["suggestions_shown"] + " so far";
        StatsSnippetsText.Text = "Snippets expanded: " + _statsStore["snippets_expanded"] + " so far";
        StatsClipboardText.Text = "Clipboard items saved: " + _statsStore["clipboard_items_saved"] + " so far";
        StatsAiText.Text = "AI runs: " + _statsStore["ai_runs"] + " so far";
        StatsLearnedText.Text = "Words learned: " + _statsStore["words_learned"] + " so far";
    }

    private void RefreshUpdateText()
    {
        LastUpdateText.Text = string.IsNullOrWhiteSpace(_settings.LastUpdateCheck)
            ? "Last checked: never"
            : "Last checked: " + _settings.LastUpdateCheck;
    }

    private void ResetStatsButton_Click(object sender, RoutedEventArgs e)
    {
        _statsStore.Clear();
        _settings.WordsTyped = 0;
        _settings.CorrectionsMade = 0;
        _settings.PredictionsAccepted = 0;
        _settings.SuggestionsShown = 0;
        _settings.SnippetsExpanded = 0;
        _settings.ClipboardItemsSaved = 0;
        _settings.AiRuns = 0;
        _settings.WordsLearned = 0;
        _settings.Save();
        RefreshStats();
        StatusText.Text = "Statistics reset.";
    }

    private void ClearDataButton_Click(object sender, RoutedEventArgs e)
    {
        // Data deletion, as promised on the Statistics page:
        // statistics + personal dictionary (learned words). The
        // clipboard history has its own Clear button; settings are
        // not touched (use Export/Import to move them instead).
        _statsStore.Clear();
        _settings.WordsTyped = 0;
        _settings.CorrectionsMade = 0;
        _settings.PredictionsAccepted = 0;
        _settings.SuggestionsShown = 0;
        _settings.SnippetsExpanded = 0;
        _settings.ClipboardItemsSaved = 0;
        _settings.AiRuns = 0;
        _settings.WordsLearned = 0;
        _settings.PersonalDictionary.Clear();
        _settings.Save();
        RefreshDictionaryList();
        RefreshStats();
        StatusText.Text = "Your statistics and personal dictionary were deleted.";
    }

    // ----- shortcuts validation (Milestone 5) -----

    private void ValidateShortcuts()
    {
        var error = ShortcutValidator.ValidateAll(new[]
        {
            ("Language switch", FirstNonEmpty(ShortcutLanguageBox.Text, "Ctrl+Space")),
            ("AI assistant", FirstNonEmpty(ShortcutAiBox.Text, "Ctrl+Shift+A")),
            ("Clipboard history", FirstNonEmpty(ShortcutClipboardBox.Text, "Ctrl+Shift+V")),
            ("Emoji picker", FirstNonEmpty(ShortcutEmojiBox.Text, "Ctrl+Shift+E")),
            ("Voice typing", FirstNonEmpty(ShortcutVoiceBox.Text, VoiceShortcutBox.Text, "Ctrl+Shift+D")),
        });
        ShortcutStatusText.Text = error is null
            ? "All shortcuts look good."
            : "Shortcut problem: " + error;
    }

    // Milestone 7 — voice shortcut boxes (Voice page and Shortcuts
    // page), synced like the language switch boxes. A bad voice
    // setting is also flagged here through ValidateVoiceSettings.
    private void VoiceShortcutBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading || _syncingShortcut) return;
        _syncingShortcut = true;
        ShortcutVoiceBox.Text = VoiceShortcutBox.Text;
        _syncingShortcut = false;
        ReadFromUi();
        ValidateShortcuts();
    }

    private void ShortcutVoiceBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading || _syncingShortcut) return;
        _syncingShortcut = true;
        VoiceShortcutBox.Text = ShortcutVoiceBox.Text;
        _syncingShortcut = false;
        ReadFromUi();
        ValidateShortcuts();
    }

    private void VoiceCheckPackButton_Click(object sender, RoutedEventArgs e)
    {
        // Real check, not a meter: asks SAPI which recogniser
        // tokens are installed for the selected voice language.
        // "Auto" follows the typing language, so check that one.
        var language = _settings.VoiceLanguage == "auto" ? _settings.Language : _settings.VoiceLanguage;
        var (available, message) = VoiceService.CheckSpeechPack(language);
        VoicePackStatusText.Text = (available ? "Installed: " : "Not installed: ") + message;
        StatusText.Text = available ? "Speech pack found." : "Speech pack missing — see the Voice page.";
    }

    private void ShortcutClipboardBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading) return;
        ReadFromUi();
        ValidateShortcuts();
    }

    private void ShortcutEmojiBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading) return;
        ReadFromUi();
        ValidateShortcuts();
    }

    private void CheckUpdateButton_Click(object sender, RoutedEventArgs e)
    {
        _settings.LastUpdateCheck = DateTime.Now.ToString("yyyy-MM-dd HH:mm");
        _settings.Save();
        RefreshUpdateText();
        StatusText.Text = "Checked just now — update packages ship in Phase 10.";
    }

    // ----- AI API key (DPAPI) -----

    private void SaveAiKeyButton_Click(object sender, RoutedEventArgs e)
    {
        var key = AiApiKeyBox.Password;
        if (string.IsNullOrWhiteSpace(key))
        {
            AiApiKeyStatusText.Text = "Enter an API key first.";
            return;
        }
        var protectedBytes = Dpapi.ProtectString(key);
        if (protectedBytes is null)
        {
            // DPAPI failed: store NOTHING, in plain text or otherwise.
            StatusText.Text = "Could not encrypt the API key (Windows DPAPI failed). Nothing was saved.";
            AiApiKeyStatusText.Text = "Encryption failed — no key was saved. Try again, or leave the AI assistant disabled.";
            return;
        }
        try
        {
            var dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "KeyFlow");
            Directory.CreateDirectory(dir);
            File.WriteAllBytes(Path.Combine(dir, "ai_key.bin"), protectedBytes);
        }
        catch (Exception ex)
        {
            StatusText.Text = "Could not save the API key file: " + ex.Message;
            AiApiKeyStatusText.Text = "Save failed — no key was stored.";
            return;
        }
        AiApiKeyBox.Clear();
        _settings.AiApiKeySet = true;
        _settings.Save();
        AiApiKeyStatusText.Text = "API key saved (encrypted with Windows DPAPI).";
        StatusText.Text = "API key saved.";
    }

    // ----- Personal dictionary -----

    private void RefreshDictionaryList()
    {
        DictionaryList.ItemsSource = null;
        DictionaryList.ItemsSource = _settings.PersonalDictionary.ToList();
    }

    private void AddWordButton_Click(object sender, RoutedEventArgs e)
    {
        var word = NewWordBox.Text.Trim();
        if (word.Length == 0) return;
        if (_settings.PersonalDictionary.Any(w => string.Equals(w, word, StringComparison.OrdinalIgnoreCase)))
        {
            StatusText.Text = "That word is already in your dictionary.";
            return;
        }
        _settings.PersonalDictionary.Add(word);
        _settings.Save();
        NewWordBox.Clear();
        RefreshDictionaryList();
        StatusText.Text = "Word added.";
    }

    private void RemoveWordButton_Click(object sender, RoutedEventArgs e)
    {
        if (DictionaryList.SelectedItem is not string word) return;
        _settings.PersonalDictionary.Remove(word);
        _settings.Save();
        RefreshDictionaryList();
        StatusText.Text = "Word removed.";
    }

    private void ClearDictionaryButton_Click(object sender, RoutedEventArgs e)
    {
        _settings.PersonalDictionary.Clear();
        _settings.Save();
        RefreshDictionaryList();
        StatusText.Text = "Dictionary cleared.";
    }

    private void ExportDictionaryButton_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new SaveFileDialog
        {
            FileName = "keyflow-dictionary.txt",
            Filter = "Text files (*.txt)|*.txt|All files (*.*)|*.*"
        };
        if (dialog.ShowDialog() != true) return;
        try
        {
            File.WriteAllLines(dialog.FileName, _settings.PersonalDictionary);
            StatusText.Text = "Dictionary exported.";
        }
        catch (Exception ex)
        {
            StatusText.Text = "Export failed: " + ex.Message;
        }
    }

    private void ImportDictionaryButton_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new OpenFileDialog
        {
            Filter = "Text files (*.txt)|*.txt|All files (*.*)|*.*"
        };
        if (dialog.ShowDialog() != true) return;
        try
        {
            var added = 0;
            foreach (var line in File.ReadAllLines(dialog.FileName))
            {
                var word = line.Trim();
                if (word.Length == 0) continue;
                if (_settings.PersonalDictionary.Any(w => string.Equals(w, word, StringComparison.OrdinalIgnoreCase))) continue;
                _settings.PersonalDictionary.Add(word);
                added++;
            }
            _settings.Save();
            RefreshDictionaryList();
            StatusText.Text = "Imported " + added + " word(s).";
        }
        catch (Exception ex)
        {
            StatusText.Text = "Import failed: " + ex.Message;
        }
    }

    // ----- Clipboard history (Milestone 4: real store, wired up) -----

    private void RefreshClipboardList()
    {
        var query = ClipboardSearchBox.Text;
        var items = string.IsNullOrWhiteSpace(query)
            ? _clipboard.Items()
            : _clipboard.Search(query);
        ClipboardList.ItemsSource = items
            .Select(i => (i.Pinned ? "[Pinned] " : "") + i.Text + "  [" + i.Kind + " · " + i.Category + "]")
            .ToList();
        ClipboardStatusText.Text = items.Count == 0
            ? "No clipboard items yet. Items you copy will appear here once live clipboard monitoring arrives (Phase 6 follow-up)."
            : items.Count + " item(s) shown.";
        RefreshHome();
    }

    private long? SelectedClipboardId()
    {
        var index = ClipboardList.SelectedIndex;
        if (index < 0) return null;
        var query = ClipboardSearchBox.Text;
        var items = string.IsNullOrWhiteSpace(query)
            ? _clipboard.Items()
            : _clipboard.Search(query);
        return index < items.Count ? items[index].Id : null;
    }

    private void ClipboardSearchBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading) return;
        RefreshClipboardList();
    }

    private void ClipboardPinButton_Click(object sender, RoutedEventArgs e)
    {
        var id = SelectedClipboardId();
        if (id is null) { StatusText.Text = "Select a clipboard item first."; return; }
        var item = _clipboard.Items().FirstOrDefault(i => i.Id == id.Value);
        if (item is null) return;
        _clipboard.Pin(id.Value, !item.Pinned);
        RefreshClipboardList();
        StatusText.Text = item.Pinned ? "Item unpinned." : "Item pinned.";
    }

    private void ClipboardDeleteButton_Click(object sender, RoutedEventArgs e)
    {
        var id = SelectedClipboardId();
        if (id is null) { StatusText.Text = "Select a clipboard item first."; return; }
        _clipboard.Delete(id.Value);
        RefreshClipboardList();
        StatusText.Text = "Item deleted.";
    }

    private void ClipboardClearButton_Click(object sender, RoutedEventArgs e)
    {
        _clipboard.ClearAll();
        RefreshClipboardList();
        StatusText.Text = "Clipboard history cleared.";
    }

    private void ClipboardRefreshButton_Click(object sender, RoutedEventArgs e)
    {
        RefreshClipboardList();
        StatusText.Text = "Clipboard list refreshed.";
    }

    // ----- Emoji & Unicode pickers (Milestone 5) -----

    private void RefreshEmojiList()
    {
        var results = EmojiData.Search(EmojiSearchBox.Text);
        EmojiList.ItemsSource = results
            .Select(e => e.Char + "  " + e.Name).ToList();
    }

    private void EmojiSearchBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading) return;
        RefreshEmojiList();
    }

    private void EmojiCopyButton_Click(object sender, RoutedEventArgs e)
    {
        var results = EmojiData.Search(EmojiSearchBox.Text);
        var index = EmojiList.SelectedIndex;
        if (index < 0 || index >= results.Count)
        {
            StatusText.Text = "Select an emoji or symbol first.";
            return;
        }
        Clipboard.SetText(results[index].Char);
        StatusText.Text = "Copied " + results[index].Char + " to the clipboard.";
    }

    private void UnicodeSearchBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (_loading) return;
        var found = EmojiData.LookupUnicode(UnicodeSearchBox.Text);
        UnicodeResultText.Text = found.Length == 0
            ? "No match yet — try a codepoint (U+0985) or a name (pound)."
            : "Found: " + found + "  (" + UnicodeSearchBox.Text.Trim() + ")";
    }

    private void UnicodeCopyButton_Click(object sender, RoutedEventArgs e)
    {
        var found = EmojiData.LookupUnicode(UnicodeSearchBox.Text);
        if (found.Length == 0)
        {
            StatusText.Text = "Nothing to copy — search for a character first.";
            return;
        }
        Clipboard.SetText(found);
        StatusText.Text = "Copied " + found + " to the clipboard.";
    }

    // ----- Snippets & phrases (Milestone 5) -----

    private void RefreshSnippetsList()
    {
        SnippetList.ItemsSource = _snippets.Snippets
            .Select(s => s.Trigger + "  →  " + s.Expansion).ToList();
        PhraseList.ItemsSource = _snippets.Phrases
            .Select(p => "[" + p.Category + "]  " + p.Text).ToList();
    }

    private void AddSnippetButton_Click(object sender, RoutedEventArgs e)
    {
        if (!_snippets.AddSnippet(SnippetTriggerBox.Text, SnippetExpansionBox.Text))
        {
            StatusText.Text = "Could not add — enter a trigger and an expansion, and use a trigger that is not already listed.";
            return;
        }
        SnippetTriggerBox.Clear();
        SnippetExpansionBox.Clear();
        RefreshSnippetsList();
        StatusText.Text = "Snippet added.";
    }

    private void RemoveSnippetButton_Click(object sender, RoutedEventArgs e)
    {
        if (SnippetList.SelectedItem is not string item) { StatusText.Text = "Select a snippet first."; return; }
        var trigger = item.Split(new[] { "  →  " }, StringSplitOptions.None)[0];
        _snippets.RemoveSnippet(trigger);
        RefreshSnippetsList();
        StatusText.Text = "Snippet removed.";
    }

    private void AddPhraseButton_Click(object sender, RoutedEventArgs e)
    {
        if (string.IsNullOrWhiteSpace(PhraseCategoryBox.Text) ||
            string.IsNullOrWhiteSpace(PhraseTextBox.Text))
        {
            StatusText.Text = "Enter a category and a phrase first.";
            return;
        }
        _snippets.AddPhrase(PhraseCategoryBox.Text, PhraseTextBox.Text);
        PhraseCategoryBox.Clear();
        PhraseTextBox.Clear();
        RefreshSnippetsList();
        StatusText.Text = "Phrase added.";
    }

    private void RemovePhraseButton_Click(object sender, RoutedEventArgs e)
    {
        if (PhraseList.SelectedItem is not string item) { StatusText.Text = "Select a phrase first."; return; }
        var text = item.Contains("]  ") ? item[(item.IndexOf("]  ", StringComparison.Ordinal) + 3)..] : item;
        _snippets.RemovePhrase(text);
        RefreshSnippetsList();
        StatusText.Text = "Phrase removed.";
    }

    private void CopyPhraseButton_Click(object sender, RoutedEventArgs e)
    {
        if (PhraseList.SelectedItem is not string item)
        {
            StatusText.Text = "Select a phrase first.";
            return;
        }
        var text = item.Contains("]  ") ? item[(item.IndexOf("]  ", StringComparison.Ordinal) + 3)..] : item;
        Clipboard.SetText(text);
        StatusText.Text = "Phrase copied to the clipboard.";
    }

    // ----- AI assistant test panel (Milestone 4: offline only) -----

    private void AiRunOfflineButton_Click(object sender, RoutedEventArgs e)
    {
        var input = AiTestInputBox.Text;
        if (string.IsNullOrWhiteSpace(input))
        {
            AiTestResultText.Text = "Type some text above first.";
            return;
        }
        var action = (AiTestActionBox.SelectedItem as ComboBoxItem)?.Tag as string ?? "grammar";
        var direction = action == "translate_en_bn" ? "en_to_bn" : "bn_to_en";
        var mapped = action switch
        {
            "translate_bn_en" or "translate_en_bn" => "translate",
            _ => action,
        };
        try
        {
            var result = _ai.RunOffline(mapped, input, _settings.AiTone, direction);
            AiTestResultText.Text = result.Output;
            AiDisclosureText.Text = result.Disclosure
                + (result.Untranslated.Count > 0
                    ? " Words left untranslated: " + string.Join(", ", result.Untranslated) + "."
                    : "");
        }
        catch (Exception ex)
        {
            AiTestResultText.Text = "Could not run: " + ex.Message;
        }
    }

    private void AiPrepareExternalButton_Click(object sender, RoutedEventArgs e)
    {
        var input = AiTestInputBox.Text;
        if (string.IsNullOrWhiteSpace(input))
        {
            AiDisclosureText.Text = "Type some text above first.";
            return;
        }
        var action = (AiTestActionBox.SelectedItem as ComboBoxItem)?.Tag as string ?? "grammar";
        try
        {
            _pendingExternal = _ai.PrepareExternal(action, input);
            AiDisclosureText.Text = _pendingExternal.Disclosure
                + " Press Approve to confirm — nothing will be sent in this build.";
            AiTestResultText.Text = "External request prepared (not sent).";
        }
        catch (Exception ex)
        {
            AiDisclosureText.Text = "Cannot prepare an external request: " + ex.Message
                + " Pick a provider and save an API key first.";
        }
    }

    private void AiApproveExternalButton_Click(object sender, RoutedEventArgs e)
    {
        if (_pendingExternal is null)
        {
            AiDisclosureText.Text = "Prepare an external request first.";
            return;
        }
        _pendingExternal.Approved = true;
        var result = _ai.Approve(_pendingExternal);
        AiDisclosureText.Text = result.Disclosure;
        // Milestone 6: approval no longer ends here — the approved
        // request can now actually be sent from the assistant
        // panel (global shortcut). The test panel itself still
        // sends nothing; use the panel to send.
        AiTestResultText.Text = "External request approved. Open the assistant panel to send it, or use the offline result above.";
        _pendingExternal = null;
    }
}
