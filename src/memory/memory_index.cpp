// src/memory/memory_index.cpp — YOU IMPLEMENT. Spec §4.3.

#include "memory/memory_index.h"

MemoryIndex::~MemoryIndex() {
    destroy(root_);
}

bool MemoryIndex::insert(MemoryRecord rec) {
    Node** link = &root_;
    while (*link != nullptr) {
        const std::uint64_t id = (*link)->rec.id;
        if (rec.id == id) return false;
        link = (rec.id < id) ? &(*link)->left : &(*link)->right;
    }
    *link = new Node{std::move(rec), nullptr, nullptr};
    ++count_;
    return true;
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    const Node* n = root_;
    while (n != nullptr) {
        if (id == n->rec.id) return &n->rec;
        n = (id < n->rec.id) ? n->left : n->right;
    }
    return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    Node** link = &root_;
    while (*link != nullptr && (*link)->rec.id != id) {
        link = (id < (*link)->rec.id) ? &(*link)->left : &(*link)->right;
    }
    if (*link == nullptr) return false;
    Node* n = *link;
    if (n->left == nullptr) {
        *link = n->right;
    } else if (n->right == nullptr) {
        *link = n->left;
    } else {
        Node** succ_link = &n->right;
        while ((*succ_link)->left != nullptr) {
            succ_link = &(*succ_link)->left;
        }
        Node* succ = *succ_link;
        *succ_link = succ->right;
        succ->left = n->left;
        succ->right = n->right;
        *link = succ;
    }
    delete n;
    --count_;
    return true;
}

std::size_t MemoryIndex::size() const noexcept { return count_; }

std::size_t MemoryIndex::height() const {
    return height_of(root_);
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const {
    in_order(root_, fn);
}

void MemoryIndex::clear() {
    destroy(root_);
    root_ = nullptr;
    count_ = 0;
}

void MemoryIndex::destroy(Node* n) {
    if (n == nullptr) return;
    destroy(n->left);
    destroy(n->right);
    delete n;
}

std::size_t MemoryIndex::height_of(const Node* n) {
    if (n == nullptr) return 0;
    const std::size_t l = height_of(n->left);
    const std::size_t r = height_of(n->right);
    return 1 + (l > r ? l : r);
}

void MemoryIndex::in_order(const Node* n, const std::function<void(const MemoryRecord&)>& fn) {
    if (n == nullptr) return;
    in_order(n->left, fn);
    fn(n->rec);
    in_order(n->right, fn);
}