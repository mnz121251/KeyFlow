-- KeyFlow clipboard history — SQLite schema.
--
-- This schema is REAL, not decorative: tests/clipboard_check.py
-- (via src/common/clipboard/clipboard.py) creates it in an in-memory
-- SQLite database and runs insert / search / pin / delete against it.
--
-- Where it is used:
--   * Windows (Phase 6 follow-up): the C# ClipboardStore migrates
--     to this schema (Microsoft.Data.Sqlite) so history survives
--     across the settings app and the keyboard service.
--   * v1 (this milestone): the C++, C# and Python stores all use the
--     JSON file format (same fields, same rules) so the logic is
--     testable on Linux without a SQLite dependency. The semantics
--     are identical — see clipboard.py / ClipboardManager.h.
--   * Sensitive content is NEVER inserted: the caller must pass
--     sensitive=false, and the store rejects sensitive adds before
--     they reach this table. No password, PIN or private field text
--     ever lands here. Pinned items are never purged or evicted by
--     the retention / max-items rules (enforced in the store code,
--     not by the schema).
CREATE TABLE IF NOT EXISTS clipboard_items (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    kind       TEXT NOT NULL CHECK (kind IN ('text', 'link', 'image')),
    text       TEXT NOT NULL DEFAULT '',
    category   TEXT NOT NULL DEFAULT 'General',
    pinned     INTEGER NOT NULL DEFAULT 0 CHECK (pinned IN (0, 1)),
    created_at INTEGER NOT NULL  -- epoch seconds
);

-- Fast lookup for the settings-app search box (substring over text
-- and category) and for the retention purge (oldest unpinned first).
CREATE INDEX IF NOT EXISTS idx_clipboard_text
    ON clipboard_items (text);
CREATE INDEX IF NOT EXISTS idx_clipboard_created
    ON clipboard_items (created_at);
CREATE INDEX IF NOT EXISTS idx_clipboard_pinned
    ON clipboard_items (pinned, created_at);
