using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// Milestone 7 — voice typing status, settings app side.
//
// What this class does (and does not do):
//  * DescribeBackend — the same honest capability text as the
//    portable C++ engine (VoiceTyping.h): what each backend needs
//    and what it will not do. Never claims a live microphone test.
//  * CheckSpeechPack — a REAL check: it asks SAPI which recogniser
//    tokens are installed for a language, through the SAPI
//    automation objects (late-bound COM, no interop assembly).
//    Bengali needs a token with Language=445, English (US) needs
//    Language=409. A missing pack is reported, not worked around.
//  * ValidateVoiceSettings — sanity-checks the voice settings
//    before they are saved (language, backend, confidence range,
//    shortcut shape). It does not start recognition.
// What it never does: there is NO live microphone meter, no test
// recording and no simulated "listening" indicator here. A live
// microphone has never been run against this build (no Windows,
// no microphone in this VM), and the Voice page says so. The
// first real dictation test is the acceptance checklist on a
// Windows 10 PC (tests/acceptance-checklist.md).
public static class VoiceService
{
    public static string DescribeBackend(string backend, string language)
    {
        if (backend == "cloud")
        {
            return "Cloud speech-to-text through the AI provider. Audio is sent only after you approve that exact request in the settings app. Not implemented in this build — the Windows built-in backend is the working path; see docs/VOICE_TYPING.md.";
        }
        // "windows" (and anything unknown — the settings validator
        // only ever stores "windows" or "cloud").
        var text = "Windows built-in speech recognition (SAPI). ";
        text += language == "bn"
            ? "Bengali needs the Bengali speech language pack installed on Windows; English needs the en-US pack. "
            : "English needs the en-US speech language pack installed on Windows. ";
        text += "Works offline where the OS speech engine is installed. If the pack is missing, the backend reports unavailable and dictation stays off — audio is never sent anywhere as a fallback.";
        return text;
    }

    // True when a SAPI recogniser token exists for the language.
    // Returns false (with a message saying why) when SAPI cannot
    // be queried at all — for example on a machine without the
    // speech runtime, or when this code runs outside Windows.
    public static (bool Available, string Message) CheckSpeechPack(string language)
    {
        var attribute = language switch
        {
            "bn" => "Language=445",
            "en" => "Language=409",
            _ => null,
        };
        if (attribute is null)
            return (false, "Unknown voice language — use Bengali, English, or Auto (which follows the typing language).");

        object? category = null;
        object? tokens = null;
        try
        {
            var categoryType = Type.GetTypeFromProgID("SAPI.SpObjectTokenCategory");
            if (categoryType is null)
                return (false, "Speech recognition is not installed on this PC (SAPI is missing). Voice typing cannot start here.");
            category = Activator.CreateInstance(categoryType);
            if (category is null)
                return (false, "Could not start the speech component (SAPI). Voice typing cannot start here.");
            // The recogniser category, then the tokens matching the
            // language attribute. Zero tokens = the pack is missing.
            categoryType.InvokeMember("SetId", System.Reflection.BindingFlags.InvokeMethod, null, category,
                new object[] { @"HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Speech\Recognizers" });
            tokens = categoryType.InvokeMember("EnumerateTokens", System.Reflection.BindingFlags.InvokeMethod, null, category,
                new object[] { attribute, "" });
            var count = (int)Convert.ChangeType(
                tokens!.GetType().InvokeMember("Count", System.Reflection.BindingFlags.GetProperty, null, tokens, null)!,
                typeof(int));
            if (count > 0)
            {
                return (true, language == "bn"
                    ? "Bengali speech recogniser is installed — Bengali dictation can start."
                    : "English (US) speech recogniser is installed — English dictation can start.");
            }
            return (false, language == "bn"
                ? "No Bengali speech recogniser is installed. Install the Bengali speech language pack (Settings > Time & Language > Language > Bengali > Options > Speech) and try again."
                : "No English speech recogniser is installed. Install the English (US) speech language pack and try again.");
        }
        catch (Exception ex)
        {
            // COM on a non-Windows machine, or a broken SAPI
            // install: report it, never pretend the check passed.
            return (false, "Could not check installed speech recognisers: " + ex.Message);
        }
        finally
        {
            if (tokens is not null) Marshal.ReleaseComObject(tokens);
            if (category is not null) Marshal.ReleaseComObject(category);
        }
    }

    // Sanity-checks the voice settings. Returns null when they are
    // fine, otherwise a one-line problem (shown on the Voice page
    // next to the shortcut validation, never saved silently).
    public static string? ValidateVoiceSettings(AppSettings settings)
    {
        if (settings.VoiceLanguage is not ("bn" or "en" or "auto"))
            return "Voice language must be Bengali, English, or Auto.";
        if (settings.VoiceBackend is not ("windows" or "cloud"))
            return "Voice backend must be Windows built-in or Cloud.";
        if (settings.VoiceMinConfidencePercent is < 0 or > 100)
            return "Voice confidence must be between 0% and 100%.";
        if (settings.VoiceBackend == "cloud")
            return "Cloud speech is not implemented in this build — pick the Windows built-in backend for now.";
        return ShortcutValidator.Validate(settings.VoiceShortcut);
    }
}
