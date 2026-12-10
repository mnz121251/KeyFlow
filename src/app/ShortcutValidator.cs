using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// Custom-shortcut validation for the settings app.
//
// A shortcut is one or more modifiers (Ctrl / Alt / Shift / Win,
// joined with '+') plus one final key: a single letter or digit,
// or a named key (Space, Tab, Enter, Escape, Up, Down, Left,
// Right, F1–F12, Backspace, Delete, Home, End, PageUp, PageDown).
// Validate returns an error message, or null when the shortcut is
// usable. ValidateAll also rejects duplicates (the same shortcut
// assigned to two actions) — two actions on one shortcut would
// make both fire, so the settings page shows the error instead
// of silently saving it.
public static class ShortcutValidator
{
    private static readonly HashSet<string> NamedKeys = new(StringComparer.OrdinalIgnoreCase)
    {
        "Space", "Tab", "Enter", "Escape", "Up", "Down", "Left", "Right",
        "Backspace", "Delete", "Home", "End", "PageUp", "PageDown",
        "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
    };

    private static readonly HashSet<string> Modifiers = new(StringComparer.OrdinalIgnoreCase)
    {
        "Ctrl", "Alt", "Shift", "Win",
    };

    public static string? Validate(string? shortcut)
    {
        if (string.IsNullOrWhiteSpace(shortcut)) return "Enter a shortcut.";
        var parts = shortcut.Split('+', StringSplitOptions.RemoveEmptyEntries)
                            .Select(p => p.Trim()).ToArray();
        if (parts.Length == 0) return "Enter a shortcut.";
        var key = parts[parts.Length - 1];
        var mods = parts.Take(parts.Length - 1).ToArray();
        if (mods.Length == 0) return "Add a modifier (Ctrl, Alt or Shift) — a bare letter would steal normal typing.";
        foreach (var m in mods)
            if (!Modifiers.Contains(m)) return $"'{m}' is not a modifier. Use Ctrl, Alt, Shift or Win.";
        if (mods.Distinct(StringComparer.OrdinalIgnoreCase).Count() != mods.Length)
            return "The same modifier is listed twice.";
        var keyOk = (key.Length == 1 && char.IsLetterOrDigit(key[0])) || NamedKeys.Contains(key);
        if (!keyOk) return $"'{key}' is not a usable key. Use a letter, a digit, or a named key such as Space or F1.";
        return null;
    }

    public static string Normalise(string shortcut) =>
        string.Join("+", shortcut.Split('+', StringSplitOptions.RemoveEmptyEntries)
                                 .Select(p => p.Trim()));

    // Returns an error message when any shortcut is invalid or
    // duplicated, or null when all of them are usable.
    public static string? ValidateAll(IEnumerable<(string Label, string Shortcut)> shortcuts)
    {
        var seen = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (var (label, shortcut) in shortcuts)
        {
            var error = Validate(shortcut);
            if (error is not null) return $"{label}: {error}";
            var norm = Normalise(shortcut);
            if (seen.TryGetValue(norm, out var other))
                return $"'{shortcut}' is used by both {other} and {label}. Give each action its own shortcut.";
            seen[norm] = label;
        }
        return null;
    }
}
