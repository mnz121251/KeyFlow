using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// Emoji / symbol / Unicode data for the pickers (C# twin of
// src/common/expansion/emoji.json and src/tsf/TextExpansion.cpp).
// The table is built in here (same entries as the JSON file) so the
// settings app works even if the data file is missing from the
// install folder. Search is a case-insensitive substring over the
// entry name + keywords; an empty query returns the whole list.
// Nothing here touches the network.
public sealed class EmojiEntry
{
    public string Char { get; set; } = "";
    public string Name { get; set; } = "";
    public string[] Keywords { get; set; } = Array.Empty<string>();
}

public sealed class UnicodeEntry
{
    public string Char { get; set; } = "";
    public string Codepoint { get; set; } = "";
    public string Name { get; set; } = "";
}

public static class EmojiData
{
    public static readonly List<EmojiEntry> Entries = new()
    {
        new() { Char = "😊", Name = "smile", Keywords = new[] { "happy", "smile", "joy" } },
        new() { Char = "😂", Name = "laugh", Keywords = new[] { "laugh", "funny", "lol" } },
        new() { Char = "❤️", Name = "heart", Keywords = new[] { "love", "heart", "like" } },
        new() { Char = "👍", Name = "thumbs up", Keywords = new[] { "good", "ok", "agree", "yes" } },
        new() { Char = "👎", Name = "thumbs down", Keywords = new[] { "bad", "no", "disagree" } },
        new() { Char = "🙏", Name = "pray", Keywords = new[] { "pray", "please", "thanks", "dua" } },
        new() { Char = "🔥", Name = "fire", Keywords = new[] { "fire", "hot", "great" } },
        new() { Char = "⭐", Name = "star", Keywords = new[] { "star", "favourite", "good" } },
        new() { Char = "✅", Name = "check", Keywords = new[] { "done", "ok", "correct", "tick" } },
        new() { Char = "❌", Name = "cross", Keywords = new[] { "wrong", "no", "error" } },
        new() { Char = "🤔", Name = "thinking", Keywords = new[] { "think", "hmm", "wonder" } },
        new() { Char = "😢", Name = "sad", Keywords = new[] { "sad", "cry", "sorry" } },
        new() { Char = "😠", Name = "angry", Keywords = new[] { "angry", "mad" } },
        new() { Char = "🎉", Name = "party", Keywords = new[] { "party", "celebrate", "congrats" } },
        new() { Char = "📖", Name = "book", Keywords = new[] { "book", "study", "read" } },
        new() { Char = "✏️", Name = "pencil", Keywords = new[] { "write", "pen", "pencil" } },
        new() { Char = "🕐", Name = "clock", Keywords = new[] { "time", "clock", "late" } },
        new() { Char = "☀️", Name = "sun", Keywords = new[] { "sun", "morning", "day" } },
        new() { Char = "🌙", Name = "moon", Keywords = new[] { "moon", "night", "ramadan" } },
        new() { Char = "🌸", Name = "flower", Keywords = new[] { "flower", "beautiful" } },
        new() { Char = "🐯", Name = "tiger", Keywords = new[] { "tiger", "bangladesh", "sundarban" } },
        new() { Char = "🛺", Name = "rickshaw", Keywords = new[] { "rickshaw", "dhaka", "transport" } },
        new() { Char = "🇧🇩", Name = "flag bangladesh", Keywords = new[] { "bangladesh", "flag", "bd" } },
        new() { Char = "🇬🇧", Name = "flag uk", Keywords = new[] { "uk", "britain", "england", "flag" } },
        new() { Char = "।", Name = "dari (Bengali full stop)", Keywords = new[] { "dari", "bangla", "full stop", "period" } },
        new() { Char = "॥", Name = "double dari", Keywords = new[] { "dari", "bangla", "double" } },
        new() { Char = "৳", Name = "taka", Keywords = new[] { "taka", "money", "bangladesh", "currency" } },
        new() { Char = "₹", Name = "rupee", Keywords = new[] { "rupee", "money", "currency" } },
        new() { Char = "→", Name = "arrow right", Keywords = new[] { "arrow", "right" } },
        new() { Char = "←", Name = "arrow left", Keywords = new[] { "arrow", "left" } },
        new() { Char = "•", Name = "bullet", Keywords = new[] { "bullet", "list", "dot" } },
        new() { Char = "…", Name = "ellipsis", Keywords = new[] { "ellipsis", "dots", "more" } },
        new() { Char = "—", Name = "em dash", Keywords = new[] { "dash", "em dash" } },
        new() { Char = "–", Name = "en dash", Keywords = new[] { "dash", "en dash" } },
        new() { Char = "°", Name = "degree", Keywords = new[] { "degree", "temperature" } },
        new() { Char = "§", Name = "section", Keywords = new[] { "section", "law" } },
        new() { Char = "©", Name = "copyright", Keywords = new[] { "copyright" } },
        new() { Char = "®", Name = "registered", Keywords = new[] { "registered", "trademark" } },
        new() { Char = "✓", Name = "check mark", Keywords = new[] { "check", "tick", "done" } },
        new() { Char = "✗", Name = "cross mark", Keywords = new[] { "cross", "wrong" } },
    };

    public static readonly List<UnicodeEntry> UnicodeTable = new()
    {
        new() { Char = "অ", Codepoint = "U+0985", Name = "Bengali letter A" },
        new() { Char = "আ", Codepoint = "U+0986", Name = "Bengali letter AA" },
        new() { Char = "ক", Codepoint = "U+0995", Name = "Bengali letter KA" },
        new() { Char = "খ", Codepoint = "U+0996", Name = "Bengali letter KHA" },
        new() { Char = "ং", Codepoint = "U+0982", Name = "Bengali anusvara" },
        new() { Char = "ঁ", Codepoint = "U+0981", Name = "Bengali chandrabindu" },
        new() { Char = "০", Codepoint = "U+09E6", Name = "Bengali digit zero" },
        new() { Char = "১", Codepoint = "U+09E7", Name = "Bengali digit one" },
        new() { Char = "A", Codepoint = "U+0041", Name = "Latin capital A" },
        new() { Char = "€", Codepoint = "U+20AC", Name = "Euro sign" },
        new() { Char = "£", Codepoint = "U+00A3", Name = "Pound sign" },
    };

    public static List<EmojiEntry> Search(string query)
    {
        if (string.IsNullOrWhiteSpace(query)) return Entries.ToList();
        var q = query.Trim().ToLowerInvariant();
        return Entries.Where(e =>
            e.Name.Contains(q, StringComparison.OrdinalIgnoreCase) ||
            e.Keywords.Any(k => k.Contains(q, StringComparison.OrdinalIgnoreCase))).ToList();
    }

    public static string LookupUnicode(string query)
    {
        if (string.IsNullOrWhiteSpace(query)) return "";
        var q = query.Trim();
        var upper = q.ToUpperInvariant();
        var bare = upper.StartsWith("U+") ? upper[2..] : upper.StartsWith("0X") ? upper[2..] : upper;
        foreach (var e in UnicodeTable)
        {
            var cp = e.Codepoint.ToUpperInvariant();
            var cpBare = cp.StartsWith("U+") ? cp[2..] : cp;
            if (cp == upper || cpBare == bare) return e.Char;
        }
        return UnicodeTable.FirstOrDefault(e =>
            e.Name.Contains(q, StringComparison.OrdinalIgnoreCase))?.Char ?? "";
    }
}
