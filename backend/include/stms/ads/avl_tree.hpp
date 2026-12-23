#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace stms::ads {

// ---------------------------------------------------------------------------
// AVL tree (Module 8). Height-balanced BST; every insertion/deletion restores
// |balance factor| <= 1 through single or double rotations.
// ---------------------------------------------------------------------------
template <typename T>
class AVLTree {
public:
    struct Node {
        T value{};
        std::unique_ptr<Node> left;
        std::unique_ptr<Node> right;
        int height = 1;
    };

    bool insert(const T& value) {
        bool inserted = false;
        root_ = insert(std::move(root_), value, inserted);
        return inserted;
    }

    bool remove(const T& value) {
        bool removed = false;
        root_ = remove(std::move(root_), value, removed);
        return removed;
    }

    bool contains(const T& value) const {
        const Node* node = root_.get();
        while (node != nullptr) {
            if (value == node->value) return true;
            node = value < node->value ? node->left.get() : node->right.get();
        }
        return false;
    }

    std::vector<T> inorder() const {
        std::vector<T> out;
        inorder(root_.get(), out);
        return out;
    }

    std::size_t height() const { return height_of(root_.get()); }
    std::size_t size() const { return size_of(root_.get()); }
    const Node* root() const { return root_.get(); }
    bool is_balanced() const { return balanced(root_.get()); }

    static int balance_factor(const Node* node) {
        return node == nullptr ? 0 : static_cast<int>(height_of(node->left.get())) -
                                          static_cast<int>(height_of(node->right.get()));
    }

    const std::vector<std::string>& rotations() const { return rotations_; }
    void clear_rotations() { rotations_.clear(); }

    static std::string render(const Node* node) {
        if (node == nullptr) return "null";
        return std::to_string(node->value) + "(bf=" + std::to_string(balance_factor(node)) + ";" +
               render(node->left.get()) + "," + render(node->right.get()) + ")";
    }

private:
    static std::size_t height_of(const Node* node) { return node == nullptr ? 0 : node->height; }

    static void update_height(Node* node) {
        node->height = 1 + std::max(height_of(node->left.get()), height_of(node->right.get()));
    }

    static std::unique_ptr<Node> rotate_right(std::unique_ptr<Node> node) {
        std::unique_ptr<Node> pivot = std::move(node->left);
        node->left = std::move(pivot->right);
        update_height(node.get());
        pivot->right = std::move(node);
        update_height(pivot.get());
        return pivot;
    }

    static std::unique_ptr<Node> rotate_left(std::unique_ptr<Node> node) {
        std::unique_ptr<Node> pivot = std::move(node->right);
        node->right = std::move(pivot->left);
        update_height(node.get());
        pivot->left = std::move(node);
        update_height(pivot.get());
        return pivot;
    }

    std::unique_ptr<Node> rebalance(std::unique_ptr<Node> node) {
        if (node == nullptr) return node;
        update_height(node.get());
        const int bf = balance_factor(node.get());
        if (bf > 1) {
            if (balance_factor(node->left.get()) < 0) {
                rotations_.push_back("left rotation on " + std::to_string(node->left->value) +
                                     " (LR case)");
                node->left = rotate_left(std::move(node->left));
            }
            rotations_.push_back("right rotation on " + std::to_string(node->value) + " (LL case)");
            return rotate_right(std::move(node));
        }
        if (bf < -1) {
            if (balance_factor(node->right.get()) > 0) {
                rotations_.push_back("right rotation on " + std::to_string(node->right->value) +
                                     " (RL case)");
                node->right = rotate_right(std::move(node->right));
            }
            rotations_.push_back("left rotation on " + std::to_string(node->value) + " (RR case)");
            return rotate_left(std::move(node));
        }
        return node;
    }

    std::unique_ptr<Node> insert(std::unique_ptr<Node> node, const T& value, bool& inserted) {
        if (node == nullptr) {
            node = std::make_unique<Node>();
            node->value = value;
            inserted = true;
            return node;
        }
        if (value < node->value) {
            node->left = insert(std::move(node->left), value, inserted);
        } else if (value > node->value) {
            node->right = insert(std::move(node->right), value, inserted);
        } else {
            return node;  // duplicate
        }
        return rebalance(std::move(node));
    }

    std::unique_ptr<Node> remove(std::unique_ptr<Node> node, const T& value, bool& removed) {
        if (node == nullptr) return node;
        if (value < node->value) {
            node->left = remove(std::move(node->left), value, removed);
        } else if (value > node->value) {
            node->right = remove(std::move(node->right), value, removed);
        } else {
            removed = true;
            if (!node->left) return std::move(node->right);
            if (!node->right) return std::move(node->left);
            Node* successor = node->right.get();
            while (successor->left) successor = successor->left.get();
            node->value = successor->value;
            node->right = remove(std::move(node->right), successor->value, removed);
            removed = true;
        }
        return rebalance(std::move(node));
    }

    static void inorder(const Node* node, std::vector<T>& out) {
        if (node == nullptr) return;
        inorder(node->left.get(), out);
        out.push_back(node->value);
        inorder(node->right.get(), out);
    }

    static bool balanced(const Node* node) {
        if (node == nullptr) return true;
        if (std::abs(balance_factor(node)) > 1) return false;
        return balanced(node->left.get()) && balanced(node->right.get());
    }

    static std::size_t size_of(const Node* node) {
        if (node == nullptr) return 0;
        return 1 + size_of(node->left.get()) + size_of(node->right.get());
    }

    std::unique_ptr<Node> root_;
    std::vector<std::string> rotations_;
};

// ---------------------------------------------------------------------------
// Red-Black tree (Module 8). CLRS-style insert and delete with a shared black
// sentinel. Nodes are owned by a pool so pointer manipulation stays safe.
// Invariants: root is black, no red node has a red child, every root-to-leaf
// path has the same number of black nodes.
// ---------------------------------------------------------------------------
template <typename T>
class RedBlackTree {
public:
    struct Node {
        T value{};
        Node* parent = nullptr;
        Node* left = nullptr;
        Node* right = nullptr;
        bool red = false;
    };

    RedBlackTree() : sentinel_(std::make_unique<Node>()) {
        sentinel_->left = sentinel_.get();
        sentinel_->right = sentinel_.get();
        sentinel_->parent = sentinel_.get();
        sentinel_->red = false;
        root_ = sentinel_.get();
    }

    bool insert(const T& value) {
        Node* parent = nil();
        Node* current = root_;
        while (current != nil()) {
            parent = current;
            if (value == current->value) return false;
            current = value < current->value ? current->left : current->right;
        }
        Node* node = make_node(value);
        node->parent = parent;
        if (parent == nil()) {
            root_ = node;
        } else if (value < parent->value) {
            parent->left = node;
        } else {
            parent->right = node;
        }
        node->left = node->right = nil();
        node->red = true;
        insert_fixup(node);
        ++size_;
        return true;
    }

    bool remove(const T& value) {
        Node* z = find_node(value);
        if (z == nil()) return false;
        Node* y = z;
        bool y_original_red = y->red;
        Node* x = nil();
        if (z->left == nil()) {
            x = z->right;
            transplant(z, z->right);
        } else if (z->right == nil()) {
            x = z->left;
            transplant(z, z->left);
        } else {
            y = minimum(z->right);
            y_original_red = y->red;
            x = y->right;
            if (y->parent == z) {
                x->parent = y;
            } else {
                transplant(y, y->right);
                y->right = z->right;
                y->right->parent = y;
            }
            transplant(z, y);
            y->left = z->left;
            y->left->parent = y;
            y->red = z->red;
        }
        if (!y_original_red) delete_fixup(x);
        --size_;
        return true;
    }

    bool contains(const T& value) const { return find_node(value) != nil(); }

    std::vector<T> inorder() const {
        std::vector<T> out;
        inorder(root_, out);
        return out;
    }

    bool is_valid() const {
        if (root_ == nil()) return true;
        if (root_->red) return false;
        int black_height = 0;
        return validate(root_, 0, black_height) && black_height > 0;
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    const Node* root() const { return root_; }
    const Node* nil() const { return sentinel_.get(); }
    Node* nil() { return sentinel_.get(); }

    std::size_t height() const { return height_of(root_); }

    static std::string render(const Node* node, const Node* nil) {
        if (node == nil) return "B:nil";
        return std::string(node->red ? "R:" : "B:") + std::to_string(node->value) + "(" +
               render(node->left, nil) + "," + render(node->right, nil) + ")";
    }

    std::string render() const { return render(root_, nil()); }

private:
    Node* make_node(const T& value) {
        auto owned = std::make_unique<Node>();
        owned->value = value;
        pool_.push_back(std::move(owned));
        return pool_.back().get();
    }

    Node* find_node(const T& value) const {
        Node* node = root_;
        while (node != nil() && node->value != value) {
            node = value < node->value ? node->left : node->right;
        }
        return node;
    }

    Node* minimum(Node* node) const {
        while (node->left != nil()) node = node->left;
        return node;
    }

    void transplant(Node* u, Node* v) {
        if (u->parent == nil()) {
            root_ = v;
        } else if (u == u->parent->left) {
            u->parent->left = v;
        } else {
            u->parent->right = v;
        }
        v->parent = u->parent;
    }

    void rotate_left(Node* x) {
        Node* y = x->right;
        x->right = y->left;
        if (y->left != nil()) y->left->parent = x;
        y->parent = x->parent;
        if (x->parent == nil()) {
            root_ = y;
        } else if (x == x->parent->left) {
            x->parent->left = y;
        } else {
            x->parent->right = y;
        }
        y->left = x;
        x->parent = y;
    }

    void rotate_right(Node* x) {
        Node* y = x->left;
        x->left = y->right;
        if (y->right != nil()) y->right->parent = x;
        y->parent = x->parent;
        if (x->parent == nil()) {
            root_ = y;
        } else if (x == x->parent->right) {
            x->parent->right = y;
        } else {
            x->parent->left = y;
        }
        y->right = x;
        x->parent = y;
    }

    void insert_fixup(Node* z) {
        while (z->parent->red) {
            if (z->parent == z->parent->parent->left) {
                Node* uncle = z->parent->parent->right;
                if (uncle->red) {
                    z->parent->red = false;
                    uncle->red = false;
                    z->parent->parent->red = true;
                    z = z->parent->parent;
                } else {
                    if (z == z->parent->right) {
                        z = z->parent;
                        rotate_left(z);
                    }
                    z->parent->red = false;
                    z->parent->parent->red = true;
                    rotate_right(z->parent->parent);
                }
            } else {
                Node* uncle = z->parent->parent->left;
                if (uncle->red) {
                    z->parent->red = false;
                    uncle->red = false;
                    z->parent->parent->red = true;
                    z = z->parent->parent;
                } else {
                    if (z == z->parent->left) {
                        z = z->parent;
                        rotate_right(z);
                    }
                    z->parent->red = false;
                    z->parent->parent->red = true;
                    rotate_left(z->parent->parent);
                }
            }
        }
        root_->red = false;
    }

    void delete_fixup(Node* x) {
        while (x != root_ && !x->red) {
            if (x == x->parent->left) {
                Node* w = x->parent->right;
                if (w->red) {
                    w->red = false;
                    x->parent->red = true;
                    rotate_left(x->parent);
                    w = x->parent->right;
                }
                if (!w->left->red && !w->right->red) {
                    w->red = true;
                    x = x->parent;
                } else {
                    if (!w->right->red) {
                        w->left->red = false;
                        w->red = true;
                        rotate_right(w);
                        w = x->parent->right;
                    }
                    w->red = x->parent->red;
                    x->parent->red = false;
                    w->right->red = false;
                    rotate_left(x->parent);
                    x = root_;
                }
            } else {
                Node* w = x->parent->left;
                if (w->red) {
                    w->red = false;
                    x->parent->red = true;
                    rotate_right(x->parent);
                    w = x->parent->left;
                }
                if (!w->right->red && !w->left->red) {
                    w->red = true;
                    x = x->parent;
                } else {
                    if (!w->left->red) {
                        w->right->red = false;
                        w->red = true;
                        rotate_left(w);
                        w = x->parent->left;
                    }
                    w->red = x->parent->red;
                    x->parent->red = false;
                    w->left->red = false;
                    rotate_right(x->parent);
                    x = root_;
                }
            }
        }
        x->red = false;
    }

    bool validate(const Node* node, int black_count, int& black_height) const {
        if (node == nil()) {
            // Sentinel reached; record the black height of this path.
            black_height = black_count;
            return true;
        }
        if (node->red && (node->left->red || node->right->red)) return false;
        const int next = black_count + (node->red ? 0 : 1);
        int left_height = 0;
        int right_height = 0;
        if (!validate(node->left, next, left_height)) return false;
        if (!validate(node->right, next, right_height)) return false;
        if (left_height != right_height) return false;
        black_height = left_height;
        return true;
    }

    void inorder(const Node* node, std::vector<T>& out) const {
        if (node == nil()) return;
        inorder(node->left, out);
        out.push_back(node->value);
        inorder(node->right, out);
    }

    std::size_t height_of(const Node* node) const {
        if (node == nil()) return 0;
        return 1 + std::max(height_of(node->left), height_of(node->right));
    }

    std::unique_ptr<Node> sentinel_;
    Node* root_ = nullptr;
    std::vector<std::unique_ptr<Node>> pool_;
    std::size_t size_ = 0;
};

}  // namespace stms::ads
