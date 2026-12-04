// src/policy/policy_chain.cpp — YOU IMPLEMENT. Spec §5.3.

#include "policy/policy_chain.h"

#include <optional>
#include <utility>

bool PolicyChain::add(std::unique_ptr<Policy> child) {
    if (!child) return false;
    children_.push_back(std::move(child));
    return true;
}

std::size_t PolicyChain::size() const noexcept { return children_.size(); }

Decision PolicyChain::evaluate(const CommandRequest& req) {
    if (children_.empty()) {
        return Decision::deny("no policies in the chain", name());
    }

    std::optional<Decision> first_ask;
    for (const auto& child : children_) {
        Decision result = child->evaluate(req);
        if (result.kind == Decision::Kind::Deny) {
            return result;  // most restrictive wins
        } else if (result.kind == Decision::Kind::Ask && !first_ask.has_value()) {
            first_ask = result;  // remember the first Ask
        }
    }
    return first_ask.value_or(Decision::allow("all policies passed", name()));
}
