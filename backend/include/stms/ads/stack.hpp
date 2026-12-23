#pragma once

#include <cctype>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace stms::ads {

// ---------------------------------------------------------------------------
// Linked-list stack (Module 4). LIFO, O(1) push/pop/peek.
// ---------------------------------------------------------------------------
template <typename T>
class LinkedStack {
public:
    LinkedStack() = default;
    LinkedStack(const LinkedStack& other) {
        // Copy preserving LIFO order: collect values top-first, then push them
        // back in reverse so the copy has the same top.
        std::vector<T> values;
        for (Node* node = other.top_; node != nullptr; node = node->next) values.push_back(node->value);
        for (auto it = values.rbegin(); it != values.rend(); ++it) push(*it);
    }
    LinkedStack& operator=(const LinkedStack& other) {
        if (this != &other) {
            clear();
            std::vector<T> values;
            for (Node* node = other.top_; node != nullptr; node = node->next) values.push_back(node->value);
            for (auto it = values.rbegin(); it != values.rend(); ++it) push(*it);
        }
        return *this;
    }
    // Raw `top_` means the default move constructor would copy the pointer and
    // both objects would delete the same nodes, so moves null the source.
    LinkedStack(LinkedStack&& other) noexcept
        : top_(other.top_), size_(other.size_) {
        other.top_ = nullptr;
        other.size_ = 0;
    }
    LinkedStack& operator=(LinkedStack&& other) noexcept {
        if (this != &other) {
            clear();
            top_ = other.top_;
            size_ = other.size_;
            other.top_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    void push(const T& value) { top_ = new Node{value, top_}; ++size_; }

    std::optional<T> pop() {
        if (top_ == nullptr) return std::nullopt;
        std::unique_ptr<Node> node(top_);
        top_ = top_->next;
        --size_;
        return node->value;
    }

    const T* peek() const { return top_ != nullptr ? &top_->value : nullptr; }
    bool empty() const { return top_ == nullptr; }
    std::size_t size() const { return size_; }

    void clear() {
        while (top_ != nullptr) {
            Node* next = top_->next;
            delete top_;
            top_ = next;
        }
        size_ = 0;
    }

    std::vector<T> to_vector() const {  // top-first
        std::vector<T> values;
        for (Node* node = top_; node != nullptr; node = node->next) values.push_back(node->value);
        return values;
    }

    ~LinkedStack() { clear(); }

private:
    struct Node {
        T value;
        Node* next;
    };
    Node* top_ = nullptr;
    std::size_t size_ = 0;
};

// ---------------------------------------------------------------------------
// Min Stack: every push stores the current minimum alongside the value, so
// get_min() is O(1). Implemented as two parallel linked stacks.
// ---------------------------------------------------------------------------
template <typename T>
class MinStack {
public:
    void push(const T& value) {
        values_.push(value);
        const T* current_min = mins_.peek();
        mins_.push(current_min == nullptr || value < *current_min ? value : *current_min);
    }

    std::optional<T> pop() {
        auto value = values_.pop();
        if (value.has_value()) mins_.pop();
        return value;
    }

    const T* top() const { return values_.peek(); }
    const T* min() const { return mins_.peek(); }
    bool empty() const { return values_.empty(); }
    std::size_t size() const { return values_.size(); }

private:
    LinkedStack<T> values_;
    LinkedStack<T> mins_;
};

// ---------------------------------------------------------------------------
// Expression utilities (Module 4): balanced symbols, infix -> postfix,
// postfix evaluation. Operators supported: + - * / ^ and parentheses.
// ---------------------------------------------------------------------------

struct ExpressionResult {
    bool ok = false;
    std::string error;
    std::string value;  // postfix expression or evaluation result
    std::vector<std::string> steps;
};

inline int operator_precedence(char op) {
    switch (op) {
        case '^': return 3;
        case '*':
        case '/': return 2;
        case '+':
        case '-': return 1;
        default: return 0;
    }
}

inline bool is_operator(char c) {
    return c == '+' || c == '-' || c == '*' || c == '/' || c == '^';
}

inline ExpressionResult check_balanced(const std::string& text) {
    ExpressionResult result;
    LinkedStack<char> stack;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '(' || c == '[' || c == '{') {
            stack.push(c);
            result.steps.push_back("push '" + std::string(1, c) + "' at index " + std::to_string(i));
        } else if (c == ')' || c == ']' || c == '}') {
            const char expected = c == ')' ? '(' : (c == ']' ? '[' : '{');
            const char* top = stack.peek();
            if (top == nullptr || *top != expected) {
                result.error = "Mismatched '" + std::string(1, c) + "' at index " + std::to_string(i);
                return result;
            }
            stack.pop();
            result.steps.push_back("pop '" + std::string(1, expected) + "' matching index " +
                                   std::to_string(i));
        }
    }
    if (!stack.empty()) {
        result.error = "Unclosed '" + std::string(1, *stack.peek()) + "'";
        return result;
    }
    result.ok = true;
    result.steps.push_back("balanced");
    return result;
}

inline ExpressionResult infix_to_postfix(const std::string& infix) {
    ExpressionResult result;
    LinkedStack<char> operators;
    std::string output;
    for (std::size_t i = 0; i < infix.size(); ++i) {
        const char c = infix[i];
        if (std::isspace(static_cast<unsigned char>(c))) continue;
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '.') {
            output.push_back(c);
            while (i + 1 < infix.size() &&
                   (std::isalnum(static_cast<unsigned char>(infix[i + 1])) || infix[i + 1] == '.')) {
                output.push_back(infix[++i]);
            }
            output.push_back(' ');
            result.steps.push_back(std::string("emit operand ") + c);
        } else if (c == '(') {
            operators.push(c);
            result.steps.push_back("push '('");
        } else if (c == ')') {
            while (!operators.empty() && *operators.peek() != '(') {
                output.push_back(*operators.pop());
                output.push_back(' ');
            }
            if (operators.empty()) {
                result.error = "Unmatched ')' at index " + std::to_string(i);
                return result;
            }
            operators.pop();
            result.steps.push_back("pop until '('");
        } else if (is_operator(c)) {
            while (!operators.empty() && *operators.peek() != '(' &&
                   (operator_precedence(*operators.peek()) > operator_precedence(c) ||
                    (operator_precedence(*operators.peek()) == operator_precedence(c) && c != '^'))) {
                output.push_back(*operators.pop());
                output.push_back(' ');
            }
            operators.push(c);
            result.steps.push_back(std::string("push operator ") + c);
        } else {
            result.error = "Unsupported character '" + std::string(1, c) + "'";
            return result;
        }
    }
    while (!operators.empty()) {
        if (*operators.peek() == '(') {
            result.error = "Unmatched '('";
            return result;
        }
        output.push_back(*operators.pop());
        output.push_back(' ');
    }
    if (!output.empty() && output.back() == ' ') output.pop_back();
    result.ok = true;
    result.value = output;
    return result;
}

inline ExpressionResult evaluate_postfix(const std::string& postfix) {
    ExpressionResult result;
    LinkedStack<double> stack;
    std::size_t i = 0;
    while (i < postfix.size()) {
        if (std::isspace(static_cast<unsigned char>(postfix[i]))) {
            ++i;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(postfix[i])) || postfix[i] == '.') {
            double value = 0.0;
            bool fraction = false;
            double scale = 0.1;
            while (i < postfix.size() &&
                   (std::isdigit(static_cast<unsigned char>(postfix[i])) || postfix[i] == '.')) {
                if (postfix[i] == '.') {
                    fraction = true;
                } else if (!fraction) {
                    value = value * 10 + (postfix[i] - '0');
                } else {
                    value += (postfix[i] - '0') * scale;
                    scale *= 0.1;
                }
                ++i;
            }
            stack.push(value);
            result.steps.push_back("push " + std::to_string(value));
        } else if (is_operator(postfix[i])) {
            const char op = postfix[i++];
            auto right = stack.pop();
            auto left = stack.pop();
            if (!left.has_value() || !right.has_value()) {
                result.error = "Operator '" + std::string(1, op) + "' has insufficient operands";
                return result;
            }
            double value = 0.0;
            switch (op) {
                case '+': value = *left + *right; break;
                case '-': value = *left - *right; break;
                case '*': value = *left * *right; break;
                case '/':
                    if (*right == 0.0) {
                        result.error = "Division by zero";
                        return result;
                    }
                    value = *left / *right;
                    break;
                case '^': {
                    double acc = 1.0;
                    for (int e = 0; e < static_cast<int>(*right); ++e) acc *= *left;
                    value = acc;
                    break;
                }
                default: break;
            }
            stack.push(value);
            result.steps.push_back(std::string("apply ") + op + " -> " + std::to_string(value));
        } else {
            result.error = "Unexpected character '" + std::string(1, postfix[i]) + "'";
            return result;
        }
    }
    if (stack.size() != 1) {
        result.error = "Malformed postfix expression";
        return result;
    }
    result.ok = true;
    result.value = std::to_string(*stack.peek());
    return result;
}

}  // namespace stms::ads
