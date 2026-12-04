// src/memory/context_builder.cpp — YOU IMPLEMENT. Spec §4.4.

#include "memory/context_builder.h"
#include "util/min_heap.h"

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {
    const std::size_t n = items.size();

    std::size_t total = 0;
    for (const ContextItem& item : items) {
        total += item.tokens;
    }

    std::vector<bool> keep(n, true);

    if (total > budget) {
        const std::size_t first_protected = (keep_recent >= n) ? 0 : n - keep_recent;

        MinHeap<std::pair<int, std::size_t>> heap; // (rank, index)
        for (std::size_t i = 0; i < first_protected; ++i) {
            if (items[i].role == Role::System || items[i].pinned) {
                continue; // protected
            }
            heap.push({drop_rank(items[i].role), i});
        }

        while (total > budget && !heap.empty()) {
            const std::size_t i = heap.pop().second;
            keep[i] = false;
            total -= items[i].tokens;
        }
    }

    ContextPlan plan;
    for (std::size_t i = 0; i < n; ++i) {
        if (keep[i]) {
            plan.keep.push_back(i);
        }
    }
    plan.total_tokens = total;
    plan.over_budget = (total > budget);
    return plan;
}
