// SuggestionBarModel.cpp — portable implementation (C++17).
// Mirrors src/common/suggestion/suggestion_bar.py exactly.
#include "SuggestionBarModel.h"

#include <algorithm>

namespace KeyFlow {

bool SuggestionBarModel::SetCandidates(
    const std::vector<std::wstring>& completions,
    const std::vector<std::wstring>& nextWords) {
    _candidates.clear();
    for (const auto& c : completions) {
        if (!c.empty() &&
            std::find(_candidates.begin(), _candidates.end(), c) == _candidates.end())
            _candidates.push_back(c);
    }
    for (const auto& c : nextWords) {
        if (!c.empty() &&
            std::find(_candidates.begin(), _candidates.end(), c) == _candidates.end())
            _candidates.push_back(c);
    }
    if (_candidates.size() > kMaxCandidates) _candidates.resize(kMaxCandidates);
    _selected = 0;
    _visible = !_candidates.empty();
    _showingNextWords = completions.empty() && !nextWords.empty() && _visible;
    return _visible;
}

bool SuggestionBarModel::ShowNextWords(const std::vector<std::wstring>& nextWords) {
    return SetCandidates({}, nextWords);
}

bool SuggestionBarModel::MoveDown() {
    if (!_visible || _candidates.empty()) return false;
    _selected = (_selected + 1) % _candidates.size();
    return true;
}

bool SuggestionBarModel::MoveUp() {
    if (!_visible || _candidates.empty()) return false;
    _selected = (_selected + _candidates.size() - 1) % _candidates.size();
    return true;
}

std::wstring SuggestionBarModel::Accept() const {
    if (!_visible || _candidates.empty()) return L"";
    return _candidates[_selected];
}

void SuggestionBarModel::Hide() {
    _candidates.clear();
    _selected = 0;
    _visible = false;
    _showingNextWords = false;
}

} // namespace KeyFlow
