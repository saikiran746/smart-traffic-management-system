#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace stms::ads {

// ---------------------------------------------------------------------------
// Hand-written linked structures (Modules 2 and 3).
//
// Ownership model: every node is owned exactly once by `owner_`; `next`/`prev`
// are non-owning links. This keeps pointer-splicing algorithms (reverse, merge,
// Floyd cycle detection) honest while remaining leak-free even for lists that
// temporarily contain a cycle.
// ---------------------------------------------------------------------------
template <typename T>
class PointerList {
public:
    struct Node {
        T value{};
        Node* next = nullptr;
        Node* prev = nullptr;  // used by the doubly linked variant only
    };

    PointerList() = default;
    PointerList(const PointerList& other) {
        for (Node* node = other.head_; node != nullptr; node = node->next) push_back(node->value);
    }
    PointerList& operator=(const PointerList& other) {
        if (this != &other) {
            clear();
            for (Node* node = other.head_; node != nullptr; node = node->next) push_back(node->value);
        }
        return *this;
    }
    PointerList(PointerList&& other) noexcept
        : owner_(std::move(other.owner_)), head_(other.head_), tail_(other.tail_), size_(other.size_) {
        other.head_ = nullptr;
        other.tail_ = nullptr;
        other.size_ = 0;
    }
    PointerList& operator=(PointerList&& other) noexcept {
        if (this != &other) {
            owner_ = std::move(other.owner_);
            head_ = other.head_;
            tail_ = other.tail_;
            size_ = other.size_;
            other.head_ = nullptr;
            other.tail_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }
    ~PointerList() = default;

    Node* push_back(const T& value) {
        Node* node = make_node(value);
        if (tail_ == nullptr) {
            head_ = tail_ = node;
        } else {
            node->prev = tail_;
            tail_->next = node;
            tail_ = node;
        }
        ++size_;
        return node;
    }

    Node* push_front(const T& value) {
        Node* node = make_node(value);
        if (head_ == nullptr) {
            head_ = tail_ = node;
        } else {
            node->next = head_;
            head_->prev = node;
            head_ = node;
        }
        ++size_;
        return node;
    }

    Node* insert_at(std::size_t index, const T& value) {
        if (index == 0) return push_front(value);
        if (index >= size_) return push_back(value);
        Node* current = node_at(index);
        Node* node = make_node(value);
        node->next = current;
        node->prev = current->prev;
        if (current->prev != nullptr) current->prev->next = node;
        current->prev = node;
        ++size_;
        return node;
    }

    bool erase_at(std::size_t index) {
        Node* node = node_at(index);
        if (node == nullptr) return false;
        unlink(node);
        return true;
    }

    bool remove_value(const T& value) {
        for (Node* node = head_; node != nullptr; node = node->next) {
            if (node->value == value) {
                unlink(node);
                return true;
            }
        }
        return false;
    }

    // Rewires next/prev pointers in place; O(n) time, O(1) extra space.
    // When `trace` is provided, one line per pointer rewiring is appended.
    void reverse(std::vector<std::string>* trace = nullptr) {
        Node* previous = nullptr;
        Node* current = head_;
        tail_ = head_;
        std::size_t step = 0;
        while (current != nullptr) {
            Node* next = current->next;
            current->next = previous;
            current->prev = next;
            if (trace != nullptr) {
                trace->push_back("node " + std::to_string(step++) + " (value " +
                                 std::to_string(current->value) + "): next -> " +
                                 (previous != nullptr ? std::to_string(previous->value) : "null"));
            }
            previous = current;
            current = next;
        }
        head_ = previous;
    }

    Node* node_at(std::size_t index) const {
        Node* node = head_;
        for (std::size_t i = 0; i < index && node != nullptr; ++i) node = node->next;
        return node;
    }

    // Test/demo helper: link the tail back to `index`, creating a cycle.
    void make_cycle(std::size_t index) {
        Node* target = node_at(index);
        if (target == nullptr || tail_ == nullptr) return;
        tail_->next = target;
    }

    // Test/demo helper: break any cycle by resetting the tail's next pointer.
    void break_cycle() {
        if (tail_ != nullptr) tail_->next = nullptr;
    }

    std::vector<T> to_vector() const {
        std::vector<T> values;
        values.reserve(size_);
        for (Node* node = head_; node != nullptr; node = node->next) values.push_back(node->value);
        return values;
    }

    Node* head() const { return head_; }
    Node* tail() const { return tail_; }
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }

    void clear() {
        owner_.clear();
        head_ = tail_ = nullptr;
        size_ = 0;
    }

    // Moves a single node out of this list without destroying it.
    std::unique_ptr<Node> detach(Node* node) {
        if (node == nullptr) return nullptr;
        for (auto it = owner_.begin(); it != owner_.end(); ++it) {
            if (it->get() == node) {
                std::unique_ptr<Node> owned = std::move(*it);
                owner_.erase(it);
                if (node->prev != nullptr) node->prev->next = node->next;
                if (node->next != nullptr) node->next->prev = node->prev;
                if (head_ == node) head_ = node->next;
                if (tail_ == node) tail_ = node->prev;
                node->next = nullptr;
                node->prev = nullptr;
                --size_;
                return owned;
            }
        }
        return nullptr;
    }

    void adopt(std::unique_ptr<Node> node) {
        if (!node) return;
        if (tail_ == nullptr) {
            head_ = tail_ = node.get();
        } else {
            node->prev = tail_;
            tail_->next = node.get();
            tail_ = node.get();
        }
        ++size_;
        owner_.push_back(std::move(node));
    }

    template <typename Fn>
    void for_each(Fn&& fn) const {
        for (Node* node = head_; node != nullptr; node = node->next) fn(node->value);
    }

private:
    Node* make_node(const T& value) {
        auto owned = std::make_unique<Node>();
        owned->value = value;
        Node* raw = owned.get();
        owner_.push_back(std::move(owned));
        return raw;
    }

    void unlink(Node* node) {
        for (auto it = owner_.begin(); it != owner_.end(); ++it) {
            if (it->get() == node) {
                if (node->prev != nullptr) node->prev->next = node->next;
                if (node->next != nullptr) node->next->prev = node->prev;
                if (head_ == node) head_ = node->next;
                if (tail_ == node) tail_ = node->prev;
                owner_.erase(it);
                --size_;
                return;
            }
        }
    }

    std::vector<std::unique_ptr<Node>> owner_;
    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    std::size_t size_ = 0;
};

// Merge two sorted lists by splicing nodes (not by copying values). The inputs
// are consumed; the merged list is returned.
template <typename T>
PointerList<T> merge_sorted_lists(PointerList<T>& left, PointerList<T>& right) {
    PointerList<T> merged;
    auto take = [&merged](PointerList<T>& source, typename PointerList<T>::Node* node) {
        merged.adopt(source.detach(node));
    };
    while (!left.empty() && !right.empty()) {
        if (left.head()->value <= right.head()->value) {
            take(left, left.head());
        } else {
            take(right, right.head());
        }
    }
    while (!left.empty()) take(left, left.head());
    while (!right.empty()) take(right, right.head());
    return merged;
}

// Floyd's tortoise-and-hare cycle detection. Returns the cycle entry node or
// nullptr when the list is acyclic. O(n) time, O(1) space.
template <typename T>
typename PointerList<T>::Node* detect_cycle(PointerList<T>& list) {
    auto* slow = list.head();
    auto* fast = list.head();
    while (fast != nullptr && fast->next != nullptr) {
        slow = slow->next;
        fast = fast->next->next;
        if (slow == fast) {
            slow = list.head();
            while (slow != fast) {
                slow = slow->next;
                fast = fast->next;
            }
            return slow;
        }
    }
    return nullptr;
}

// Length of the cycle starting at `entry`, or 0 when entry is null.
template <typename T>
std::size_t cycle_length(typename PointerList<T>::Node* entry) {
    if (entry == nullptr) return 0;
    std::size_t length = 1;
    for (auto* node = entry->next; node != entry; node = node->next) ++length;
    return length;
}

}  // namespace stms::ads
