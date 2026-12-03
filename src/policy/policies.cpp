// src/policy/policies.cpp — YOU IMPLEMENT. Spec §5.2.

#include "policy/policies.h"

#include <utility>

AllowlistPolicy::AllowlistPolicy(const std::vector<std::string>& programs) {
    programs_.insert(programs.begin(), programs.end());
}

Decision AllowlistPolicy::evaluate(const CommandRequest& req) {
    const std::string& program = req.program;
    if (programs_.count(program) > 0) {
        return Decision::allow("'" + program + "' is on the allowlist", name());
    } else {
        return Decision::deny("'" + program + "' is not on the allowlist", name());
    }
}

ArgumentPatternPolicy::ArgumentPatternPolicy(std::vector<std::string> patterns)
    : patterns_(std::move(patterns)) {}

Decision ArgumentPatternPolicy::evaluate(const CommandRequest& req) {
    const std::string line = req.command_line();
    for (const std::string& p : patterns_) {
        if (p.empty()) continue;
        if (line.find(p) != std::string::npos) {
            return Decision::deny("'" + line + "' contains pattern '" + p + "'", name());
        }
    }
    return Decision::allow("'" + line + "' does not contain any prohibited patterns", name());
}

ConfirmPolicy::ConfirmPolicy(const std::vector<std::string>& programs) {
    programs_.insert(programs.begin(), programs.end());
}

Decision ConfirmPolicy::evaluate(const CommandRequest& req) {
    const std::string& program = req.program;
    if (programs_.count(program) > 0) {
        return Decision::ask("'" + program + "' is on the confirm list", name());
    } else {
        return Decision::allow("'" + program + "' is not on the confirm list", name());
    }
}

RateLimitPolicy::RateLimitPolicy(std::size_t max_commands, double window_seconds, const Clock& clock)
    : max_(max_commands), window_(window_seconds), clock_(clock) {}

Decision RateLimitPolicy::evaluate(const CommandRequest& req) {
    (void)req;
    const double now = clock_.now_seconds();
    while (!times_.empty() && now - times_.front() >= window_) {
        times_.pop();
    }
    if (times_.size() >= max_) {
        return Decision::deny("Rate limit exceeded", name());
    }
    times_.push(now);
    return Decision::allow("Rate limit not exceeded", name());
}

std::size_t RateLimitPolicy::tracked() const noexcept { return times_.size(); }
