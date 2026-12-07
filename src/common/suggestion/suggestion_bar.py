"""KeyFlow suggestion-bar model — portable reference implementation.

This is the portable logic twin of src/tsf/SuggestionBarModel.h/.cpp.
The on-screen candidate window itself is Windows-only
(src/tsf/SuggestionBar.h/.cpp — a WS_POPUP window painted with
DrawText); this module is the part that can be tested on Linux:
which candidates are shown, which one is highlighted, and what
happens on arrow keys / Enter / Tab / Escape.

Behaviour (same in Python and C++):
  * SetCandidates(completions, next_words): completions first
    (transliteration candidate first, then prediction completions),
    then next-word candidates, de-duplicated, at most 5.
    Empty input hides the bar.
  * MoveUp / MoveDown: move the highlight, wrapping around
    (Down past the last item returns to the first, Up past the
    first returns to the last). No-op when the bar is hidden.
  * Accept(): returns the highlighted candidate, or "" when hidden.
    Tab and Enter both accept (Enter only when the bar is visible;
    otherwise Enter commits the word — see KeyFlowTextService.cpp).
  * Hide(): clears candidates and the highlight.
  * ShowNextWords(next_words): after a word is committed (buffer
    empty), the bar may show next-word candidates instead of
    completions, so Tab after a space accepts the predicted next
    word. Typing a letter replaces them with completions again.

Run:  python3 suggestion_bar.py   (runs the built-in self-check)
"""
import sys

MAX_CANDIDATES = 5


class SuggestionBarModel:
    def __init__(self):
        self.candidates = []
        self.selected = 0
        self.visible = False
        self.showing_next_words = False

    def set_candidates(self, completions, next_words=None):
        seen = []
        for c in list(completions or []) + list(next_words or []):
            if c and c not in seen:
                seen.append(c)
        self.candidates = seen[:MAX_CANDIDATES]
        self.selected = 0
        self.visible = len(self.candidates) > 0
        self.showing_next_words = not completions and bool(next_words)
        return self.visible

    def show_next_words(self, next_words):
        return self.set_candidates([], next_words)

    def move_down(self):
        if not self.visible or not self.candidates:
            return False
        self.selected = (self.selected + 1) % len(self.candidates)
        return True

    def move_up(self):
        if not self.visible or not self.candidates:
            return False
        self.selected = (self.selected - 1) % len(self.candidates)
        return True

    def accept(self):
        if not self.visible or not self.candidates:
            return ""
        return self.candidates[self.selected]

    def hide(self):
        self.candidates = []
        self.selected = 0
        self.visible = False
        self.showing_next_words = False


def _check(name, ok, detail=""):
    _check.count += 1
    if not ok:
        _check.failures += 1
    print(f"{'PASS' if ok else 'FAIL'}: {name}" + (f" — {detail}" if detail else ""))


_check.count = 0
_check.failures = 0


def _main():
    m = SuggestionBarModel()
    _check("starts hidden", not m.visible and m.accept() == "")
    _check("move down while hidden is a no-op", m.move_down() is False)
    _check("move up while hidden is a no-op", m.move_up() is False)

    m.set_candidates(["আমি", "আমার", "আসা"])
    _check("visible with candidates", m.visible and len(m.candidates) == 3)
    _check("first candidate highlighted", m.selected == 0 and m.accept() == "আমি")
    m.move_down()
    _check("down moves highlight", m.selected == 1 and m.accept() == "আমার")
    m.move_down()
    _check("down again", m.selected == 2 and m.accept() == "আসা")
    m.move_down()
    _check("down wraps to first", m.selected == 0 and m.accept() == "আমি")
    m.move_up()
    _check("up wraps to last", m.selected == 2 and m.accept() == "আসা")
    m.move_up()
    _check("up moves back", m.selected == 1)

    m.set_candidates(["Time", "time", "Time", "the", "thank", "tomorrow", "today"])
    _check("de-duplicates and caps at 5",
           m.candidates == ["Time", "time", "the", "thank", "tomorrow"],
           str(m.candidates))
    m.set_candidates(["টাইম"], ["ভালো", "টাইম"])
    _check("next-word merged after completions, de-duplicated",
           m.candidates == ["টাইম", "ভালো"], str(m.candidates))
    _check("not a next-word bar when completions exist",
           m.showing_next_words is False)
    m.set_candidates([])
    _check("empty candidates hide the bar", not m.visible and m.accept() == "")
    m.show_next_words(["ভালো", "তোমাকে"])
    _check("next-word bar shows after a commit",
           m.visible and m.candidates == ["ভালো", "তোমাকে"]
           and m.showing_next_words)
    _check("next-word accept is the first", m.accept() == "ভালো")
    m.hide()
    _check("hide clears everything",
           not m.visible and m.candidates == [] and m.selected == 0)
    m.set_candidates(["only"])
    _check("single candidate: up/down stay on it",
           m.move_down() and m.selected == 0 and m.move_up() and m.selected == 0)

    print(f"ALL PASS ({_check.count} checks)" if _check.failures == 0
          else f"SOME FAILED ({_check.failures}/{_check.count} checks)")
    return 0 if _check.failures == 0 else 1


if __name__ == "__main__":
    sys.exit(_main())
