#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "stms/ads/linked_list.hpp"

namespace stms::ads {

// ---------------------------------------------------------------------------
// Classic linked-list algorithms from Module 3 that do not naturally occur in
// the traffic engine. They are implemented here so the ADS Lab can demonstrate
// every syllabus operation with real code and real traces.
// ---------------------------------------------------------------------------

// Adds two non-negative integers whose digits are stored least-significant
// digit first in singly linked lists. Returns the sum in the same format.
// O(max(m, n)) time, O(max(m, n)) space for the result.
template <typename T>
PointerList<T> add_two_numbers(const PointerList<T>& a, const PointerList<T>& b,
                               std::vector<std::string>* steps = nullptr) {
    PointerList<T> result;
    auto* pa = a.head();
    auto* pb = b.head();
    T carry = 0;
    std::size_t position = 0;
    while (pa != nullptr || pb != nullptr || carry != 0) {
        T sum = carry;
        const T da = pa != nullptr ? pa->value : 0;
        const T db = pb != nullptr ? pb->value : 0;
        sum += da + db;
        const T digit = static_cast<T>(sum % 10);
        carry = static_cast<T>(sum / 10);
        result.push_back(digit);
        if (steps != nullptr) {
            steps->push_back("digit " + std::to_string(position) + ": " + std::to_string(da) +
                             " + " + std::to_string(db) + " + carry -> result " +
                             std::to_string(digit) + ", new carry " + std::to_string(carry));
        }
        if (pa != nullptr) pa = pa->next;
        if (pb != nullptr) pb = pb->next;
        ++position;
    }
    return result;
}

// Intersection of two sorted lists: keeps values present in both. Nodes of the
// result are freshly allocated; the inputs are not modified. O(m + n) time.
template <typename T>
PointerList<T> intersect_sorted_lists(const PointerList<T>& a, const PointerList<T>& b,
                                      std::vector<std::string>* steps = nullptr) {
    PointerList<T> result;
    auto* pa = a.head();
    auto* pb = b.head();
    while (pa != nullptr && pb != nullptr) {
        if (steps != nullptr) {
            steps->push_back("compare " + std::to_string(pa->value) + " and " +
                             std::to_string(pb->value));
        }
        if (pa->value == pb->value) {
            result.push_back(pa->value);
            if (steps != nullptr) steps->push_back("match -> append " + std::to_string(pa->value));
            pa = pa->next;
            pb = pb->next;
        } else if (pa->value < pb->value) {
            pa = pa->next;
        } else {
            pb = pb->next;
        }
    }
    return result;
}

// Flattens a multilevel doubly linked list where each node may own a child
// list. The child chain is spliced directly after its parent node, in place.
// O(n) total time and O(1) extra space beyond the node pool.
class MultiLevelList {
public:
    struct Node {
        int value = 0;
        Node* next = nullptr;
        Node* prev = nullptr;
        Node* child = nullptr;
    };

    Node* append(Node*& tail, int value) {
        auto owned = std::make_unique<Node>();
        owned->value = value;
        Node* raw = owned.get();
        pool_.push_back(std::move(owned));
        if (tail == nullptr) {
            head_ = raw;
        } else {
            tail->next = raw;
            raw->prev = tail;
        }
        tail = raw;
        return raw;
    }

    Node* head() const { return head_; }

    // Appends a child node to `parent`'s child chain. The node joins the same
    // owner pool so the whole multilevel list shares one lifetime.
    Node* add_child(Node* parent, int value) {
        auto owned = std::make_unique<Node>();
        owned->value = value;
        Node* raw = owned.get();
        pool_.push_back(std::move(owned));
        if (parent->child == nullptr) {
            parent->child = raw;
        } else {
            Node* tail = parent->child;
            while (tail->next != nullptr) tail = tail->next;
            tail->next = raw;
            raw->prev = tail;
        }
        return raw;
    }

    // Returns the flattened order for inspection.
    std::vector<int> flatten(std::vector<std::string>* steps = nullptr) {
        Node* current = head_;
        while (current != nullptr) {
            if (current->child == nullptr) {
                current = current->next;
                continue;
            }
            Node* child = current->child;
            child->prev = current;
            Node* child_tail = child;
            while (child_tail->next != nullptr) child_tail = child_tail->next;
            Node* next = current->next;
            child_tail->next = next;
            if (next != nullptr) next->prev = child_tail;
            current->next = child;
            current->child = nullptr;
            if (steps != nullptr) {
                steps->push_back("splice child list of " + std::to_string(current->value) +
                                 " (values " + std::to_string(child->value) + ".." +
                                 std::to_string(child_tail->value) + ") after its parent; continue at " +
                                 std::to_string(child->value));
            }
            current = child;
        }
        std::vector<int> order;
        for (Node* node = head_; node != nullptr; node = node->next) order.push_back(node->value);
        return order;
    }

private:
    std::vector<std::unique_ptr<Node>> pool_;
    Node* head_ = nullptr;
};

// Singly circular linked list (Module 2). A single tail pointer refers to the
// last node, and tail->next is the head; the list is closed into a ring.
// Traversal terminates when the walk returns to the head.
template <typename T>
class CircularList {
public:
    struct Node {
        T value{};
        Node* next = nullptr;
    };

    CircularList() = default;
    CircularList(const CircularList& other) {
        for (std::size_t i = 0; i < other.size_; ++i) push_back(other.at(i));
    }
    CircularList& operator=(const CircularList& other) {
        if (this != &other) {
            clear();
            for (std::size_t i = 0; i < other.size_; ++i) push_back(other.at(i));
        }
        return *this;
    }
    CircularList(CircularList&&) = delete;
    CircularList& operator=(CircularList&&) = delete;
    ~CircularList() { clear(); }

    void push_back(const T& value) {
        Node* node = new Node{value, nullptr};
        if (tail_ == nullptr) {
            node->next = node;
            tail_ = node;
        } else {
            node->next = tail_->next;
            tail_->next = node;
            tail_ = node;
        }
        ++size_;
    }

    void push_front(const T& value) {
        Node* node = new Node{value, nullptr};
        if (tail_ == nullptr) {
            node->next = node;
            tail_ = node;
        } else {
            node->next = tail_->next;
            tail_->next = node;
        }
        ++size_;
    }

    bool insert_at(std::size_t index, const T& value) {
        if (index > size_) return false;
        if (index == 0) {
            push_front(value);
            return true;
        }
        if (index == size_) {
            push_back(value);
            return true;
        }
        Node* previous = node_at(index - 1);
        Node* node = new Node{value, previous->next};
        previous->next = node;
        ++size_;
        return true;
    }

    bool erase_at(std::size_t index) {
        if (index >= size_) return false;
        Node* previous = index == 0 ? tail_ : node_at(index - 1);
        Node* target = previous->next;
        previous->next = target->next;
        if (target == tail_) tail_ = (target == previous) ? nullptr : previous;
        delete target;
        --size_;
        if (size_ == 0) tail_ = nullptr;
        return true;
    }

    bool remove_value(const T& value) {
        if (tail_ == nullptr) return false;
        Node* previous = tail_;
        Node* current = tail_->next;
        for (std::size_t i = 0; i < size_; ++i) {
            if (current->value == value) {
                previous->next = current->next;
                if (current == tail_) tail_ = previous;
                delete current;
                --size_;
                if (size_ == 0) tail_ = nullptr;
                return true;
            }
            previous = current;
            current = current->next;
        }
        return false;
    }

    Node* head() const { return tail_ == nullptr ? nullptr : tail_->next; }
    Node* tail() const { return tail_; }
    Node* node_at(std::size_t index) const {
        if (index >= size_) return nullptr;
        Node* node = tail_->next;
        for (std::size_t i = 0; i < index; ++i) node = node->next;
        return node;
    }
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }

    // Walks at most `limit` links and detects whether the walk returned to the
    // head after exactly `size_` steps (a well-formed ring).
    std::vector<T> to_vector(std::size_t* visited_out = nullptr, bool* closed_out = nullptr) const {
        std::vector<T> out;
        if (tail_ == nullptr) {
            if (visited_out != nullptr) *visited_out = 0;
            if (closed_out != nullptr) *closed_out = true;
            return out;
        }
        Node* node = tail_->next;
        bool closed = false;
        for (std::size_t i = 0; i < size_; ++i) {
            out.push_back(node->value);
            node = node->next;
            if (node == tail_->next) {
                closed = (i + 1 == size_);
                break;
            }
        }
        if (visited_out != nullptr) *visited_out = out.size();
        if (closed_out != nullptr) *closed_out = closed;
        return out;
    }

    void clear() {
        if (tail_ == nullptr) {
            size_ = 0;
            return;
        }
        Node* node = tail_->next;
        for (std::size_t i = 0; i < size_; ++i) {
            Node* next = node->next;
            delete node;
            node = next;
        }
        tail_ = nullptr;
        size_ = 0;
    }

private:
    T at(std::size_t index) const { return node_at(index)->value; }

    Node* tail_ = nullptr;
    std::size_t size_ = 0;
};

}  // namespace stms::ads
