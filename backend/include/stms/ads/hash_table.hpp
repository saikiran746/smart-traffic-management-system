#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace stms::ads {

// ---------------------------------------------------------------------------
// Separate-chaining hash table (Module 1).
//
// Invariants:
//  * every bucket is either empty or the head of a singly linked chain;
//  * size_ counts live entries only;
//  * the table resizes when load_factor() exceeds max_load_factor.
// The implementation is deliberately hand-written: buckets own raw chain
// nodes and the destructor releases them. It is not std::unordered_map.
// ---------------------------------------------------------------------------
template <typename Key, typename Value>
class ChainingHashTable {
public:
    explicit ChainingHashTable(std::size_t initial_capacity = 16, double max_load = 0.75)
        : buckets_(initial_capacity == 0 ? 16 : initial_capacity), max_load_(max_load) {}

    ~ChainingHashTable() { clear(); }

    ChainingHashTable(const ChainingHashTable& other) { copy_from(other); }
    ChainingHashTable& operator=(const ChainingHashTable& other) {
        if (this != &other) {
            clear();
            buckets_.assign(other.buckets_.size(), nullptr);
            max_load_ = other.max_load_;
            copy_from(other);
        }
        return *this;
    }
    ChainingHashTable(ChainingHashTable&& other) noexcept
        : buckets_(std::move(other.buckets_)), size_(other.size_), max_load_(other.max_load_) {
        other.buckets_.assign(16, nullptr);
        other.size_ = 0;
    }
    ChainingHashTable& operator=(ChainingHashTable&& other) noexcept {
        if (this != &other) {
            clear();
            buckets_ = std::move(other.buckets_);
            size_ = other.size_;
            max_load_ = other.max_load_;
            other.buckets_.assign(16, nullptr);
            other.size_ = 0;
        }
        return *this;
    }

    // Inserts a new key or overwrites the existing value. Returns true when a
    // new key was inserted.
    bool insert(const Key& key, const Value& value) {
        if (static_cast<double>(size_ + 1) / static_cast<double>(buckets_.size()) > max_load_) {
            rehash(buckets_.size() * 2);
        }
        const std::size_t index = bucket_for(key);
        for (Node* node = buckets_[index]; node != nullptr; node = node->next) {
            if (node->key == key) {
                node->value = value;
                return false;
            }
        }
        buckets_[index] = new Node{key, value, buckets_[index]};
        ++size_;
        return true;
    }

    bool contains(const Key& key) const { return find(key) != nullptr; }

    Value* find(const Key& key) {
        const std::size_t index = bucket_for(key);
        for (Node* node = buckets_[index]; node != nullptr; node = node->next) {
            if (node->key == key) return &node->value;
        }
        return nullptr;
    }

    const Value* find(const Key& key) const {
        const std::size_t index = bucket_for(key);
        for (const Node* node = buckets_[index]; node != nullptr; node = node->next) {
            if (node->key == key) return &node->value;
        }
        return nullptr;
    }

    bool remove(const Key& key) {
        const std::size_t index = bucket_for(key);
        Node* previous = nullptr;
        Node* current = buckets_[index];
        while (current != nullptr) {
            if (current->key == key) {
                if (previous == nullptr) {
                    buckets_[index] = current->next;
                } else {
                    previous->next = current->next;
                }
                delete current;
                --size_;
                return true;
            }
            previous = current;
            current = current->next;
        }
        return false;
    }

    void clear() {
        for (Node*& bucket : buckets_) {
            Node* node = bucket;
            while (node != nullptr) {
                Node* next = node->next;
                delete node;
                node = next;
            }
            bucket = nullptr;
        }
        size_ = 0;
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    std::size_t capacity() const { return buckets_.size(); }
    double load_factor() const {
        return buckets_.empty() ? 0.0
                                : static_cast<double>(size_) / static_cast<double>(buckets_.size());
    }

    // Number of entries in each bucket, used by the ADS Lab visualiser.
    std::vector<std::size_t> bucket_lengths() const {
        std::vector<std::size_t> lengths;
        lengths.reserve(buckets_.size());
        for (const Node* bucket : buckets_) {
            std::size_t length = 0;
            for (const Node* node = bucket; node != nullptr; node = node->next) ++length;
            lengths.push_back(length);
        }
        return lengths;
    }

    template <typename Fn>
    void for_each(Fn&& fn) const {
        for (const Node* bucket : buckets_) {
            for (const Node* node = bucket; node != nullptr; node = node->next) {
                fn(node->key, node->value);
            }
        }
    }

private:
    struct Node {
        Key key;
        Value value;
        Node* next = nullptr;
    };

    std::size_t bucket_for(const Key& key) const {
        return std::hash<Key>{}(key) % buckets_.size();
    }

    void rehash(std::size_t new_capacity) {
        std::vector<Node*> new_buckets(new_capacity, nullptr);
        for (Node* bucket : buckets_) {
            Node* node = bucket;
            while (node != nullptr) {
                Node* next = node->next;
                const std::size_t index = std::hash<Key>{}(node->key) % new_capacity;
                node->next = new_buckets[index];
                new_buckets[index] = node;
                node = next;
            }
        }
        buckets_ = std::move(new_buckets);
    }

    void copy_from(const ChainingHashTable& other) {
        other.for_each([this](const Key& key, const Value& value) { insert(key, value); });
    }

    std::vector<Node*> buckets_;
    std::size_t size_ = 0;
    double max_load_ = 0.75;
};

// ---------------------------------------------------------------------------
// Open-addressing hash table with linear probing and tombstones (Module 1).
// ---------------------------------------------------------------------------
template <typename Key, typename Value>
class OpenAddressingHashTable {
public:
    explicit OpenAddressingHashTable(std::size_t initial_capacity = 16)
        : slots_(initial_capacity == 0 ? 16 : initial_capacity) {}

    bool insert(const Key& key, const Value& value) {
        if (static_cast<double>(size_ + tombstones_ + 1) / static_cast<double>(slots_.size()) > 0.7) {
            rehash(slots_.size() * 2);
        }
        std::size_t index = hash_for(key);
        std::optional<std::size_t> tombstone;
        for (std::size_t probe = 0; probe < slots_.size(); ++probe) {
            Slot& slot = slots_[(index + probe) % slots_.size()];
            if (!slot.entry.has_value() && !slot.tombstone) {
                Slot& target = tombstone.has_value() ? slots_[*tombstone] : slot;
                if (tombstone.has_value()) --tombstones_;
                target.entry = std::make_pair(key, value);
                target.tombstone = false;
                ++size_;
                return true;
            }
            if (slot.tombstone && !tombstone.has_value()) tombstone = (index + probe) % slots_.size();
            if (slot.entry.has_value() && slot.entry->first == key) {
                slot.entry->second = value;
                return false;
            }
        }
        // Table effectively full of tombstones: force a resize and retry once.
        rehash(slots_.size() * 2);
        return insert(key, value);
    }

    Value* find(const Key& key) {
        std::size_t index = hash_for(key);
        for (std::size_t probe = 0; probe < slots_.size(); ++probe) {
            Slot& slot = slots_[(index + probe) % slots_.size()];
            if (!slot.entry.has_value() && !slot.tombstone) return nullptr;
            if (slot.entry.has_value() && slot.entry->first == key) return &slot.entry->second;
        }
        return nullptr;
    }

    const Value* find(const Key& key) const {
        return const_cast<OpenAddressingHashTable*>(this)->find(key);
    }

    bool contains(const Key& key) const { return find(key) != nullptr; }

    bool remove(const Key& key) {
        std::size_t index = hash_for(key);
        for (std::size_t probe = 0; probe < slots_.size(); ++probe) {
            Slot& slot = slots_[(index + probe) % slots_.size()];
            if (!slot.entry.has_value() && !slot.tombstone) return false;
            if (slot.entry.has_value() && slot.entry->first == key) {
                slot.entry.reset();
                slot.tombstone = true;
                --size_;
                ++tombstones_;
                return true;
            }
        }
        return false;
    }

    std::size_t size() const { return size_; }
    std::size_t capacity() const { return slots_.size(); }
    double load_factor() const {
        return static_cast<double>(size_) / static_cast<double>(slots_.size());
    }
    std::size_t tombstones() const { return tombstones_; }

    // Exact slot contents for the ADS Lab visualiser. Empty optional and
    // tombstone=false is FREE; empty optional and tombstone=true is DELETED.
    std::vector<std::optional<std::pair<Key, Value>>> entries_by_slot() const {
        std::vector<std::optional<std::pair<Key, Value>>> entries;
        entries.reserve(slots_.size());
        for (const Slot& slot : slots_) {
            if (slot.entry.has_value()) {
                entries.push_back(*slot.entry);
            } else {
                entries.push_back(std::nullopt);
            }
        }
        return entries;
    }

    // 0 = empty, 1 = occupied, 2 = tombstone (for visualisation).
    std::vector<int> slot_states() const {
        std::vector<int> states;
        states.reserve(slots_.size());
        for (const Slot& slot : slots_) {
            states.push_back(slot.entry.has_value() ? 1 : (slot.tombstone ? 2 : 0));
        }
        return states;
    }

    template <typename Fn>
    void for_each(Fn&& fn) const {
        for (const Slot& slot : slots_) {
            if (slot.entry.has_value()) fn(slot.entry->first, slot.entry->second);
        }
    }

private:
    struct Slot {
        std::optional<std::pair<Key, Value>> entry;
        bool tombstone = false;
    };

    std::size_t hash_for(const Key& key) const {
        return std::hash<Key>{}(key) % slots_.size();
    }

    void rehash(std::size_t new_capacity) {
        std::vector<Slot> old = std::move(slots_);
        slots_.assign(new_capacity, Slot{});
        size_ = 0;
        tombstones_ = 0;
        for (Slot& slot : old) {
            if (slot.entry.has_value()) insert(slot.entry->first, slot.entry->second);
        }
    }

    std::vector<Slot> slots_;
    std::size_t size_ = 0;
    std::size_t tombstones_ = 0;
};

}  // namespace stms::ads
