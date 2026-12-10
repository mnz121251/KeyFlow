using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// AI writing assistant — C# twin of src/tsf/AiAssistant.cpp and
// src/common/ai/ai_assistant.py. Same offline transforms, same
// built-in dictionaries, same external-request gate. A change must
// be made in all three and re-verified.
//
// Two modes, and the difference is the whole point of this module:
//   * OFFLINE (default, and the only mode that runs in this
//     milestone): local, rule-based transforms only. No network
//     call, no API key needed, nothing leaves the machine.
//   * EXTERNAL (prepared, never sent in this milestone): when the
//     user has enabled the assistant, picked a provider and saved
//     an API key (DPAPI — see Dpapi.cs), PrepareExternal() builds
//     the request (endpoint + payload shape, key redacted) and
//     returns a pending request with an explicit disclosure. The
//     text is sent ONLY after the user approves that exact request
//     in the UI, and the actual HTTP client is a Phase 7 step.
//     Approve() therefore returns Sent=false and says so — it
//     never pretends a call happened. Milestone 6 (Phase 7): the
//     HTTP client now exists in AiHttpClient.cs, and
//     AiService.SendApprovedAsync uses it — but only for a request
//     the user has explicitly approved. There is still no
//     HttpClient in THIS file; it lives in AiHttpClient.cs.
public sealed record AiResult(
    string Output,
    string Mode, // "offline" | "pending_external"
    string Disclosure,
    bool RequiresApproval,
    string Provider,
    List<string> Untranslated,
    bool Sent);

// A request that WOULD be sent to an AI provider. Built by
// PrepareExternal, sent only after explicit user approval — and the
// HTTP client itself is Phase 7, so even an approved request is
// NOT sent by this milestone's code (see AiService.Approve).
public sealed class PendingExternalRequest
{
    public string Action { get; set; } = "";
    public string Text { get; set; } = "";
    public string Provider { get; set; } = "";
    public string Endpoint { get; set; } = "";
    public bool ApiKeyIncluded { get; set; } // always false
    public string Disclosure { get; set; } = "";
    public bool Approved { get; set; }
    public bool Sent { get; set; }
}

public static class OfflineAi
{
    private static readonly Dictionary<string, string> BnToEn = new(StringComparer.OrdinalIgnoreCase)
    {
        ["ami"] = "I", ["tumi"] = "you", ["se"] = "he", ["eta"] = "this",
        ["ota"] = "that", ["bhalo"] = "good", ["kemon"] = "how",
        ["acho"] = "are", ["dhaka"] = "Dhaka", ["bangla"] = "Bengali",
        ["shomoy"] = "time", ["din"] = "day", ["rat"] = "night",
        ["khabar"] = "food", ["pani"] = "water", ["boi"] = "book",
        ["bari"] = "home", ["kaj"] = "work", ["shokal"] = "morning",
        ["aj"] = "today", ["kal"] = "tomorrow", ["bhalobasha"] = "love",
        ["mon"] = "mind", ["shobai"] = "everyone", ["dhonnobad"] = "thank you",
    };

    private static readonly Dictionary<string, string> EnToBn = new(StringComparer.OrdinalIgnoreCase)
    {
        ["i"] = "আমি", ["you"] = "তুমি", ["he"] = "সে", ["this"] = "এটা",
        ["that"] = "ওটা", ["good"] = "ভালো", ["how"] = "কেমন",
        ["are"] = "আছো", ["dhaka"] = "ঢাকা", ["bengali"] = "বাংলা",
        ["time"] = "সময়", ["day"] = "দিন", ["night"] = "রাত",
        ["food"] = "খাবার", ["water"] = "পানি", ["book"] = "বই",
        ["home"] = "বাড়ি", ["work"] = "কাজ", ["morning"] = "সকাল",
        ["today"] = "আজ", ["tomorrow"] = "কাল", ["love"] = "ভালোবাসা",
        ["mind"] = "মন", ["everyone"] = "সবাই", ["thank"] = "ধন্যবাদ",
    };

    // Small roman -> Bengali script map for the settings app's
    // Bengali grammar fix (the full Avro rule table lives in the
    // TSF phonetic engine; this map covers the common words only).
    private static readonly Dictionary<string, string> BnScript = new(StringComparer.OrdinalIgnoreCase)
    {
        ["ami"] = "আমি", ["tumi"] = "তুমি", ["bhalo"] = "ভালো",
        ["kemon"] = "কেমন", ["acho"] = "আছো", ["bangla"] = "বাংলা",
        ["dhaka"] = "ঢাকা", ["shomoy"] = "সময়", ["din"] = "দিন",
        ["rat"] = "রাত", ["khabar"] = "খাবার", ["pani"] = "পানি",
        ["boi"] = "বই", ["bari"] = "বাড়ি", ["kaj"] = "কাজ",
        ["shokal"] = "সকাল", ["aj"] = "আজ", ["kal"] = "কাল",
        ["mon"] = "মন", ["shobai"] = "সবাই", ["dhonnobad"] = "ধন্যবাদ",
    };

    private static readonly Dictionary<string, string> EnCorrections = new(StringComparer.OrdinalIgnoreCase)
    {
        ["teh"] = "the", ["tiem"] = "time", ["recieve"] = "receive",
        ["adress"] = "address", ["seperate"] = "separate",
        ["occured"] = "occurred", ["taim"] = "time",
    };

    private static readonly Dictionary<string, string> Contractions = new(StringComparer.OrdinalIgnoreCase)
    {
        ["don't"] = "do not", ["can't"] = "cannot", ["won't"] = "will not",
        ["i'm"] = "I am", ["it's"] = "it is", ["you're"] = "you are",
        ["we're"] = "we are", ["that's"] = "that is", ["isn't"] = "is not",
        ["aren't"] = "are not", ["didn't"] = "did not",
    };

    private static readonly Dictionary<string, string> Expansions = new(StringComparer.OrdinalIgnoreCase)
    {
        ["do not"] = "don't", ["cannot"] = "can't", ["will not"] = "won't",
        ["I am"] = "I'm", ["it is"] = "it's", ["you are"] = "you're",
        ["we are"] = "we're", ["that is"] = "that's", ["is not"] = "isn't",
        ["are not"] = "aren't", ["did not"] = "didn't",
    };

    private static readonly Dictionary<string, string> Academic = new(StringComparer.OrdinalIgnoreCase)
    {
        ["good"] = "beneficial", ["bad"] = "detrimental", ["big"] = "substantial",
        ["help"] = "facilitate", ["show"] = "demonstrate", ["get"] = "obtain",
        ["use"] = "utilise", ["make"] = "produce", ["hard"] = "challenging",
    };

    private static readonly HashSet<string> Fillers = new(StringComparer.OrdinalIgnoreCase)
        { "very", "really", "just", "actually", "basically", "literally", "quite", "simply" };

    private static AiResult Offline(string output, string disclosure, string provider,
                                    List<string>? untranslated = null) =>
        new(output, "offline", disclosure, false, provider, untranslated ?? new List<string>(), false);

    private static string CapitalizeSentences(string text)
    {
        var chars = text.ToCharArray();
        var cap = true;
        for (var i = 0; i < chars.Length; i++)
        {
            if (cap && char.IsLetter(chars[i])) { chars[i] = char.ToUpper(chars[i]); cap = false; }
            if (chars[i] == '.' || chars[i] == '!' || chars[i] == '?') cap = true;
        }
        return new string(chars);
    }

    private static string ReplaceWords(string text, Dictionary<string, string> mapping)
    {
        // Multi-word keys first ("do not" -> "don't"), longest first.
        foreach (var (key, repl) in mapping.Where(kv => kv.Key.Contains(' '))
                                           .OrderByDescending(kv => kv.Key.Length))
        {
            text = Regex.Replace(text, @"\b" + Regex.Escape(key) + @"\b",
                m => char.IsUpper(m.Value[0])
                    ? char.ToUpper(repl[0]) + repl[1..]
                    : repl,
                RegexOptions.IgnoreCase);
        }
        return Regex.Replace(text, @"[A-Za-z']+", m =>
        {
            if (!mapping.TryGetValue(m.Value, out var repl)) return m.Value;
            return char.IsUpper(m.Value[0]) ? char.ToUpper(repl[0]) + repl[1..] : repl;
        });
    }

    public static AiResult GrammarFix(string text, string lang, string provider)
    {
        text = (text ?? "").Trim();
        if (text.Length == 0)
            return Offline("", "Fixed locally. Nothing was sent anywhere.", provider);
        if (lang == "bn")
        {
            // Roman Bengali is transliterated word by word from the
            // same small dictionary the C++/Python twins use for
            // their full Avro rules; words outside it are left as-is
            // and listed as untranslated (the full rule table lives
            // in the keyboard service, not the settings app).
            // Bengali script input is returned unchanged.
            if (text.Any(c => c >= 0x0980 && c <= 0x09FF))
                return Offline(text, "Fixed locally. Nothing was sent anywhere.", provider);
            var untranslated = new List<string>();
            var words = text.Split(' ', StringSplitOptions.RemoveEmptyEntries)
                .Select(word =>
                {
                    if (BnScript.TryGetValue(word.ToLowerInvariant(), out var bn)) return bn;
                    untranslated.Add(word);
                    return word;
                });
            return Offline(string.Join(" ", words),
                "Fixed locally. Nothing was sent anywhere.", provider, untranslated);
        }
        var corrected = ReplaceWords(text, EnCorrections);
        corrected = Regex.Replace(corrected, @"\bi\b", "I");
        corrected = Regex.Replace(corrected, @"\s+", " ");
        corrected = CapitalizeSentences(corrected.Trim());
        if (corrected.Length > 0)
        {
            char last = corrected[corrected.Length - 1];
            if (last != '.' && last != '!' && last != '?') corrected += ".";
        }
        return Offline(corrected, "Fixed locally. Nothing was sent anywhere.", provider);
    }

    public static AiResult Rewrite(string text, string tone, string provider)
    {
        text = (text ?? "").Trim();
        var output = tone switch
        {
            "Formal" => CapitalizeSentences(ReplaceWords(text, Contractions)),
            "Casual" => ReplaceWords(text, Expansions),
            "Academic" => CapitalizeSentences(ReplaceWords(ReplaceWords(text, Contractions), Academic)),
            "Concise" => Regex.Replace(
                string.Join(" ", text.Split(' ', StringSplitOptions.RemoveEmptyEntries)
                                     .Where(w => !Fillers.Contains(w.TrimEnd('.', ',', '!', '?')))),
                @"\s+", " ").Trim(),
            _ => throw new ArgumentException("unknown tone", nameof(tone)),
        };
        return Offline(output, "Rewritten locally. Nothing was sent anywhere.", provider);
    }

    public static AiResult Summarise(string text, string provider)
    {
        text = (text ?? "").Trim();
        var end = text.IndexOfAny(new[] { '.', '!', '?' });
        var first = end >= 0 ? text[..(end + 1)] : text;
        if (first.Length > 200) first = first[..197].TrimEnd() + "...";
        return Offline(first, "Summarised locally. Nothing was sent anywhere.", provider);
    }

    public static AiResult Expand(string text, string provider)
    {
        text = (text ?? "").Trim();
        var sentences = Regex.Split(text, @"(?<=[.!?])\s+")
                             .Where(s => !string.IsNullOrWhiteSpace(s)).ToList();
        var parts = sentences.Select(s =>
        {
            var core = s.TrimEnd('.', '!', '?');
            var restated = core.Length > 0 ? char.ToLower(core[0]) + core[1..] : core;
            return s + " — that is, " + restated + ".";
        });
        return Offline(string.Join(" ", parts),
            "Expanded locally by restating each sentence. This is an offline fallback, not a language model.",
            provider);
    }

    public static AiResult Translate(string text, string direction, string provider)
    {
        if (direction != "bn_to_en" && direction != "en_to_bn")
            throw new ArgumentException("direction must be 'bn_to_en' or 'en_to_bn'", nameof(direction));
        var table = direction == "bn_to_en" ? BnToEn : EnToBn;
        var untranslated = new List<string>();
        var words = (text ?? "").Trim().Split(' ', StringSplitOptions.RemoveEmptyEntries)
            .Select(word =>
            {
                var clean = word.Trim('.', ',', '!', '?', ';', ':', '"', '\'', '(', ')');
                if (table.TryGetValue(clean, out var repl)) return repl;
                untranslated.Add(word);
                return word;
            });
        return Offline(string.Join(" ", words),
            "Translated locally from a small dictionary. Nothing was sent anywhere.",
            provider, untranslated);
    }

    public static AiResult DraftReply(string topic, string tone, string provider)
    {
        topic = string.IsNullOrWhiteSpace(topic) ? "your message" : topic.Trim();
        var output = tone switch
        {
            "Casual" => $"Hi,\n\nThanks for your message about {topic}. I will get back to you soon.\n\nBest,",
            "Academic" => $"Dear Sir/Madam,\n\nThank you for your correspondence regarding {topic}. I shall respond in due course.\n\nYours faithfully,",
            "Concise" => $"Re: {topic}\n\nNoted. I will reply soon.",
            _ => $"Dear Sir/Madam,\n\nThank you for your message about {topic}. I will reply shortly.\n\nBest regards,",
        };
        return Offline(output, "Drafted locally from a template. Nothing was sent anywhere.", provider);
    }

    public static AiResult ExplainWord(string word, string provider)
    {
        word = (word ?? "").Trim().ToLowerInvariant();
        string output;
        if (BnToEn.TryGetValue(word, out var en))
            output = $"{word} — Bengali, means '{en}' in English.";
        else if (EnToBn.TryGetValue(word, out var bn))
            output = $"{word} — English, means '{bn}' in Bengali.";
        else
            output = $"{word} — not in the local dictionary.";
        return Offline(output, "Explained locally. Nothing was sent anywhere.", provider);
    }
}

// Provider-independent AI service: offline transforms run locally;
// external calls are prepared (never sent in this milestone) and
// require explicit approval of the exact request in the UI.
// Milestone 6 (Phase 7): the HTTP client exists now (AiHttpClient),
// so an APPROVED request is actually sent — see SendApprovedAsync.
// Nothing is ever sent without approval, and the key is read from
// DPAPI storage only (GetApiKey), never from settings or logs.
public sealed class AiService
{
    private readonly AppSettings _settings;
    private readonly AiHttpClient _http;

    public AiService(AppSettings settings, AiHttpClient? http = null)
    {
        _settings = settings;
        _http = http ?? new AiHttpClient();
    }

    public string Provider => _settings.AiProvider;

    // Reads the API key from DPAPI storage (%AppData%\KeyFlow\
    // ai_key.bin, written by the settings app's Save button).
    // Returns null when no key is saved or DPAPI fails. The key is
    // never logged, never put in a result object, and only handed
    // to AiHttpClient, which puts it in the Authorization header.
    public static string? GetApiKey()
    {
        try
        {
            var dir = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                "KeyFlow");
            var path = Path.Combine(dir, "ai_key.bin");
            if (!File.Exists(path)) return null;
            return Dpapi.UnprotectString(File.ReadAllBytes(path));
        }
        catch
        {
            return null;
        }
    }

    public static string EndpointFor(string provider) => provider switch
    {
        "OpenAI" => "https://api.openai.com/v1/chat/completions",
        "Gemini" => "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent",
        "Claude" => "https://api.anthropic.com/v1/messages",
        _ => "",
    };

    public AiResult RunOffline(string action, string text, string tone = "Formal",
                               string direction = "bn_to_en")
    {
        if (!_settings.AiEnabled && action != "grammar")
        {
            // The grammar fix is useful even with the assistant
            // switched off (it is pure local correction); every
            // other action honours the enable switch.
            return new AiResult("", "offline",
                "AI assistant is disabled in settings. Enable it to use this action.",
                false, Provider, new List<string>(), false);
        }
        return action switch
        {
            "grammar" => OfflineAi.GrammarFix(text, _settings.Language, Provider),
            "rewrite" => OfflineAi.Rewrite(text, tone, Provider),
            "summarise" => OfflineAi.Summarise(text, Provider),
            "expand" => OfflineAi.Expand(text, Provider),
            "translate" => OfflineAi.Translate(text, direction, Provider),
            "draft" => OfflineAi.DraftReply(text, tone, Provider),
            "explain" => OfflineAi.ExplainWord(text, Provider),
            _ => throw new ArgumentException("unknown action", nameof(action)),
        };
    }

    public PendingExternalRequest PrepareExternal(string action, string text)
    {
        if (_settings.AiProvider == "None")
            throw new InvalidOperationException("No AI provider selected.");
        if (!_settings.AiApiKeySet)
            throw new InvalidOperationException("No API key saved (DPAPI).");
        return new PendingExternalRequest
        {
            Action = action,
            Text = text,
            Provider = _settings.AiProvider,
            Endpoint = EndpointFor(_settings.AiProvider),
            ApiKeyIncluded = false, // the key is never in the request object
            Disclosure = $"This would send the text below to {_settings.AiProvider} " +
                         $"({EndpointFor(_settings.AiProvider)}). The provider's privacy " +
                         "policy would apply. Approve only if you agree.",
            Approved = false,
            Sent = false,
        };
    }

    public AiResult Approve(PendingExternalRequest pending)
    {
        if (!pending.Approved)
            return new AiResult("", "pending_external",
                "Not approved yet. Nothing was sent.", true, Provider,
                new List<string>(), false);
        // Milestone 6 (Phase 7): approval alone still sends
        // nothing synchronously — use SendApprovedAsync for the
        // actual call, so the UI stays responsive and a timeout
        // cannot freeze the settings app. This method keeps its
        // old contract for the offline test panel: it reports that
        // the request is approved and ready to send.
        return new AiResult("", "pending_external",
            "Approved. Use the assistant panel (or Send) to run the call — " +
            "the text is sent only now, to " + Provider + ".",
            false, Provider, new List<string>(), false);
    }

    // Sends an approved request. The gate lives in AiHttpClient:
    // approved=false, no key, or no endpoint all return a failed
    // result with Sent=false and no network call. On failure the
    // caller should fall back to RunOffline — the offline result
    // is always available and is never worse than nothing.
    public async Task<AiResult> SendApprovedAsync(PendingExternalRequest pending,
                                                  CancellationToken cancellationToken = default)
    {
        if (!pending.Approved)
            return new AiResult("", "pending_external",
                "Not approved yet. Nothing was sent.", true, Provider,
                new List<string>(), false);
        var key = GetApiKey();
        var result = await _http.SendAsync(pending.Provider, pending.Endpoint,
                                           pending.Action, pending.Text, key ?? "",
                                           approved: true, cancellationToken);
        if (!result.Success)
            return new AiResult("", "pending_external",
                result.Error + " Falling back to the offline result is available.",
                false, Provider, new List<string>(), result.Sent);
        return new AiResult(result.Output, "pending_external",
            $"Sent to {pending.Provider} and received a reply. " +
            "The provider's privacy policy applied to the sent text.",
            false, Provider, new List<string>(), true);
    }
}
