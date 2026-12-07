"""KeyFlow typing statistics — portable reference implementation.

Portable logic twin of src/tsf/Statistics.h/.cpp and the C#
StatisticsStore (src/app/StatisticsStore.cs). Counters are ONLY
incremented by real events:
  * words_typed — a word was committed (space / Enter / suggestion)
  * corrections_made — a commit actually changed a word
  * predictions_accepted — the user accepted a suggestion
  * suggestions_shown — a non-empty suggestion list was displayed
  * snippets_expanded — a snippet trigger was expanded
  * clipboard_items_saved — a clipboard item was stored
  * ai_runs — an offline AI transform ran
  * words_learned — a word was learned into the personal dictionary
Nothing is invented, sampled, or estimated. A fresh install starts
at zero and says so in the settings app ("0 so far").

Persistence is one JSON file, %AppData%\\KeyFlow\\statistics.json
on Windows (the TSF service writes it, the settings app reads it).
A missing or corrupt file starts at zero, never crashes.

Run:  python3 statistics.py   (runs the built-in self-check)
"""
import json
import os
import sys

FIELDS = ["words_typed", "corrections_made", "predictions_accepted",
          "suggestions_shown", "snippets_expanded",
          "clipboard_items_saved", "ai_runs", "words_learned"]


class Statistics:
    def __init__(self, path=None):
        self.path = path
        self.counters = {f: 0 for f in FIELDS}
        if path:
            self.load()

    def record(self, field, amount=1):
        if field in self.counters and amount > 0:
            self.counters[field] += amount

    def clear(self):
        self.counters = {f: 0 for f in FIELDS}
        if self.path:
            self.save()

    def save(self):
        if not self.path:
            return False
        try:
            tmp = self.path + ".tmp"
            with open(tmp, "w", encoding="utf-8") as f:
                json.dump(self.counters, f, indent=2, sort_keys=True)
            os.replace(tmp, self.path)
            return True
        except OSError:
            return False

    def load(self):
        if not self.path:
            return False
        try:
            with open(self.path, encoding="utf-8") as f:
                data = json.load(f)
        except (OSError, ValueError):
            return False
        for f in FIELDS:
            if isinstance(data.get(f), int) and data[f] >= 0:
                self.counters[f] = data[f]
        return True

    def total(self):
        return sum(self.counters.values())


def _check(name, ok, detail=""):
    _check.count += 1
    if not ok:
        _check.failures += 1
    print(f"{'PASS' if ok else 'FAIL'}: {name}" + (f" — {detail}" if detail else ""))


_check.count = 0
_check.failures = 0


def _main():
    import tempfile
    s = Statistics()
    _check("starts at zero", all(v == 0 for v in s.counters.values())
           and s.total() == 0)
    s.record("words_typed")
    s.record("words_typed", 4)
    s.record("corrections_made")
    s.record("predictions_accepted", 2)
    s.record("suggestions_shown", 3)
    s.record("snippets_expanded")
    s.record("clipboard_items_saved", 2)
    s.record("ai_runs")
    s.record("words_learned")
    _check("counters increment",
           s.counters["words_typed"] == 5
           and s.counters["corrections_made"] == 1
           and s.counters["predictions_accepted"] == 2
           and s.counters["suggestions_shown"] == 3
           and s.counters["snippets_expanded"] == 1
           and s.counters["clipboard_items_saved"] == 2
           and s.counters["ai_runs"] == 1
           and s.counters["words_learned"] == 1,
           str(s.counters))
    _check("total is the sum", s.total() == 16)
    s.record("not_a_field")
    _check("unknown field is ignored", s.total() == 16)
    s.record("words_typed", 0)
    _check("zero amount is ignored", s.counters["words_typed"] == 5)
    s.record("words_typed", -3)
    _check("negative amount is ignored", s.counters["words_typed"] == 5)

    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "statistics.json")
        s2 = Statistics(path)
        s2.record("words_typed", 7)
        s2.record("corrections_made", 2)
        _check("save writes a file", s2.save() and os.path.exists(path))
        s3 = Statistics(path)
        _check("reload restores counters",
               s3.counters["words_typed"] == 7
               and s3.counters["corrections_made"] == 2
               and s3.counters["predictions_accepted"] == 0)
        s3.clear()
        _check("clear zeroes everything and saves",
               s3.total() == 0 and Statistics(path).total() == 0)
        with open(path, "w", encoding="utf-8") as f:
            f.write("{not json")
        s4 = Statistics(path)
        _check("corrupt file starts at zero", s4.total() == 0)
        with open(path, "w", encoding="utf-8") as f:
            json.dump({"words_typed": -5, "corrections_made": 3,
                       "extra_field": 99}, f)
        s5 = Statistics(path)
        _check("negative and unknown fields are ignored on load",
               s5.counters["words_typed"] == 0
               and s5.counters["corrections_made"] == 3)

    print(f"ALL PASS ({_check.count} checks)" if _check.failures == 0
          else f"SOME FAILED ({_check.failures}/{_check.count} checks)")
    return 0 if _check.failures == 0 else 1


if __name__ == "__main__":
    sys.exit(_main())
