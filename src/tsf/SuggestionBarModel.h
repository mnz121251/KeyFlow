// SuggestionBarModel.h — portable suggestion-bar state (C++17).
//
// Portable: no Windows headers, no COM. Mirrors
// src/common/suggestion/suggestion_bar.py exactly — same merge order,
// same wrap-around navigation, same accept/hide rules — so the two
// cannot drift apart silently. Verified with
// tests/cpp_suggestion_check.cpp.
//
// The on-screen window itself is Windows-only
// (src/tsf/SuggestionBar.h/.cpp); it owns one of these models and
// paints whatever the model holds. The model is what the TSF service
// drives: RefreshSuggestions() feeds it completions, and after a
// word is committed the service may feed it next-word candidates
// (SuggestNext) so Tab after a space accepts the predicted next word.
#pragma once

#include <string>
#include <vector>

namespace KeyFlow {

class SuggestionBarModel {
public:
    static constexpr size_t kMaxCandidates = 5;

    SuggestionBarModel() = default;

    // Completions first, then next-word candidates, de-duplicated,
    // capped at 5. Returns true when the bar should be visible.
    // Empty input hides the bar.
    bool SetCandidates(const std::vector<std::wstring>& completions,
                       const std::vector<std::wstring>& nextWords = {});
    // After a word is committed (buffer empty): show next-word
    // candidates instead of completions.
    bool ShowNextWords(const std::vector<std::wstring>& nextWords);

    // Move the highlight, wrapping around. No-op (false) when hidden.
    bool MoveDown();
    bool MoveUp();
    // The highlighted candidate, or empty when hidden.
    std::wstring Accept() const;
    void Hide();

    bool IsVisible() const { return _visible; }
    bool IsShowingNextWords() const { return _showingNextWords; }
    size_t SelectedIndex() const { return _selected; }
    const std::vector<std::wstring>& Candidates() const { return _candidates; }

private:
    std::vector<std::wstring> _candidates;
    size_t _selected = 0;
    bool _visible = false;
    bool _showingNextWords = false;
};

} // namespace KeyFlow
