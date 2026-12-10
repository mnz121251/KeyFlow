using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// Clipboard history store for the settings app (C# twin of
// src/tsf/ClipboardManager.cpp and src/common/clipboard/clipboard.py).
//
// Same semantics in all three — a change to the rules must be made
// in all three and re-verified:
//   * Add() returns the new id, or -1 when the item must NOT be
//     stored: sensitive content (passwords etc.) or empty text for
//     text/link items. Sensitive items are never stored.
//   * Items(): pinned first, then newest first.
//   * Search() is a case-insensitive substring over text + category.
//   * Purge() deletes UNPINNED items older than the retention
//     window; EnforceMax() deletes the oldest UNPINNED items until
//     the count fits. Pinned items are never purged or evicted.
//   * Persistence (Milestone 6, Phase 9 follow-up — Known issue
//     #17 / open item O3, now fixed in this store): the file is
//     %AppData%\KeyFlow\clipboard.json, written DPAPI-encrypted
//     by default: {"format": "dpapi-v1", "data": "<base64>"} where
//     "data" is CryptProtectData of the plain {"items": [...]} JSON
//     (see Dpapi.cs — current-user scope, readable only by the same
//     Windows user on the same machine). A plain pre-1.0 file still
//     loads, and the next Save() migrates it to the encrypted
//     format automatically. If DPAPI fails, Save() falls back to
//     plain JSON rather than losing history, and the store reports
//     Encrypted=false. The C++ store has the same format via its
//     encryptor hook (ClipboardManager::SetEncryptor, wired to
//     DpapiCrypto in the text service); the SQLite schema in
//     src/common/clipboard/schema.sql is the Phase 6 migration
//     target for the Windows store; its semantics are identical.
//   * This is the STORE, not live clipboard monitoring. Watching
//     the Windows clipboard (AddClipboardFormatListener) lives in
//     ClipboardMonitor, wired into the text service in Phase 6,
//     Milestone 6. The settings app displays and manages what is
//     stored here, and reloads the list when the window is
//     activated (see MainWindow), so copies made while it was
//     closed appear without a manual Refresh.
public sealed class ClipboardItem
{
    public long Id { get; set; }
    public string Kind { get; set; } = "text"; // "text" | "link" | "image"
    public string Text { get; set; } = "";
    public string Category { get; set; } = "General";
    public bool Pinned { get; set; }
    public long CreatedAt { get; set; } // epoch seconds
}

public sealed class ClipboardStore
{
    private readonly string? _path;
    private readonly List<ClipboardItem> _items = new();
    private long _nextId = 1;

    // True when the store writes DPAPI-encrypted files (the 1.0
    // default). False only when the user turns encryption off in
    // settings, or when DPAPI failed on the last save.
    public bool Encrypted { get; private set; }

    public ClipboardStore(string? path = null, bool encrypted = true)
    {
        _path = path ?? DefaultPath;
        Encrypted = encrypted;
        Load();
    }

    public static string DefaultPath =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                     "KeyFlow", "clipboard.json");

    public long Add(string text, string kind = "text", string category = "General",
                    bool sensitive = false, long? createdAt = null)
    {
        if (kind != "text" && kind != "link" && kind != "image") return -1;
        if (sensitive) return -1; // never store passwords / sensitive content
        if ((kind == "text" || kind == "link") && string.IsNullOrWhiteSpace(text)) return -1;
        var item = new ClipboardItem
        {
            Id = _nextId++,
            Kind = kind,
            Text = text ?? "",
            Category = string.IsNullOrWhiteSpace(category) ? "General" : category,
            Pinned = false,
            CreatedAt = createdAt ?? DateTimeOffset.UtcNow.ToUnixTimeSeconds(),
        };
        _items.Add(item);
        Save();
        return item.Id;
    }

    public List<ClipboardItem> Items() =>
        _items.OrderByDescending(i => i.Pinned)
              .ThenByDescending(i => i.CreatedAt)
              .ThenByDescending(i => i.Id)
              .ToList();

    public List<ClipboardItem> Search(string query)
    {
        if (string.IsNullOrWhiteSpace(query)) return Items();
        var q = query.Trim();
        return Items().Where(i =>
            i.Text.Contains(q, StringComparison.OrdinalIgnoreCase) ||
            i.Category.Contains(q, StringComparison.OrdinalIgnoreCase)).ToList();
    }

    public List<ClipboardItem> Filter(string? kind = null, bool? pinned = null,
                                      string? category = null)
    {
        var items = Items().AsEnumerable();
        if (kind is not null) items = items.Where(i => i.Kind == kind);
        if (pinned is not null) items = items.Where(i => i.Pinned == pinned.Value);
        if (category is not null) items = items.Where(i => i.Category == category);
        return items.ToList();
    }

    public bool Pin(long id, bool pinned)
    {
        var item = _items.FirstOrDefault(i => i.Id == id);
        if (item is null) return false;
        item.Pinned = pinned;
        Save();
        return true;
    }

    public bool Delete(long id)
    {
        var removed = _items.RemoveAll(i => i.Id == id) > 0;
        if (removed) Save();
        return removed;
    }

    public void ClearAll()
    {
        _items.Clear();
        Save();
    }

    public int Purge(int retentionDays, long nowEpochSeconds)
    {
        var cutoff = nowEpochSeconds - (long)retentionDays * 86400;
        var removed = _items.RemoveAll(i => !i.Pinned && i.CreatedAt < cutoff);
        if (removed > 0) Save();
        return removed;
    }

    public int EnforceMax(int maxItems)
    {
        var removed = 0;
        while (_items.Count > maxItems)
        {
            var oldest = _items.Where(i => !i.Pinned)
                               .OrderBy(i => i.CreatedAt).ThenBy(i => i.Id)
                               .FirstOrDefault();
            if (oldest is null) break; // everything left is pinned
            _items.Remove(oldest);
            removed++;
        }
        if (removed > 0) Save();
        return removed;
    }

    public int Count => _items.Count;

    public void Save()
    {
        if (_path is null) return;
        Directory.CreateDirectory(Path.GetDirectoryName(_path)!);
        var json = JsonSerializer.Serialize(new { items = _items.OrderBy(i => i.Id).ToList() },
                                            new JsonSerializerOptions { WriteIndented = true });
        var text = json;
        if (Encrypted)
        {
            // DPAPI-encrypt the whole store. On failure fall back
            // to plain JSON (and report Encrypted=false) rather
            // than losing the user's history.
            var protectedBytes = Dpapi.ProtectString(json);
            if (protectedBytes is not null)
            {
                text = JsonSerializer.Serialize(new
                {
                    format = "dpapi-v1",
                    data = Convert.ToBase64String(protectedBytes),
                });
            }
            else
            {
                Encrypted = false;
            }
        }
        var tmp = _path + ".tmp";
        File.WriteAllText(tmp, text);
        File.Move(tmp, _path, overwrite: true);
    }

    private void Load()
    {
        if (_path is null || !File.Exists(_path)) return;
        try
        {
            var raw = File.ReadAllText(_path);
            string json = raw;
            // Encrypted store? Detect by format marker, decrypt,
            // and validate that the result is a store object. A
            // wrong key / corrupt payload loads as EMPTY, never as
            // partial or garbage items (see the Python twin
            // clipboard_encryption.py — this check caught a real
            // bug there in Milestone 6).
            if (raw.Contains("\"format\"", StringComparison.Ordinal) &&
                raw.Contains("dpapi-v1", StringComparison.Ordinal))
            {
                var envelope = JsonSerializer.Deserialize<Dictionary<string, string>>(raw);
                if (envelope is null || !envelope.TryGetValue("data", out var data)) return;
                var decrypted = Dpapi.UnprotectString(Convert.FromBase64String(data));
                if (decrypted is null) return;
                json = decrypted;
            }
            var doc = JsonSerializer.Deserialize<Dictionary<string, List<ClipboardItem>>>(json);
            if (doc is null || !doc.TryGetValue("items", out var items)) return;
            _items.AddRange(items.Where(i => i.Id > 0));
            if (_items.Count > 0) _nextId = _items.Max(i => i.Id) + 1;
        }
        catch
        {
            // Corrupt store must never stop the settings app.
            _items.Clear();
        }
    }
}
