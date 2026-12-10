using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// Snippets + phrases store for the settings app (C# twin of
// src/tsf/TextExpansion.cpp and src/common/expansion/expansion.py).
//
// Same rules in all three — a change must be made in all three and
// re-verified:
//   * A whole word equal to a trigger (case-insensitive) expands.
//     Partial words are never expanded.
//   * Phrases are a named library (category + text); the user picks
//     one and it is inserted — no automatic expansion.
//   * Persistence is %AppData%\KeyFlow\snippets.json. When the file
//     does not exist yet, the store seeds the same 8 snippets and
//     6 phrases shipped in src/common/expansion/snippets.json and
//     saves them, so the settings app never starts empty.
//   * Nothing here touches the network or the Windows clipboard.
public sealed class SnippetItem
{
    public string Trigger { get; set; } = "";
    public string Expansion { get; set; } = "";
}

public sealed class PhraseItem
{
    public string Category { get; set; } = "";
    public string Text { get; set; } = "";
}

public sealed class SnippetsStore
{
    private readonly string? _path;
    private readonly List<SnippetItem> _snippets = new();
    private readonly List<PhraseItem> _phrases = new();

    public SnippetsStore(string? path = null)
    {
        _path = path ?? DefaultPath;
        if (!Load()) SeedDefaults();
    }

    public static string DefaultPath =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                     "KeyFlow", "snippets.json");

    public List<SnippetItem> Snippets => _snippets.ToList();
    public List<PhraseItem> Phrases => _phrases.ToList();

    public string ExpandTrigger(string trigger)
    {
        if (string.IsNullOrWhiteSpace(trigger)) return "";
        var key = trigger.Trim().ToLowerInvariant();
        return _snippets.FirstOrDefault(s =>
            string.Equals(s.Trigger, key, StringComparison.OrdinalIgnoreCase))
            ?.Expansion ?? "";
    }

    public string ExpandInText(string text)
    {
        if (string.IsNullOrWhiteSpace(text)) return text;
        return string.Join(" ", text.Split(' ')
            .Select(w => { var e = ExpandTrigger(w); return e.Length > 0 ? e : w; }));
    }

    public List<string> PhrasesIn(string category) =>
        _phrases.Where(p => p.Category == category).Select(p => p.Text).ToList();

    public bool AddSnippet(string trigger, string expansion)
    {
        trigger = trigger.Trim().ToLowerInvariant();
        if (trigger.Length == 0 || string.IsNullOrWhiteSpace(expansion)) return false;
        if (_snippets.Any(s => s.Trigger == trigger)) return false;
        _snippets.Add(new SnippetItem { Trigger = trigger, Expansion = expansion.Trim() });
        Save();
        return true;
    }

    public bool RemoveSnippet(string trigger)
    {
        var removed = _snippets.RemoveAll(s => s.Trigger == trigger.Trim().ToLowerInvariant()) > 0;
        if (removed) Save();
        return removed;
    }

    public void AddPhrase(string category, string text)
    {
        if (string.IsNullOrWhiteSpace(category) || string.IsNullOrWhiteSpace(text)) return;
        _phrases.Add(new PhraseItem { Category = category.Trim(), Text = text.Trim() });
        Save();
    }

    public bool RemovePhrase(string text)
    {
        var removed = _phrases.RemoveAll(p => p.Text == text) > 0;
        if (removed) Save();
        return removed;
    }

    public void Save()
    {
        if (_path is null) return;
        Directory.CreateDirectory(Path.GetDirectoryName(_path)!);
        var json = JsonSerializer.Serialize(
            new { snippets = _snippets, phrases = _phrases },
            new JsonSerializerOptions { WriteIndented = true });
        var tmp = _path + ".tmp";
        File.WriteAllText(tmp, json);
        File.Move(tmp, _path, overwrite: true);
    }

    private bool Load()
    {
        if (_path is null || !File.Exists(_path)) return false;
        try
        {
            var doc = JsonSerializer.Deserialize<Dictionary<string, JsonElement>>(
                File.ReadAllText(_path));
            if (doc is null) return false;
            if (doc.TryGetValue("snippets", out var sn))
                _snippets.AddRange(JsonSerializer.Deserialize<List<SnippetItem>>(sn.GetRawText()) ?? new());
            if (doc.TryGetValue("phrases", out var ph))
                _phrases.AddRange(JsonSerializer.Deserialize<List<PhraseItem>>(ph.GetRawText()) ?? new());
            return _snippets.Count > 0 || _phrases.Count > 0;
        }
        catch
        {
            _snippets.Clear();
            _phrases.Clear();
            return false;
        }
    }

    private void SeedDefaults()
    {
        _snippets.AddRange(new[]
        {
            new SnippetItem { Trigger = "brb", Expansion = "be right back" },
            new SnippetItem { Trigger = "omw", Expansion = "on my way" },
            new SnippetItem { Trigger = "ty", Expansion = "thank you" },
            new SnippetItem { Trigger = "tysm", Expansion = "thank you so much" },
            new SnippetItem { Trigger = "addr", Expansion = "Dhaka, Bangladesh" },
            new SnippetItem { Trigger = "sig", Expansion = "Md Minhaz" },
            new SnippetItem { Trigger = "salam", Expansion = "Assalamu Alaikum" },
            new SnippetItem { Trigger = "salamr", Expansion = "Wa Alaikum Assalam" },
        });
        _phrases.AddRange(new[]
        {
            new PhraseItem { Category = "Greeting", Text = "Assalamu Alaikum, how are you?" },
            new PhraseItem { Category = "Greeting", Text = "আসসালামু আলাইকুম, কেমন আছেন?" },
            new PhraseItem { Category = "Email", Text = "Thank you for your email. I will reply soon." },
            new PhraseItem { Category = "Email", Text = "Please let me know if you need anything else." },
            new PhraseItem { Category = "Study", Text = "Could you please explain this again?" },
            new PhraseItem { Category = "Study", Text = "আমি বিষয়টি বুঝতে পারিনি, আবার বুঝিয়ে দেবেন কি?" },
        });
        Save();
    }
}
