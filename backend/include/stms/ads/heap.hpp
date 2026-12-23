#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace stms::ads {

// ---------------------------------------------------------------------------
// Array-backed binary heap (Module 9).
//
// Compare(a, b) == true means `a` should be closer to the root than `b`.
// MaxHeap uses std::greater (largest on top), MinHeap uses std::less (smallest
// on top). The heap property is checked by is_valid_heap() in tests.
// ---------------------------------------------------------------------------
template <typename T, typename Compare>
class BinaryHeap {
public:
    BinaryHeap() = default;
    explicit BinaryHeap(Compare compare) : compare_(std::move(compare)) {}

    void insert(const T& value) {
        data_.push_back(value);
        sift_up(data_.size() - 1);
    }

    const T* top() const { return data_.empty() ? nullptr : &data_.front(); }

    std::optional<T> extract_root() {
        if (data_.empty()) return std::nullopt;
        T root = data_.front();
        data_.front() = data_.back();
        data_.pop_back();
        if (!data_.empty()) sift_down(0);
        return root;
    }

    // Bottom-up heap construction (Floyd's method): O(n).
    void build(const std::vector<T>& values, std::vector<std::vector<T>>* states = nullptr) {
        data_ = values;
        if (data_.empty()) return;
        for (std::size_t i = data_.size() / 2; i-- > 0;) {
            sift_down(i);
            // Optional snapshot of the array after each Floyd sift-down, used
            // by the ADS Lab to animate heap construction.
            if (states != nullptr) states->push_back(data_);
        }
    }

    // In-place heapsort using this heap. A MaxHeap yields descending order and
    // a MinHeap yields ascending order.
    std::vector<T> heap_sort() {
        std::vector<T> result;
        result.reserve(data_.size());
        while (!data_.empty()) {
            result.push_back(*extract_root());
        }
        return result;
    }

    void clear() { data_.clear(); }
    bool empty() const { return data_.empty(); }
    std::size_t size() const { return data_.size(); }
    const std::vector<T>& data() const { return data_; }

    bool is_valid_heap() const {
        for (std::size_t i = 1; i < data_.size(); ++i) {
            const std::size_t parent = (i - 1) / 2;
            // A child must never outrank its parent.
            if (compare_(data_[i], data_[parent])) return false;
        }
        return true;
    }

    // Used by the visualiser: array plus the sift operations that built it.
    static BinaryHeap from_values(const std::vector<T>& values, Compare compare) {
        BinaryHeap heap(std::move(compare));
        heap.build(values);
        return heap;
    }

private:
    void sift_up(std::size_t index) {
        while (index > 0) {
            const std::size_t parent = (index - 1) / 2;
            if (!compare_(data_[index], data_[parent])) break;
            std::swap(data_[index], data_[parent]);
            index = parent;
        }
    }

    void sift_down(std::size_t index) {
        const std::size_t count = data_.size();
        while (true) {
            const std::size_t left = 2 * index + 1;
            const std::size_t right = 2 * index + 2;
            std::size_t best = index;
            if (left < count && compare_(data_[left], data_[best])) best = left;
            if (right < count && compare_(data_[right], data_[best])) best = right;
            if (best == index) break;
            std::swap(data_[index], data_[best]);
            index = best;
        }
    }

    std::vector<T> data_;
    Compare compare_{};
};

template <typename T>
using MaxHeap = BinaryHeap<T, std::greater<T>>;

template <typename T>
using MinHeap = BinaryHeap<T, std::less<T>>;

// ---------------------------------------------------------------------------
// Priority queue backed by the custom binary heap (Module 10).
// Ties are broken by insertion sequence (FIFO) so processing is deterministic.
// ---------------------------------------------------------------------------
template <typename T, typename PriorityCompare>
class PriorityQueue {
public:
    struct Entry {
        T value{};
        long long sequence = 0;
    };

    explicit PriorityQueue(PriorityCompare compare) : compare_(std::move(compare)) {}

    void push(const T& value) {
        Entry entry{value, next_sequence_++};
        entries_.push_back(entry);
        sift_up(entries_.size() - 1);
    }

    std::optional<T> pop() {
        if (entries_.empty()) return std::nullopt;
        T value = entries_.front().value;
        entries_.front() = entries_.back();
        entries_.pop_back();
        if (!entries_.empty()) sift_down(0);
        return value;
    }

    const T* top() const { return entries_.empty() ? nullptr : &entries_.front().value; }
    bool empty() const { return entries_.empty(); }
    std::size_t size() const { return entries_.size(); }
    void clear() {
        entries_.clear();
        next_sequence_ = 0;
    }

    std::vector<T> snapshot() const {
        std::vector<T> values;
        values.reserve(entries_.size());
        for (const Entry& entry : entries_) values.push_back(entry.value);
        return values;
    }

private:
    bool higher(const Entry& a, const Entry& b) const {
        if (compare_(a.value, b.value)) return true;
        if (compare_(b.value, a.value)) return false;
        return a.sequence < b.sequence;
    }

    void sift_up(std::size_t index) {
        while (index > 0) {
            const std::size_t parent = (index - 1) / 2;
            if (!higher(entries_[index], entries_[parent])) break;
            std::swap(entries_[index], entries_[parent]);
            index = parent;
        }
    }

    void sift_down(std::size_t index) {
        const std::size_t count = entries_.size();
        while (true) {
            const std::size_t left = 2 * index + 1;
            const std::size_t right = 2 * index + 2;
            std::size_t best = index;
            if (left < count && higher(entries_[left], entries_[best])) best = left;
            if (right < count && higher(entries_[right], entries_[best])) best = right;
            if (best == index) break;
            std::swap(entries_[index], entries_[best]);
            index = best;
        }
    }

    std::vector<Entry> entries_;
    PriorityCompare compare_{};
    long long next_sequence_ = 0;
};

}  // namespace stms::ads
