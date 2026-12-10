using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// Statistics store for the settings app (C# twin of
// src/tsf/Statistics.h/.cpp and src/common/statistics/statistics.py).
//
// Same field names and JSON format in all three:
//   words_typed, corrections_made, predictions_accepted,
//   suggestions_shown, snippets_expanded, clipboard_items_saved,
//   ai_runs, words_learned.
// The file is %AppData%\KeyFlow\statistics.json, written by the
// TSF service as typing happens and read here for the Statistics
// page. A missing or corrupt file means zero everywhere — the
// counters are never invented. Clear() deletes the file so the
// next read starts at zero again.
public sealed class StatisticsStore
{
    private readonly string? _path;
    private Dictionary<string, long> _counters = new();

    public StatisticsStore(string? path = null)
    {
        _path = path ?? DefaultPath;
        Load();
    }

    public static string DefaultPath =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                     "KeyFlow", "statistics.json");

    public long this[string field] => _counters.TryGetValue(field, out var v) ? v : 0;
    public long Total => _counters.Values.Sum();

    public void Load()
    {
        _counters = new Dictionary<string, long>
        {
            ["words_typed"] = 0, ["corrections_made"] = 0,
            ["predictions_accepted"] = 0, ["suggestions_shown"] = 0,
            ["snippets_expanded"] = 0, ["clipboard_items_saved"] = 0,
            ["ai_runs"] = 0, ["words_learned"] = 0,
        };
        if (_path is null || !File.Exists(_path)) return;
        try
        {
            var doc = JsonSerializer.Deserialize<Dictionary<string, long>>(
                File.ReadAllText(_path));
            if (doc is null) return;
            foreach (var key in _counters.Keys.ToList())
                if (doc.TryGetValue(key, out var value) && value >= 0)
                    _counters[key] = value;
        }
        catch
        {
            // Corrupt file: stay at zero.
        }
    }

    public void Save()
    {
        if (_path is null) return;
        Directory.CreateDirectory(Path.GetDirectoryName(_path)!);
        var json = JsonSerializer.Serialize(_counters,
            new JsonSerializerOptions { WriteIndented = true });
        var tmp = _path + ".tmp";
        File.WriteAllText(tmp, json);
        File.Move(tmp, _path, overwrite: true);
    }

    public void Clear()
    {
        _counters = new Dictionary<string, long>
        {
            ["words_typed"] = 0, ["corrections_made"] = 0,
            ["predictions_accepted"] = 0, ["suggestions_shown"] = 0,
            ["snippets_expanded"] = 0, ["clipboard_items_saved"] = 0,
            ["ai_runs"] = 0, ["words_learned"] = 0,
        };
        try
        {
            if (_path is not null && File.Exists(_path)) File.Delete(_path);
        }
        catch
        {
            // If the file cannot be deleted, the in-memory zero
            // still stands; the next Save overwrites it.
        }
    }
}
