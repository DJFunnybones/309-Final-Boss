// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================

namespace {

double ms_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

std::vector<std::uint64_t> in_order_ids(const MemoryIndex& t) {
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    return ids;
}

CommandRequest request(const std::string& program, std::vector<std::string> args = {}) {
    CommandRequest req;
    req.program = program;
    req.args = std::move(args);
    return req;
}

DepGraph make_graph(const std::vector<std::string>& nodes,
                    const std::vector<std::pair<std::string, std::string>>& edges) {
    DepGraph g;
    for (const auto& n : nodes) g.add_node(n);
    for (const auto& e : edges) g.add_edge(e.first, e.second);
    return g;
}

} 

TEST(heap_duplicates_and_empty_throws) {
    MinHeap<int> h;
    bool threw = false;
    try { (void)h.top(); } catch (const std::out_of_range&) { threw = true; }
    CHECK(threw);
    threw = false;
    try { (void)h.pop(); } catch (const std::out_of_range&) { threw = true; }
    CHECK(threw);
    for (int x : {7, 2, 7, 2, 2, 9, 7}) h.push(x);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{2, 2, 2, 7, 7, 7, 9}));
    threw = false;
    try { (void)h.pop(); } catch (const std::out_of_range&) { threw = true; }
    CHECK(threw);
}

TEST(heap_custom_comparator) {
    MinHeap<int, std::greater<int>> h;
    for (int x : {3, 10, 1, 6}) h.push(x);
    CHECK_EQ(h.top(), 10);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{10, 6, 3, 1}));
}

TEST(heap_top_k_edges) {
    std::vector<int> v{4, 9, 1, 9, 5};
    CHECK(top_k(v, 0).empty());
    CHECK(top_k(std::vector<int>{}, 3).empty());
    CHECK_EQ(top_k(v, 100), (std::vector<int>{9, 9, 5, 4, 1}));
    CHECK_EQ(top_k(v, 5), (std::vector<int>{9, 9, 5, 4, 1}));
    CHECK_EQ(top_k(v, 2), (std::vector<int>{9, 9}));
}

TEST(lru_get_refreshes_and_put_updates) {
    LruCache<int, std::string> c(3);
    c.put(1, "one");
    c.put(2, "two");
    c.put(3, "three");
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{3, 2, 1}));
    REQUIRE(c.get(1) != nullptr);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{1, 3, 2}));
    c.put(2, "TWO");
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{2, 1, 3}));
    CHECK_EQ(c.size(), std::size_t{3});
    CHECK_EQ(c.stats().evictions, std::size_t{0});
    REQUIRE(c.get(2) != nullptr);
    CHECK_EQ(*c.get(2), std::string("TWO"));
    c.put(4, "four");
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2, 1}));
    c.put(5, "five");
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{5, 4, 2}));
    CHECK_EQ(c.stats().evictions, std::size_t{2});
}

TEST(lru_capacity_zero_and_one) {
    LruCache<int, int> zero(0);
    zero.put(1, 10);
    CHECK_EQ(zero.size(), std::size_t{0});
    CHECK(zero.get(1) == nullptr);
    CHECK(zero.keys_mru_to_lru().empty());
    CHECK_EQ(zero.stats().misses, std::size_t{1});
    CHECK_EQ(zero.stats().evictions, std::size_t{0});
    LruCache<int, int> one(1);
    one.put(1, 10);
    one.put(2, 20);
    CHECK(!one.contains(1));
    REQUIRE(one.get(2) != nullptr);
    CHECK_EQ(*one.get(2), 20);
    one.put(2, 21);
    CHECK_EQ(one.stats().evictions, std::size_t{1});
    CHECK_EQ(one.keys_mru_to_lru(), (std::vector<int>{2}));
}

TEST(lru_erase_head_middle_tail) {
    LruCache<int, int> c(5);
    for (int k = 1; k <= 5; ++k) c.put(k, k * 10);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{5, 4, 3, 2, 1}));
    CHECK(c.erase(5));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 3, 2, 1}));
    CHECK(c.erase(3));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2, 1}));
    CHECK(c.erase(1));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2}));
    CHECK(!c.erase(1));
    CHECK_EQ(c.size(), std::size_t{2});
    CHECK_EQ(c.stats().evictions, std::size_t{0});
    c.put(6, 60);
    c.put(7, 70);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{7, 6, 4, 2}));
}

TEST(lru_stats_counts) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    (void)c.get("a");
    (void)c.get("a");
    (void)c.get("zzz");
    c.put("c", 3);
    (void)c.get("b");
    CHECK(c.contains("a"));
    auto s = c.stats();
    CHECK_EQ(s.hits, std::size_t{2});
    CHECK_EQ(s.misses, std::size_t{2});
    CHECK_EQ(s.evictions, std::size_t{1});
    c.clear();
    CHECK_EQ(c.size(), std::size_t{0});
    CHECK_EQ(c.stats().hits, std::size_t{2});
}

TEST(bst_remove_leaf_and_one_child) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 20, 80}) REQUIRE(t.insert(MemoryRecord{id, "x"}));
    REQUIRE(t.remove(20));
    CHECK_EQ(in_order_ids(t), (std::vector<std::uint64_t>{30, 50, 70, 80}));
    REQUIRE(t.remove(70));
    CHECK_EQ(in_order_ids(t), (std::vector<std::uint64_t>{30, 50, 80}));
    CHECK(t.find(80) != nullptr);
    CHECK(!t.remove(70));
    CHECK_EQ(t.size(), std::size_t{3});
}

TEST(bst_remove_root) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 65}) REQUIRE(t.insert(MemoryRecord{id, "m"}));
    REQUIRE(t.remove(50));
    CHECK_EQ(in_order_ids(t), (std::vector<std::uint64_t>{30, 60, 65, 70}));
    REQUIRE(t.remove(60));
    REQUIRE(t.remove(30));
    CHECK_EQ(in_order_ids(t), (std::vector<std::uint64_t>{65, 70}));
    REQUIRE(t.remove(65));
    REQUIRE(t.remove(70));
    CHECK_EQ(t.size(), std::size_t{0});
    CHECK_EQ(t.height(), std::size_t{0});
    CHECK(in_order_ids(t).empty());
    CHECK(t.insert(MemoryRecord{1, "again"}));
}

TEST(bst_duplicate_rejected_and_in_order_sorted) {
    MemoryIndex t;
    REQUIRE(t.insert(MemoryRecord{5, "first"}));
    CHECK(!t.insert(MemoryRecord{5, "second"}));
    REQUIRE(t.find(5) != nullptr);
    CHECK_EQ(t.find(5)->text, std::string("first"));
    CHECK_EQ(t.size(), std::size_t{1});
    for (std::uint64_t id : {9, 2, 7, 4, 8, 1, 6, 3}) REQUIRE(t.insert(MemoryRecord{id, "x"}));
    CHECK_EQ(in_order_ids(t), (std::vector<std::uint64_t>{1, 2, 3, 4, 5, 6, 7, 8, 9}));
}

TEST(bst_height_hand_drawn) {
    MemoryIndex t;
    CHECK_EQ(t.height(), std::size_t{0});
    REQUIRE(t.insert(MemoryRecord{40, ""}));
    CHECK_EQ(t.height(), std::size_t{1});
    for (std::uint64_t id : {20, 60, 10, 30, 50, 55}) REQUIRE(t.insert(MemoryRecord{id, ""}));
    CHECK_EQ(t.height(), std::size_t{4});
    REQUIRE(t.remove(55));
    CHECK_EQ(t.height(), std::size_t{3});
}

TEST(ctx_protected_items_survive) {
    std::vector<ContextItem> items{{Role::System, 100, false},{Role::Tool, 10, true},{Role::Tool, 10, false},{Role::User, 10, false},{Role::Assistant, 10, false},{Role::Tool, 10, false}};
    ContextPlan p = select_context(items, 20, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 5}));
    CHECK_EQ(p.total_tokens, std::size_t{130});
    CHECK(p.over_budget);
}

TEST(ctx_tools_first_then_oldest) {
    std::vector<ContextItem> items{{Role::User, 10, false},{Role::Assistant, 10, false},{Role::Tool, 10, false},{Role::Assistant, 10, false},{Role::Tool, 10, false},{Role::User, 10, false}};
    CHECK_EQ(select_context(items, 40, 1).keep, (std::vector<std::size_t>{0, 1, 3, 5}));
    CHECK_EQ(select_context(items, 30, 1).keep, (std::vector<std::size_t>{0, 3, 5}));
    CHECK_EQ(select_context(items, 20, 1).keep, (std::vector<std::size_t>{0, 5}));
    CHECK_EQ(select_context(items, 10, 1).keep, (std::vector<std::size_t>{5}));
}

TEST(ctx_over_budget_flag) {
    std::vector<ContextItem> items{{Role::User, 30, false}, {Role::Assistant, 30, false}, {Role::User, 30, false}};
    ContextPlan fits = select_context(items, 90, 0);
    CHECK_EQ(fits.keep, (std::vector<std::size_t>{0, 1, 2}));
    CHECK_EQ(fits.total_tokens, std::size_t{90});
    CHECK(!fits.over_budget);
    ContextPlan dropped = select_context(items, 60, 0);
    CHECK_EQ(dropped.keep, (std::vector<std::size_t>{0, 2}));
    CHECK(!dropped.over_budget);
    ContextPlan all_recent = select_context(items, 10, 5);
    CHECK_EQ(all_recent.keep, (std::vector<std::size_t>{0, 1, 2}));
    CHECK_EQ(all_recent.total_tokens, std::size_t{90});
    CHECK(all_recent.over_budget);
    ContextPlan empty = select_context({}, 0, 3);
    CHECK(empty.keep.empty());
    CHECK(!empty.over_budget);
}

TEST(pol_allowlist_allow_and_deny) {
    AllowlistPolicy p({"ls", "cat"});
    CHECK(p.evaluate(request("ls")).kind == Decision::Kind::Allow);
    CHECK(p.evaluate(request("cat", {"a.txt"})).kind == Decision::Kind::Allow);
    Decision d = p.evaluate(request("rm"));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK(!d.reason.empty());
    CHECK_EQ(d.policy, p.name());
    CHECK(AllowlistPolicy({}).evaluate(request("ls")).kind == Decision::Kind::Deny);
}

TEST(pol_argument_pattern_allow_and_deny) {
    ArgumentPatternPolicy p({"", "sudo", "--force"});
    CHECK(p.evaluate(request("ls")).kind == Decision::Kind::Allow);
    CHECK(p.evaluate(request("sudo", {"ls"})).kind == Decision::Kind::Deny);
    CHECK(p.evaluate(request("git", {"push", "--force"})).kind == Decision::Kind::Deny);
    CHECK(ArgumentPatternPolicy({""}).evaluate(request("anything")).kind == Decision::Kind::Allow);
}

TEST(pol_confirm_ask_and_allow) {
    ConfirmPolicy p({"rm", "git"});
    Decision ask = p.evaluate(request("rm", {"x"}));
    CHECK(ask.kind == Decision::Kind::Ask);
    CHECK_EQ(ask.policy, p.name());
    CHECK(p.evaluate(request("ls")).kind == Decision::Kind::Allow);
}

TEST(pol_rate_limit_denied_not_recorded) {
    ManualClock clock(0);
    RateLimitPolicy p(1, 5.0, clock);
    CHECK(p.evaluate(request("ls")).kind == Decision::Kind::Allow);
    clock.advance(4);
    CHECK(p.evaluate(request("ls")).kind == Decision::Kind::Deny);
    CHECK_EQ(p.tracked(), std::size_t{1});
    clock.advance(1);
    CHECK(p.evaluate(request("ls")).kind == Decision::Kind::Allow);
    clock.advance(100);
    CHECK(p.evaluate(request("ls")).kind == Decision::Kind::Allow);
    CHECK_EQ(p.tracked(), std::size_t{1});
    RateLimitPolicy none(0, 5.0, clock);
    CHECK(none.evaluate(request("ls")).kind == Decision::Kind::Deny);
    CHECK_EQ(none.tracked(), std::size_t{0});
}

TEST(pol_chain_precedence_and_short_circuit) {
    PolicyChain empty;
    CHECK(empty.evaluate(request("ls")).kind == Decision::Kind::Deny);
    CHECK(!empty.add(nullptr));
    CHECK_EQ(empty.size(), std::size_t{0});
    auto a1 = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "a1");
    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "deny");
    auto ask = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask");
    FixedPolicy* a1_ptr = a1.get();
    FixedPolicy* ask_ptr = ask.get();
    PolicyChain all_allow;
    REQUIRE(all_allow.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "x")));
    REQUIRE(all_allow.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "y")));
    CHECK(all_allow.evaluate(request("ls")).kind == Decision::Kind::Allow);
    PolicyChain chain;
    REQUIRE(chain.add(std::move(a1)));
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(ask)));
    Decision d = chain.evaluate(request("rm"));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("deny"));
    CHECK_EQ(a1_ptr->calls, 1);
    CHECK_EQ(ask_ptr->calls, 0);
    CHECK_EQ(chain.size(), std::size_t{3});
}

TEST(pol_nested_chain) {
    auto inner = std::make_unique<PolicyChain>();
    REQUIRE(inner->add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "inner_ok")));
    REQUIRE(inner->add(std::make_unique<FixedPolicy>(Decision::Kind::Ask, "inner_ask")));
    auto later_deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "outer_deny");
    FixedPolicy* later_ptr = later_deny.get();
    PolicyChain outer;
    REQUIRE(outer.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "outer_ok")));
    REQUIRE(outer.add(std::move(inner)));
    Decision d = outer.evaluate(request("git"));
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("inner_ask"));
    REQUIRE(outer.add(std::move(later_deny)));
    d = outer.evaluate(request("git"));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("outer_deny"));
    CHECK_EQ(later_ptr->calls, 1);
    auto inner2 = std::make_unique<PolicyChain>();
    REQUIRE(inner2->add(std::make_unique<ConfirmPolicy>(std::vector<std::string>{"rm"})));
    PolicyChain real;
    REQUIRE(real.add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{"rm", "ls"})));
    REQUIRE(real.add(std::move(inner2)));
    CHECK(real.evaluate(request("rm")).kind == Decision::Kind::Ask);
    CHECK(real.evaluate(request("ls")).kind == Decision::Kind::Allow);
    CHECK(real.evaluate(request("curl")).kind == Decision::Kind::Deny);
}

TEST(graph_chain_order) {
    DepGraph g;
    CHECK(g.add_node("a"));
    CHECK(!g.add_node("a"));
    CHECK(g.add_node("b"));
    CHECK(g.add_node("c"));
    CHECK(g.add_edge("a", "b"));
    CHECK(!g.add_edge("a", "b"));
    CHECK(!g.add_edge("nope", "a"));
    CHECK(g.add_edge("b", "c"));
    CHECK_EQ(g.node_count(), std::size_t{3});
    CHECK_EQ(g.requirements("a"), (std::vector<std::string>{"b"}));
    CHECK(g.requirements("unknown").empty());
    std::vector<std::string> order;
    std::string error = "untouched";
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"c", "b", "a"}));
    CHECK_EQ(error, std::string("untouched"));
    REQUIRE(g.order_from("c", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"c"}));

    CHECK(!g.order_from("zzz", &order, &error));
    CHECK_EQ(error, std::string("unknown: zzz"));
}

TEST(graph_diamond_each_once) {
    DepGraph g = make_graph({"app", "net", "fs", "core"},{{"app", "net"}, {"app", "fs"}, {"net", "core"}, {"fs", "core"}});
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("app", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"core", "net", "fs", "app"}));
    for (const char* n : {"app", "net", "fs", "core"}) {
        CHECK_EQ(std::count(order.begin(), order.end(), std::string(n)), std::ptrdiff_t{1});
    }
}

TEST(graph_self_loop) {
    DepGraph g = make_graph({"s"}, {{"s", "s"}});
    std::vector<std::string> order;
    std::string error;
    CHECK(!g.order_from("s", &order, &error));
    CHECK_EQ(error, std::string("cycle: s -> s"));
}

TEST(graph_three_node_cycle_message) {
    DepGraph g = make_graph({"a", "b", "c"}, {{"a", "b"}, {"b", "c"}, {"c", "a"}});
    std::vector<std::string> order;
    std::string error;
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> b -> c -> a"));
    CHECK(!g.order_from("c", &order, &error));
    CHECK_EQ(error, std::string("cycle: c -> a -> b -> c"));
    DepGraph h = make_graph({"r", "x", "y"}, {{"r", "x"}, {"x", "y"}, {"y", "x"}});
    CHECK(!h.order_from("r", &order, &error));
    CHECK_EQ(error, std::string("cycle: x -> y -> x"));
}

TEST(graph_missing_requirement_message) {
    DepGraph g = make_graph({"report", "csv"}, {{"report", "csv"}, {"csv", "parser"}});
    std::vector<std::string> order;
    std::string error;
    CHECK(!g.order_from("report", &order, &error));
    CHECK_EQ(error, std::string("missing: parser (required by csv)"));
    DepGraph h = make_graph({"a", "b"}, {{"a", "ghost"}, {"a", "b"}, {"b", "a"}});
    CHECK(!h.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("missing: ghost (required by a)"));
}

TEST(graph_dependents_ordering) {
    DepGraph g = make_graph({"zed", "mid", "alpha", "top", "core"},{{"zed", "core"}, {"mid", "core"}, {"alpha", "mid"},{"top", "zed"}, {"top", "alpha"}});
    CHECK_EQ(g.dependents("core"), (std::vector<std::string>{"mid", "zed", "alpha", "top"}));
    CHECK(g.dependents("top").empty());
    CHECK(g.dependents("not_a_node").empty());
    DepGraph missing = make_graph({"x", "y"}, {{"x", "gone"}, {"y", "x"}});
    CHECK_EQ(missing.dependents("gone"), (std::vector<std::string>{"x", "y"}));
    DepGraph cyc = make_graph({"a", "b", "c"}, {{"a", "b"}, {"b", "c"}, {"c", "a"}});
    CHECK_EQ(cyc.dependents("a"), (std::vector<std::string>{"c", "b"}));
}

TEST(index_postings_once_per_document) {
    SkillIndex ix;
    ix.add(0, "csv csv csv parse");
    ix.add(1, "parse json parse");
    ix.add(2, "csv");
    REQUIRE(ix.postings("csv") != nullptr);
    CHECK_EQ(*ix.postings("csv"), (std::vector<std::size_t>{0, 2}));
    CHECK_EQ(*ix.postings("parse"), (std::vector<std::size_t>{0, 1}));
    CHECK(ix.postings("missing") == nullptr);
    CHECK_EQ(ix.word_count(), std::size_t{3});
    CHECK_EQ(ix.search("csv csv csv", 10), (std::vector<std::size_t>{0, 2}));
    CHECK_EQ(ix.search("parse csv", 10), (std::vector<std::size_t>{0, 1, 2}));
    CHECK(ix.search("csv", 0).empty());
    CHECK(ix.search("nothing", 5).empty());
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
