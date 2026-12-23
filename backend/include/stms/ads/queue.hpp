#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>

#include "stms/ads/stack.hpp"

namespace stms::ads {

// ---------------------------------------------------------------------------
// Linked FIFO queue (Module 5). O(1) enqueue and dequeue.
// Lane queues in the simulation use this structure.
// ---------------------------------------------------------------------------
template <typename T>
class LinkedQueue {
public:
    LinkedQueue() = default;
    LinkedQueue(const LinkedQueue& other) {
        for (Node* node = other.head_; node != nullptr; node = node->next) push(node->value);
    }
    LinkedQueue& operator=(const LinkedQueue& other) {
        if (this != &other) {
            clear();
            for (Node* node = other.head_; node != nullptr; node = node->next) push(node->value);
        }
        return *this;
    }
    // Raw head/tail pointers: move must transfer ownership and null the source.
    LinkedQueue(LinkedQueue&& other) noexcept
        : head_(other.head_), tail_(other.tail_), size_(other.size_) {
        other.head_ = nullptr;
        other.tail_ = nullptr;
        other.size_ = 0;
    }
    LinkedQueue& operator=(LinkedQueue&& other) noexcept {
        if (this != &other) {
            clear();
            head_ = other.head_;
            tail_ = other.tail_;
            size_ = other.size_;
            other.head_ = nullptr;
            other.tail_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    void push(const T& value) {
        Node* node = new Node{value, nullptr};
        if (tail_ == nullptr) {
            head_ = tail_ = node;
        } else {
            tail_->next = node;
            tail_ = node;
        }
        ++size_;
    }

    std::optional<T> pop() {
        if (head_ == nullptr) return std::nullopt;
        std::unique_ptr<Node> node(head_);
        head_ = head_->next;
        if (head_ == nullptr) tail_ = nullptr;
        --size_;
        return node->value;
    }

    const T* front() const { return head_ != nullptr ? &head_->value : nullptr; }
    const T* back() const { return tail_ != nullptr ? &tail_->value : nullptr; }
    bool empty() const { return head_ == nullptr; }
    std::size_t size() const { return size_; }

    void clear() {
        while (head_ != nullptr) {
            Node* next = head_->next;
            delete head_;
            head_ = next;
        }
        tail_ = nullptr;
        size_ = 0;
    }

    ~LinkedQueue() { clear(); }

private:
    struct Node {
        T value;
        Node* next;
    };
    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    std::size_t size_ = 0;
};

// Stack implemented with two FIFO queues: push moves all elements so the most
// recent element is at the front. O(n) push, O(1) pop.
template <typename T>
class StackUsingQueues {
public:
    void push(const T& value) {
        primary_.push(value);
        while (!secondary_.empty()) {
            primary_.push(*secondary_.pop());
        }
        std::swap(primary_, secondary_);
    }

    std::optional<T> pop() { return secondary_.pop(); }
    const T* top() const { return secondary_.front(); }
    bool empty() const { return secondary_.empty(); }
    std::size_t size() const { return secondary_.size(); }

private:
    LinkedQueue<T> primary_;
    LinkedQueue<T> secondary_;
};

// Queue implemented with two LIFO stacks: amortised O(1) dequeue.
template <typename T>
class QueueUsingStacks {
public:
    void push(const T& value) { inbox_.push(value); }

    std::optional<T> pop() {
        if (outbox_.empty()) {
            while (!inbox_.empty()) outbox_.push(*inbox_.pop());
        }
        return outbox_.pop();
    }

    const T* front() {
        if (outbox_.empty()) {
            while (!inbox_.empty()) outbox_.push(*inbox_.pop());
        }
        return outbox_.peek();
    }

    bool empty() const { return inbox_.empty() && outbox_.empty(); }
    std::size_t size() const { return inbox_.size() + outbox_.size(); }

private:
    LinkedStack<T> inbox_;
    LinkedStack<T> outbox_;
};

}  // namespace stms::ads
