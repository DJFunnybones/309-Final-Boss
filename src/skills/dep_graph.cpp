// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.

#include "skills/dep_graph.h"

namespace{
    enum Color { kWhite = 0, kGray = 1, kBlack = 2 };

    void sort_names(std::vector<std::string>& v) {
        for (std::size_t i = 1; i < v.size(); ++i) {
            std::string x = std::move(v[i]);
            std::size_t j = i;
            while (j > 0 && x < v[j - 1]) {
                v[j] = std::move(v[j - 1]);
                --j;
            }
            v[j] = std::move(x);
        }
    }
}

bool DepGraph::add_node(const std::string& name) {
    return requires_.emplace(name, std::vector<std::string>()).second;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    auto it = requires_.find(from);
    if (it == requires_.end()) {
        return false;
    }
    for (const std::string& existing : it->second) {
        if (existing == to) {
            return false;
        }
    }
    it->second.push_back(to);
    required_by_[to].push_back(from);
    return true;
}

bool DepGraph::has_node(const std::string& name) const {
    return requires_.find(name) != requires_.end();
}

std::size_t DepGraph::node_count() const noexcept {
    return requires_.size();
}

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    static const std::vector<std::string> kNone;
    auto it = requires_.find(name);
    if (it == requires_.end()) {
        return kNone;
    }
    return it->second;
}

bool DepGraph::dfs(const std::string& node, std::unordered_map<std::string, int>& color,std::vector<std::string>& path, std::vector<std::string>* out, std::string* error) const {
    color[node] = kGray;
    path.push_back(node);
    const std::vector<std::string>& reqs = requires_.find(node)->second;
    for (const std::string& req : reqs) {
        if (requires_.find(req) == requires_.end()) {
            *error = "missing: " + req + " (required by " + node + ")";
            return false;
        }
        auto c = color.find(req);
        const int req_color = (c == color.end()) ? kWhite : c->second;
        if (req_color == kGray) {
            std::size_t start = 0;
            while (path[start] != req) {
                ++start;
            }
            std::string msg = "cycle: ";
            for (std::size_t i = start; i < path.size(); ++i) {
                msg += path[i];
                msg += " -> ";
            }
            msg += req;
            *error = std::move(msg);
            return false;
        }
        if (req_color == kWhite) {
            if (!dfs(req, color, path, out, error)) {
                return false;
            }
        }
    }

    color[node] = kBlack;
    path.pop_back();
    out->push_back(node);   
    return true;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    if (!has_node(root)) {
        *error = "unknown: " + root;
        return false;
    }
    out->clear();
    std::unordered_map<std::string, int> color;
    std::vector<std::string> path;
    return dfs(root, color, path, out, error);
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    std::vector<std::string> result;
    std::unordered_map<std::string, bool> seen;
    seen.emplace(name, true);

    std::vector<std::string> level{name};
    while (!level.empty()) {
        std::vector<std::string> next;
        for (const std::string& node : level) {
            auto it = required_by_.find(node);
            if (it == required_by_.end()) {
                continue;
            }
            for (const std::string& parent : it->second) {
                if (seen.emplace(parent, true).second) {
                    next.push_back(parent);
                }
            }
        }
        sort_names(next);
        for (const std::string& n : next) {
            result.push_back(n);
        }
        level = std::move(next);
    }
    return result;
}
