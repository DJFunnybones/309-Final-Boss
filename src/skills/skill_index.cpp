// src/skills/skill_index.cpp — YOU IMPLEMENT. Spec §6.3.

#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"

void SkillIndex::add(std::size_t doc_id, std::string_view text) {
    for (const auto& word : unique_tokens(text)) {
        postings_[std::string(word)].push_back(doc_id);
    }
}

const std::vector<std::size_t>* SkillIndex::postings(std::string_view word) const {
    auto it = postings_.find(std::string(word));
    if (it == postings_.end()) {
        return nullptr;
}
    return &it->second;
}

std::size_t SkillIndex::word_count() const noexcept {
    return postings_.size();
}

std::vector<std::size_t> SkillIndex::search(std::string_view query, std::size_t k) const {
    if (k == 0) {
        return {};
    }

    std::unordered_map<std::size_t, std::size_t> doc_scores;
    for (const auto& word : unique_tokens(query)) {
        const auto* posting_list = postings(word);
        if (posting_list == nullptr) {
            continue;
        }
        for (std::size_t doc_id : *posting_list) {
            ++doc_scores[doc_id];
        }
    }
    if (doc_scores.empty()) {
        return {};
    }
    
    using Entry = std::pair<std::size_t, std::size_t>;  // (score, doc_id)
    std::vector<Entry> entries;
    entries.reserve(doc_scores.size());
    for (const auto& kv : doc_scores) {
        entries.emplace_back(kv.second, kv.first);
    }

    // "a is WORSE than b": lower score is worse; on a tie, larger doc_id is worse.
    auto worse = [](const Entry& a, const Entry& b) {
        if (a.first != b.first) {
            return a.first < b.first;
        }
        return a.second > b.second;
    };

    std::vector<Entry> best = top_k(entries, k, worse);  // best first

    std::vector<std::size_t> result;
    result.reserve(best.size());
    for (const Entry& e : best) {
        result.push_back(e.second);
    }
    return result;
}
