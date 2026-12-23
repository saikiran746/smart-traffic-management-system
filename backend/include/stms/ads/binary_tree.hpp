#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "stms/ads/hash_table.hpp"
#include "stms/ads/queue.hpp"

namespace stms::ads {

// ---------------------------------------------------------------------------
// Binary tree (Module 6): level-order construction, four traversals, height,
// top view and right view. Nodes own their children through unique_ptr.
// ---------------------------------------------------------------------------
template <typename T>
class BinaryTree {
public:
    struct Node {
        T value{};
        std::unique_ptr<Node> left;
        std::unique_ptr<Node> right;
        int height = 1;  // used by the AVL subclass
    };

    BinaryTree() = default;
    BinaryTree(const BinaryTree&) = delete;
    BinaryTree& operator=(const BinaryTree&) = delete;
    BinaryTree(BinaryTree&&) noexcept = default;
    BinaryTree& operator=(BinaryTree&&) noexcept = default;
    virtual ~BinaryTree() = default;

    // Builds a tree from level-order values; nullopt marks a missing node.
    void build_level_order(const std::vector<std::optional<T>>& values) {
        root_.reset();
        if (values.empty() || !values.front().has_value()) return;
        root_ = std::make_unique<Node>();
        root_->value = *values.front();
        LinkedQueue<Node*> queue;
        queue.push(root_.get());
        std::size_t index = 1;
        while (!queue.empty() && index < values.size()) {
            Node* current = *queue.pop();
            if (index < values.size() && values[index].has_value()) {
                current->left = std::make_unique<Node>();
                current->left->value = *values[index];
                queue.push(current->left.get());
            }
            ++index;
            if (index < values.size() && values[index].has_value()) {
                current->right = std::make_unique<Node>();
                current->right->value = *values[index];
                queue.push(current->right.get());
            }
            ++index;
        }
    }

    std::vector<T> preorder() const {
        std::vector<T> out;
        preorder(root_.get(), out);
        return out;
    }
    std::vector<T> inorder() const {
        std::vector<T> out;
        inorder(root_.get(), out);
        return out;
    }
    std::vector<T> postorder() const {
        std::vector<T> out;
        postorder(root_.get(), out);
        return out;
    }

    std::vector<T> level_order() const {
        std::vector<T> out;
        if (!root_) return out;
        LinkedQueue<Node*> queue;
        queue.push(root_.get());
        while (!queue.empty()) {
            Node* node = *queue.pop();
            out.push_back(node->value);
            if (node->left) queue.push(node->left.get());
            if (node->right) queue.push(node->right.get());
        }
        return out;
    }

    std::size_t height() const { return height_of(root_.get()); }

    std::size_t count() const { return count_of(root_.get()); }

    // Top view: for each horizontal distance keep the first value encountered
    // in level order. Uses the custom hash table for the distance -> value map.
    std::vector<T> top_view() const {
        std::vector<T> out;
        if (!root_) return out;
        ChainingHashTable<int, T> seen;
        int min_hd = 0;
        int max_hd = 0;
        LinkedQueue<std::pair<Node*, int>> queue;
        queue.push({root_.get(), 0});
        while (!queue.empty()) {
            auto [node, hd] = *queue.pop();
            if (!seen.contains(hd)) {
                seen.insert(hd, node->value);
                min_hd = std::min(min_hd, hd);
                max_hd = std::max(max_hd, hd);
            }
            if (node->left) queue.push({node->left.get(), hd - 1});
            if (node->right) queue.push({node->right.get(), hd + 1});
        }
        for (int hd = min_hd; hd <= max_hd; ++hd) {
            if (const T* value = seen.find(hd)) out.push_back(*value);
        }
        return out;
    }

    // Right view: last node of every level.
    std::vector<T> right_view() const {
        std::vector<T> out;
        if (!root_) return out;
        LinkedQueue<Node*> queue;
        queue.push(root_.get());
        while (!queue.empty()) {
            const std::size_t level_size = queue.size();
            for (std::size_t i = 0; i < level_size; ++i) {
                Node* node = *queue.pop();
                if (i + 1 == level_size) out.push_back(node->value);
                if (node->left) queue.push(node->left.get());
                if (node->right) queue.push(node->right.get());
            }
        }
        return out;
    }

    const Node* root() const { return root_.get(); }
    Node* root() { return root_.get(); }

    // Renders the tree as a nested JSON-like textual structure for traces.
    static std::string render(const Node* node) {
        if (node == nullptr) return "null";
        return std::to_string(node->value) + "(" + render(node->left.get()) + "," +
               render(node->right.get()) + ")";
    }

    static std::size_t height_of(const Node* node) {
        if (node == nullptr) return 0;
        return 1 + std::max(height_of(node->left.get()), height_of(node->right.get()));
    }

    static std::size_t count_of(const Node* node) {
        if (node == nullptr) return 0;
        return 1 + count_of(node->left.get()) + count_of(node->right.get());
    }

protected:
    std::unique_ptr<Node> root_;

private:
    static void preorder(const Node* node, std::vector<T>& out) {
        if (node == nullptr) return;
        out.push_back(node->value);
        preorder(node->left.get(), out);
        preorder(node->right.get(), out);
    }
    static void inorder(const Node* node, std::vector<T>& out) {
        if (node == nullptr) return;
        inorder(node->left.get(), out);
        out.push_back(node->value);
        inorder(node->right.get(), out);
    }
    static void postorder(const Node* node, std::vector<T>& out) {
        if (node == nullptr) return;
        postorder(node->left.get(), out);
        postorder(node->right.get(), out);
        out.push_back(node->value);
    }
};

// ---------------------------------------------------------------------------
// Binary search tree (Module 7).
// ---------------------------------------------------------------------------
template <typename T>
class BinarySearchTree {
public:
    struct Node {
        T value{};
        std::unique_ptr<Node> left;
        std::unique_ptr<Node> right;
    };

    bool insert(const T& value) {
        return insert(root_, value);
    }

    bool contains(const T& value) const {
        const Node* node = root_.get();
        while (node != nullptr) {
            if (value == node->value) return true;
            node = value < node->value ? node->left.get() : node->right.get();
        }
        return false;
    }

    bool remove(const T& value) {
        bool removed = false;
        root_ = remove(root_, value, removed);
        return removed;
    }

    std::vector<T> inorder() const {
        std::vector<T> out;
        inorder(root_.get(), out);
        return out;
    }

    bool is_valid() const { return validate(root_.get(), nullptr, nullptr); }

    // Top view (first value seen at each horizontal distance in level order).
    std::vector<T> top_view() const {
        std::vector<T> out;
        if (!root_) return out;
        ChainingHashTable<int, T> seen;
        int min_hd = 0;
        int max_hd = 0;
        LinkedQueue<std::pair<const Node*, int>> queue;
        queue.push({root_.get(), 0});
        while (!queue.empty()) {
            auto [node, hd] = *queue.pop();
            if (!seen.contains(hd)) {
                seen.insert(hd, node->value);
                min_hd = std::min(min_hd, hd);
                max_hd = std::max(max_hd, hd);
            }
            if (node->left) queue.push({node->left.get(), hd - 1});
            if (node->right) queue.push({node->right.get(), hd + 1});
        }
        for (int hd = min_hd; hd <= max_hd; ++hd) {
            if (const T* value = seen.find(hd)) out.push_back(*value);
        }
        return out;
    }

    // Right view (last node of every level).
    std::vector<T> right_view() const {
        std::vector<T> out;
        if (!root_) return out;
        LinkedQueue<const Node*> queue;
        queue.push(root_.get());
        while (!queue.empty()) {
            const std::size_t level_size = queue.size();
            for (std::size_t i = 0; i < level_size; ++i) {
                const Node* node = *queue.pop();
                if (i + 1 == level_size) out.push_back(node->value);
                if (node->left) queue.push(node->left.get());
                if (node->right) queue.push(node->right.get());
            }
        }
        return out;
    }

    // Level-order construction is not allowed for a BST (it would break the
    // ordering invariant), so the lab builds trees by insertion. This helper
    // renders the structure in a compact parenthesised form for traces.
    static std::string render(const Node* node) {
        if (node == nullptr) return "null";
        return std::to_string(node->value) + "(" + render(node->left.get()) + "," +
               render(node->right.get()) + ")";
    }

    std::string render() const { return render(root_.get()); }

    std::size_t height() const { return height_of(root_.get()); }
    std::size_t size() const { return count_of(root_.get()); }
    const Node* root() const { return root_.get(); }

    std::optional<T> min_value() const {
        const Node* node = root_.get();
        if (node == nullptr) return std::nullopt;
        while (node->left) node = node->left.get();
        return node->value;
    }

    std::optional<T> max_value() const {
        const Node* node = root_.get();
        if (node == nullptr) return std::nullopt;
        while (node->right) node = node->right.get();
        return node->value;
    }

private:
    static bool insert(std::unique_ptr<Node>& node, const T& value) {
        if (!node) {
            node = std::make_unique<Node>();
            node->value = value;
            return true;
        }
        if (value == node->value) return false;
        if (value < node->value) return insert(node->left, value);
        return insert(node->right, value);
    }

    static std::unique_ptr<Node> remove(std::unique_ptr<Node>& node, const T& value, bool& removed) {
        if (!node) return nullptr;
        if (value < node->value) {
            node->left = remove(node->left, value, removed);
        } else if (value > node->value) {
            node->right = remove(node->right, value, removed);
        } else {
            removed = true;
            if (!node->left) return std::move(node->right);
            if (!node->right) return std::move(node->left);
            // Replace with in-order successor (minimum of right subtree).
            Node* successor = node->right.get();
            while (successor->left) successor = successor->left.get();
            node->value = successor->value;
            node->right = remove(node->right, successor->value, removed);
        }
        return std::move(node);
    }

    static bool validate(const Node* node, const T* low, const T* high) {
        if (node == nullptr) return true;
        if (low != nullptr && !(*low < node->value)) return false;
        if (high != nullptr && !(node->value < *high)) return false;
        return validate(node->left.get(), low, &node->value) &&
               validate(node->right.get(), &node->value, high);
    }

    static void inorder(const Node* node, std::vector<T>& out) {
        if (node == nullptr) return;
        inorder(node->left.get(), out);
        out.push_back(node->value);
        inorder(node->right.get(), out);
    }

    static std::size_t height_of(const Node* node) {
        if (node == nullptr) return 0;
        return 1 + std::max(height_of(node->left.get()), height_of(node->right.get()));
    }

    static std::size_t count_of(const Node* node) {
        if (node == nullptr) return 0;
        return 1 + count_of(node->left.get()) + count_of(node->right.get());
    }

    std::unique_ptr<Node> root_;
};

}  // namespace stms::ads
