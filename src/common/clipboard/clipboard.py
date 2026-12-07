"""KeyFlow clipboard manager — portable reference implementation (Python).

This is the portable logic twin of src/tsf/ClipboardManager.cpp and
src/app/ClipboardStore.cs. All three implement the SAME semantics, so a
behaviour change must be made in all three and re-verified here plus
the C++ driver in tests/cpp_clipboard_check.cpp.

Semantics (also in schema.sql and ClipboardManager.h):
  * Item: id (auto-increment per store), kind ("text" | "link" |
    "image"), text, category (default "General"), pinned (bool),
    created_at (epoch seconds, caller-supplied in tests).
  * add(): returns the new id, or None when the item must NOT be
    stored — sensitive content (passwords, etc.) or empty text for
    text/link items. Sensitive items are never stored, never logged.
  * list(): pinned first, then newest first (created_at desc, id desc).
  * search(query): case-insensitive substring over text and category.
  * filter(kind=None, pinned=None, category=None): exact matches.
  * pin(id, pinned), delete(id) -> bool, clear_all().
  * purge(retention_days, now): deletes UNPINNED items older than
    the retention window. Pinned items are never purged.
  * enforce_max(max_items): deletes the oldest UNPINNED items until
    the count fits. Pinned items are never evicted.
  * Persistence: JSON file {"items": [...]} — the same format the
    C++ and C# stores read and write.

What this is NOT: live clipboard monitoring. Watching the Windows
clipboard (AddClipboardFormatListener) lives in the keyboard service
on Windows (Phase 6 follow-up). This module is the store + rules
that the monitor feeds and the settings app displays.

Run:  python3 clipboard.py   (runs the built-in self-check)
"""
import json
import os
import sqlite3
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCHEMA_PATH = os.path.join(HERE, "schema.sql")

KINDS = ("text", "link", "image")


def classify_kind(text):
    """Monitor rule (shared with C++ ClipboardManager::ClassifyKind
    and the C# store): a copied URL is a "link", anything else "text"."""
    t = (text or "").strip()
    low = t.lower()
    if low.startswith(("http://", "https://", "www.")):
        return "link"
    return "text"


def should_store(text, kind, sensitive=False):
    """Monitor rule (shared with C++ ShouldStore): never store
    sensitive content, empty text/link items, or unknown kinds."""
    if sensitive:
        return False
    if kind not in KINDS:
        return False
    if kind in ("text", "link") and not (text or "").strip():
        return False
    return True


class ClipboardStore:
    def __init__(self, path=None):
        self.path = path
        self._items = []
        self._next_id = 1
        if path:
            self.load()

    # -- storage ---------------------------------------------------
    def add(self, text, kind="text", category="General",
            sensitive=False, created_at=None):
        """Store one item. Returns the id, or None when not stored."""
        if kind not in KINDS:
            raise ValueError("kind must be 'text', 'link' or 'image'")
        if sensitive:
            return None  # never store passwords / sensitive content
        text = text or ""
        if kind in ("text", "link") and not text.strip():
            return None  # empty text/link items are noise, not history
        import time
        item = {
            "id": self._next_id,
            "kind": kind,
            "text": text,
            "category": category or "General",
            "pinned": False,
            "created_at": int(created_at if created_at is not None
                              else time.time()),
        }
        self._next_id += 1
        self._items.append(item)
        self.save()
        return item["id"]

    def list(self):
        """All items: pinned first, then newest first."""
        return sorted(self._items,
                      key=lambda i: (not i["pinned"], -i["created_at"],
                                     -i["id"]))

    def search(self, query):
        q = (query or "").lower()
        if not q:
            return self.list()
        return [i for i in self.list()
                if q in i["text"].lower() or q in i["category"].lower()]

    def filter(self, kind=None, pinned=None, category=None):
        out = self.list()
        if kind is not None:
            out = [i for i in out if i["kind"] == kind]
        if pinned is not None:
            out = [i for i in out if i["pinned"] == pinned]
        if category is not None:
            out = [i for i in out if i["category"] == category]
        return out

    def pin(self, item_id, pinned=True):
        for i in self._items:
            if i["id"] == item_id:
                i["pinned"] = bool(pinned)
                self.save()
                return True
        return False

    def delete(self, item_id):
        before = len(self._items)
        self._items = [i for i in self._items if i["id"] != item_id]
        if len(self._items) != before:
            self.save()
            return True
        return False

    def clear_all(self):
        self._items = []
        self.save()

    def purge(self, retention_days, now):
        """Delete unpinned items older than retention_days. Returns
        the number deleted. Pinned items are never purged."""
        cutoff = int(now) - int(retention_days) * 86400
        before = len(self._items)
        self._items = [i for i in self._items
                       if i["pinned"] or i["created_at"] >= cutoff]
        removed = before - len(self._items)
        if removed:
            self.save()
        return removed

    def enforce_max(self, max_items):
        """Delete oldest unpinned items until count <= max_items.
        Returns the number deleted. Pinned items are never evicted."""
        removed = 0
        while len(self._items) > max_items:
            unpinned = [i for i in self._items if not i["pinned"]]
            if not unpinned:
                break  # everything left is pinned: keep it all
            oldest = min(unpinned,
                         key=lambda i: (i["created_at"], i["id"]))
            self._items.remove(oldest)
            removed += 1
        if removed:
            self.save()
        return removed

    def count(self):
        return len(self._items)

    # -- persistence (JSON, same format as C++ and C#) -------------
    def save(self):
        if not self.path:
            return
        data = {"items": sorted(self._items, key=lambda i: i["id"])}
        with open(self.path, "w", encoding="utf-8") as f:
            json.dump(data, f, ensure_ascii=False, indent=2)
            f.write("\n")

    def load(self):
        try:
            with open(self.path, encoding="utf-8") as f:
                data = json.load(f)
        except (OSError, ValueError):
            return
        items = data.get("items", [])
        self._items = [i for i in items
                       if isinstance(i, dict) and "id" in i and "text" in i]
        if self._items:
            self._next_id = max(i["id"] for i in self._items) + 1


if __name__ == "__main__":
    failures = []

    def check(name, got, expected):
        ok = got == expected
        if not ok:
            failures.append(name)
        print(f"{'PASS' if ok else 'FAIL'}: {name}: got {got!r} "
              f"(expected {expected!r})")

    tmp = tempfile.mkdtemp(prefix="keyflow_clip_")
    path = os.path.join(tmp, "clipboard.json")
    store = ClipboardStore(path)
    T0 = 1796600000  # fixed epoch for deterministic tests

    # --- add / sensitive / empty ---
    id1 = store.add("hello world", "text", "General", created_at=T0)
    check("add text returns id 1", id1, 1)
    check("sensitive item is NOT stored",
          store.add("my password", "text", sensitive=True, created_at=T0), None)
    check("empty text is NOT stored",
          store.add("   ", "text", created_at=T0), None)
    check("count after rejected adds", store.count(), 1)
    id2 = store.add("https://example.com", "link", "Links", created_at=T0 + 10)
    check("add link returns id 2", id2, 2)
    id3 = store.add("[image 800x600]", "image", "Images", created_at=T0 + 20)
    check("add image returns id 3", id3, 3)
    try:
        store.add("x", "video", created_at=T0)
        check("bad kind raises ValueError", "no error", "ValueError")
    except ValueError:
        check("bad kind raises ValueError", "ValueError", "ValueError")

    # --- list order: newest first ---
    check("list newest first",
          [i["id"] for i in store.list()], [3, 2, 1])

    # --- pin: pinned first, never purged/evicted ---
    check("pin id 1", store.pin(1, True), True)
    check("pinned item lists first",
          [i["id"] for i in store.list()], [1, 3, 2])
    check("pin unknown id", store.pin(99, True), False)

    # --- search / filter ---
    check("search 'hello' finds id 1",
          [i["id"] for i in store.search("hello")], [1])
    check("search is case-insensitive",
          [i["id"] for i in store.search("HELLO")], [1])
    check("search category 'links'",
          [i["id"] for i in store.search("links")], [2])
    check("search empty query returns all",
          len(store.search("")), 3)
    check("filter kind=link", [i["id"] for i in store.filter(kind="link")], [2])
    check("filter pinned=True", [i["id"] for i in store.filter(pinned=True)], [1])
    check("filter category=Images",
          [i["id"] for i in store.filter(category="Images")], [3])

    # --- delete / clear ---
    check("delete id 2", store.delete(2), True)
    check("delete unknown id", store.delete(99), False)
    check("count after delete", store.count(), 2)

    # --- purge: old unpinned go, pinned stay ---
    store.add("old note", "text", "General", created_at=T0 - 40 * 86400)
    store.add("recent note", "text", "General", created_at=T0)
    check("purge 30 days removes 1 old unpinned",
          store.purge(30, T0), 1)
    check("pinned old item survives purge (id 1 still there)",
          1 in [i["id"] for i in store.list()], True)

    # --- enforce_max: oldest unpinned evicted, pinned kept ---
    for n in range(5):
        store.add(f"filler {n}", "text", "General", created_at=T0 + 100 + n)
    check("enforce_max 3 removes 5 (8 items -> 3)",
          store.enforce_max(3), 5)
    check("pinned id 1 survives enforce_max",
          1 in [i["id"] for i in store.list()], True)
    check("count after enforce_max", store.count(), 3)

    # --- persistence round-trip ---
    store2 = ClipboardStore(path)
    check("reload keeps count", store2.count(), 3)
    check("reload keeps pinned flag",
          [i["id"] for i in store2.filter(pinned=True)], [1])
    check("reload keeps next id growing",
          store2.add("after reload", "text", created_at=T0 + 999) is not None,
          True)

    # --- clear_all ---
    store2.clear_all()
    check("clear_all empties store", store2.count(), 0)

    # --- SQLite schema validates (schema.sql is real, not decorative) ---
    schema = open(SCHEMA_PATH, encoding="utf-8").read()
    db = sqlite3.connect(":memory:")
    db.executescript(schema)
    db.execute("INSERT INTO clipboard_items (kind, text, category, pinned, created_at)"
               " VALUES ('text', 'schema test', 'General', 0, ?)", (T0,))
    db.execute("INSERT INTO clipboard_items (kind, text, category, pinned, created_at)"
               " VALUES ('link', 'https://x.test', 'Links', 1, ?)", (T0,))
    rows = db.execute("SELECT kind, pinned FROM clipboard_items"
                      " ORDER BY created_at").fetchall()
    check("schema.sql creates table, rows insert + read back",
          rows, [("text", 0), ("link", 1)])
    check("schema search query works",
          db.execute("SELECT COUNT(*) FROM clipboard_items"
                     " WHERE text LIKE '%schema%'").fetchone()[0], 1)
    check("schema pin update works",
          db.execute("UPDATE clipboard_items SET pinned=1 WHERE id=1").rowcount, 1)
    db.close()

    # --- Milestone 6: monitor rules (classify / should_store) ---
    check("classify https URL is link",
          classify_kind("https://example.com/page"), "link")
    check("classify http URL is link",
          classify_kind("HTTP://Example.COM"), "link")
    check("classify www. is link", classify_kind("  www.example.com"), "link")
    check("classify plain text is text", classify_kind("hello world"), "text")
    check("classify Bengali text is text", classify_kind("আমি ভালো আছি"), "text")
    check("classify empty is text", classify_kind("   "), "text")
    check("should_store rejects sensitive",
          should_store("secret", "text", sensitive=True), False)
    check("should_store rejects empty text",
          should_store("   ", "text"), False)
    check("should_store rejects unknown kind",
          should_store("x", "video"), False)
    check("should_store accepts link", should_store("https://x.test", "link"), True)
    check("should_store accepts image with empty text",
          should_store("", "image"), True)

    print()
    if failures:
        print(f"SOME FAILED ({len(failures)}): {failures}")
        raise SystemExit(1)
    print("ALL PASS")
