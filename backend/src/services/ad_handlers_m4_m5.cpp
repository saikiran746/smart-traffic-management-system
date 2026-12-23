#include "ad_internal.hpp"

#include "stms/ads/queue.hpp"
#include "stms/ads/stack.hpp"
#include "stms/ads/window.hpp"

namespace stms::services::adlab {

namespace {

json stack_of_chars(const ads::LinkedStack<char>& stack) {
    json out = json::array();
    const std::vector<char> top_first = stack.to_vector();
    for (auto it = top_first.rbegin(); it != top_first.rend(); ++it) {
        out.push_back(std::string(1, *it));
    }
    return out;
}

json stack_of_doubles(const ads::LinkedStack<double>& stack) {
    json out = json::array();
    for (double value : stack.to_vector()) out.push_back(value);
    return out;
}

json stack_of_ints(const ads::LinkedStack<int>& stack) {
    json out = json::array();
    const std::vector<int> top_first = stack.to_vector();
    for (auto it = top_first.rbegin(); it != top_first.rend(); ++it) out.push_back(*it);
    return out;
}

std::string strip_trailing_space(const std::string& text) {
    std::string out = text;
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// ---------------------------------------------------------------------------
// Generic {op, value?} operation list parser used by stack and queue demos.
// ---------------------------------------------------------------------------
struct NamedOp {
    std::string op;
    long long value = 0;
};

std::vector<NamedOp> parse_named_ops(const json& in, FieldErrors& errors,
                                     const std::vector<std::string>& allowed,
                                     const std::vector<std::string>& value_required,
                                     std::size_t max_ops) {
    std::vector<NamedOp> ops;
    if (!in.contains("operations")) {
        errors.add("operations", "operations is required");
        return ops;
    }
    const json& arr = in.at("operations");
    if (!arr.is_array()) {
        errors.add("operations", "operations must be an array of {op, value} objects");
        return ops;
    }
    if (arr.empty() || arr.size() > max_ops) {
        errors.add("operations", "operations must contain between 1 and " + std::to_string(max_ops) +
                                     " items");
        return ops;
    }
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const std::string path = "operations[" + std::to_string(i) + "]";
        const json& item = arr[i];
        if (!item.is_object()) {
            errors.add(path, "Each operation must be an object {op, value}");
            continue;
        }
        reject_unknown(item, {"op", "value"}, errors, path);
        if (!item.contains("op") || !item.at("op").is_string()) {
            errors.add(path + ".op", "op is required and must be a string");
            continue;
        }
        NamedOp spec;
        spec.op = item.at("op").get<std::string>();
        bool known = false;
        for (const std::string& name : allowed) {
            if (name == spec.op) known = true;
        }
        if (!known) {
            std::string joined;
            for (std::size_t k = 0; k < allowed.size(); ++k) {
                if (k > 0) joined += ", ";
                joined += allowed[k];
            }
            errors.add(path + ".op", "Unsupported operation '" + spec.op + "'; allowed: " + joined);
            continue;
        }
        bool needs_value = false;
        for (const std::string& name : value_required) {
            if (name == spec.op) needs_value = true;
        }
        bool valid = true;
        if (item.contains("value")) {
            long long value = 0;
            if (!read_int_value(item.at("value"), value) || value < -1000000 || value > 1000000) {
                errors.add(path + ".value", "value must be an integer between -1000000 and 1000000");
                valid = false;
            } else {
                spec.value = value;
            }
        } else if (needs_value) {
            errors.add(path + ".value", "value is required for " + spec.op);
            valid = false;
        }
        if (valid) ops.push_back(spec);
    }
    return ops;
}

struct StackOpSpec {
    std::string op;
    long long value = 0;
};

std::vector<StackOpSpec> parse_stack_ops(const json& in, FieldErrors& errors, bool allow_min) {
    std::vector<std::string> allowed = {"PUSH", "POP", "PEEK"};
    if (allow_min) allowed.push_back("MIN");
    const auto named = parse_named_ops(in, errors, allowed, {"PUSH"}, 64);
    std::vector<StackOpSpec> ops;
    ops.reserve(named.size());
    for (const NamedOp& op : named) ops.push_back({op.op, op.value});
    return ops;
}

json min_stack_bottom_to_top(const ads::MinStack<int>& stack) {
    ads::MinStack<int> copy = stack;
    std::vector<int> top_first;
    while (!copy.empty()) top_first.push_back(*copy.pop());
    json out = json::array();
    for (auto it = top_first.rbegin(); it != top_first.rend(); ++it) out.push_back(*it);
    return out;
}

template <typename QueueSnapshot>
json json_array(const std::vector<int>& values) {
    json out = json::array();
    for (int value : values) out.push_back(value);
    return out;
}

}  // namespace

// ===========================================================================
// Module 4 - Stacks
// ===========================================================================
ExecResult h_linked_stack_ops(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"operations"}, errors);
    const auto ops = parse_stack_ops(in, errors, false);
    if (errors.any()) errors.raise();

    ads::LinkedStack<int> stack;
    TraceBuilder trace;
    trace.add("INITIALIZE", "Create an empty linked stack (top is null).",
              {{"stack", json::array()}, {"size", 0}});

    json results = json::array();
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const StackOpSpec& op = ops[i];
        json result_value = nullptr;
        std::string explanation;
        if (op.op == "PUSH") {
            const int value = static_cast<int>(op.value);
            stack.push(value);
            result_value = value;
            explanation = "Allocate a node holding " + std::to_string(value) +
                          " whose next pointer is the old top, then make it the new top (O(1)).";
        } else if (op.op == "POP") {
            const auto popped = stack.pop();
            result_value = popped.has_value() ? json(*popped) : json(nullptr);
            explanation = popped.has_value()
                              ? "Remove and return the top node (" + std::to_string(*popped) + ")."
                              : "The stack is empty, so pop returns null.";
        } else {  // PEEK
            const int* top = stack.peek();
            result_value = top != nullptr ? json(*top) : json(nullptr);
            explanation = top != nullptr ? "Inspect the top node (" + std::to_string(*top) + ") without removing it."
                                         : "The stack is empty, so peek returns null.";
        }
        trace.add(op.op, explanation,
                  {{"operation_index", static_cast<int>(i)},
                   {"op", op.op},
                   {"value", op.op == "PUSH" ? json(op.value) : json(nullptr)},
                   {"result", result_value},
                   {"stack", stack_of_ints(stack)},
                   {"size", stack.size()}});
        results.push_back({{"op", op.op}, {"result", result_value}, {"size", stack.size()}});
    }

    const int* top = stack.peek();
    ExecResult result;
    result.output = {{"final_stack", stack_of_ints(stack)},
                     {"size", stack.size()},
                     {"top", top != nullptr ? json(*top) : json(nullptr)},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_min_stack_ops(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"operations"}, errors);
    const auto ops = parse_stack_ops(in, errors, true);
    if (errors.any()) errors.raise();

    ads::MinStack<int> stack;
    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Create an empty MinStack: every push also pushes the running minimum onto a parallel stack, so MIN is O(1).",
              {{"stack", json::array()}, {"min", nullptr}, {"size", 0}});

    json results = json::array();
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const StackOpSpec& op = ops[i];
        json result_value = nullptr;
        std::string explanation;
        const int* min_ptr = stack.min();
        if (op.op == "PUSH") {
            const int value = static_cast<int>(op.value);
            const json previous_min = min_ptr != nullptr ? json(*min_ptr) : json(nullptr);
            stack.push(value);
            result_value = value;
            const int new_min = *stack.min();
            explanation = "Push " + std::to_string(value) + " onto the value stack and push min(" +
                          std::to_string(value) + ", previous minimum " +
                          (previous_min.is_null() ? std::string("none") : previous_min.dump()) +
                          ") = " + std::to_string(new_min) + " onto the minimum stack.";
        } else if (op.op == "POP") {
            const auto popped = stack.pop();
            result_value = popped.has_value() ? json(*popped) : json(nullptr);
            explanation = popped.has_value()
                              ? "Pop " + std::to_string(*popped) +
                                    " from BOTH stacks, restoring the previous minimum."
                              : "The stack is empty, so pop returns null.";
        } else if (op.op == "PEEK") {
            const int* top = stack.top();
            result_value = top != nullptr ? json(*top) : json(nullptr);
            explanation = top != nullptr ? "Inspect the top value (" + std::to_string(*top) + ")."
                                         : "The stack is empty, so peek returns null.";
        } else {  // MIN
            min_ptr = stack.min();
            result_value = min_ptr != nullptr ? json(*min_ptr) : json(nullptr);
            explanation = min_ptr != nullptr
                              ? "Read the top of the minimum stack: the smallest value currently held is " +
                                    std::to_string(*min_ptr) + " (O(1), no scan)."
                              : "The stack is empty, so the minimum is null.";
        }
        const int* current_min = stack.min();
        trace.add(op.op, explanation,
                  {{"operation_index", static_cast<int>(i)},
                   {"op", op.op},
                   {"value", op.op == "PUSH" ? json(op.value) : json(nullptr)},
                   {"result", result_value},
                   {"stack", min_stack_bottom_to_top(stack)},
                   {"min", current_min != nullptr ? json(*current_min) : json(nullptr)},
                   {"size", stack.size()}});
        results.push_back({{"op", op.op}, {"result", result_value}, {"size", stack.size()}});
    }

    const int* min_ptr = stack.min();
    ExecResult result;
    result.output = {{"final_stack", min_stack_bottom_to_top(stack)},
                     {"size", stack.size()},
                     {"min", min_ptr != nullptr ? json(*min_ptr) : json(nullptr)},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_balanced_symbols(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"expression"}, errors);
    const std::string expression = get_string(in, "expression", errors, true, "", 1, 256);
    if (errors.any()) errors.raise();

    // Authoritative verdict from the custom stack implementation.
    const ads::ExpressionResult verdict = ads::check_balanced(expression);

    TraceBuilder trace;
    ads::LinkedStack<char> stack;
    trace.add("INITIALIZE",
              "Scan the text left to right; opening brackets are pushed and closing brackets must match the top.",
              {{"stack", json::array()}});

    bool failed = false;
    for (std::size_t i = 0; i < expression.size(); ++i) {
        const char c = expression[i];
        const std::string cs(1, c);
        if (c == '(' || c == '[' || c == '{') {
            stack.push(c);
            trace.add("PUSH",
                      "Index " + std::to_string(i) + ": opening '" + cs + "' is pushed onto the stack.",
                      {{"index", static_cast<int>(i)}, {"char", cs}, {"stack", stack_of_chars(stack)}});
        } else if (c == ')' || c == ']' || c == '}') {
            const char expected = c == ')' ? '(' : (c == ']' ? '[' : '{');
            const char* top = stack.peek();
            if (top == nullptr || *top != expected) {
                failed = true;
                trace.add("MISMATCH",
                          "Index " + std::to_string(i) + ": closing '" + cs + "' expects '" +
                              std::string(1, expected) + "' on top, but " +
                              (top != nullptr ? "the top is '" + std::string(1, *top) + "'."
                                              : std::string("the stack is empty.")) +
                              " Verdict: unbalanced.",
                          {{"index", static_cast<int>(i)},
                           {"char", cs},
                           {"expected", std::string(1, expected)},
                           {"top", top != nullptr ? json(std::string(1, *top)) : json(nullptr)},
                           {"stack", stack_of_chars(stack)}});
                break;
            }
            stack.pop();
            trace.add("POP",
                      "Index " + std::to_string(i) + ": closing '" + cs + "' matches the top '" +
                          std::string(1, expected) + "'; pop it.",
                      {{"index", static_cast<int>(i)},
                       {"char", cs},
                       {"matched", std::string(1, expected)},
                       {"stack", stack_of_chars(stack)}});
        }
    }
    if (!failed && !verdict.ok) {
        trace.add("UNCLOSED",
                  "End of text reached but the stack still holds unclosed opening bracket(s): " +
                      verdict.error + ". Verdict: unbalanced.",
                  {{"stack", stack_of_chars(stack)}});
    } else if (!failed) {
        trace.add("RESULT",
                  "End of text reached with an empty stack: every bracket was matched in order. Verdict: balanced.",
                  {{"stack", json::array()}, {"balanced", true}});
    }

    const json remaining = stack_of_chars(stack);
    ExecResult result;
    result.output = {{"balanced", verdict.ok},
                     {"error", verdict.ok ? json(nullptr) : json(verdict.error)},
                     {"final_stack", remaining},
                     {"characters_checked", static_cast<int>(expression.size())}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_infix_to_postfix(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"expression"}, errors);
    const std::string expression = get_string(in, "expression", errors, true, "", 1, 128);
    if (errors.any()) errors.raise();

    const ads::ExpressionResult converted = ads::infix_to_postfix(expression);
    if (!converted.ok) {
        throw api::ApiError(400, "EXPRESSION_ERROR", "Invalid infix expression: " + converted.error,
                            {{"field", "expression"}, {"reason", converted.error}});
    }

    TraceBuilder trace;
    ads::LinkedStack<char> operators;
    std::string output;
    trace.add("INITIALIZE",
              "Scan the infix expression left to right: operands go straight to the output, operators wait on the stack.",
              {{"stack", json::array()}, {"output", ""}});

    for (std::size_t i = 0; i < expression.size(); ++i) {
        const char c = expression[i];
        if (std::isspace(static_cast<unsigned char>(c))) continue;
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '.') {
            std::string token(1, c);
            while (i + 1 < expression.size() &&
                   (std::isalnum(static_cast<unsigned char>(expression[i + 1])) ||
                    expression[i + 1] == '.')) {
                token.push_back(expression[++i]);
            }
            output += token + " ";
            trace.add("OUTPUT_OPERAND",
                      "Read operand '" + token + "'; operands are emitted immediately in order.",
                      {{"token", token}, {"stack", stack_of_chars(operators)},
                       {"output", strip_trailing_space(output)}});
        } else if (c == '(') {
            operators.push(c);
            trace.add("PUSH_OPERATOR",
                      "Read '('; push it onto the operator stack to mark the start of a grouped sub-expression.",
                      {{"operator", "("}, {"stack", stack_of_chars(operators)},
                       {"output", strip_trailing_space(output)}});
        } else if (c == ')') {
            while (!operators.empty() && *operators.peek() != '(') {
                const char op = *operators.pop();
                output.push_back(op);
                output.push_back(' ');
                trace.add("POP_OPERATOR",
                          "Read ')': pop '" + std::string(1, op) +
                              "' from the stack and append it to the output until '(' is on top.",
                          {{"operator", std::string(1, op)}, {"stack", stack_of_chars(operators)},
                           {"output", strip_trailing_space(output)}});
            }
            operators.pop();  // discard '('
            trace.add("DISCARD_PAREN",
                      "Discard the matching '(' from the stack; the grouped sub-expression is complete.",
                      {{"stack", stack_of_chars(operators)},
                       {"output", strip_trailing_space(output)}});
        } else if (ads::is_operator(c)) {
            const std::string cs(1, c);
            while (!operators.empty() && *operators.peek() != '(' &&
                   (ads::operator_precedence(*operators.peek()) > ads::operator_precedence(c) ||
                    (ads::operator_precedence(*operators.peek()) == ads::operator_precedence(c) &&
                     c != '^'))) {
                const char op = *operators.pop();
                output.push_back(op);
                output.push_back(' ');
                trace.add("POP_OPERATOR",
                          "The top operator '" + std::string(1, op) + "' has higher (or equal, left-associative) precedence than '" +
                              cs + "', so pop and append it first.",
                          {{"operator", std::string(1, op)}, {"stack", stack_of_chars(operators)},
                           {"output", strip_trailing_space(output)}});
            }
            operators.push(c);
            trace.add("PUSH_OPERATOR",
                      "Push operator '" + cs + "' onto the stack (precedence " +
                          std::to_string(ads::operator_precedence(c)) + ").",
                      {{"operator", cs}, {"stack", stack_of_chars(operators)},
                       {"output", strip_trailing_space(output)}});
        }
    }
    while (!operators.empty()) {
        const char op = *operators.pop();
        output.push_back(op);
        output.push_back(' ');
        trace.add("POP_OPERATOR",
                  "End of input: pop the remaining operator '" + std::string(1, op) + "'.",
                  {{"operator", std::string(1, op)}, {"stack", stack_of_chars(operators)},
                   {"output", strip_trailing_space(output)}});
    }
    const std::string postfix = strip_trailing_space(output);
    trace.add("RESULT", "Postfix expression: " + converted.value + ".",
              {{"infix", expression}, {"postfix", converted.value}});

    ExecResult result;
    result.output = {{"infix", expression},
                     {"postfix", converted.value},
                     {"tokens", split_whitespace(converted.value)}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_evaluate_postfix(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"expression"}, errors);
    const std::string expression = get_string(in, "expression", errors, true, "", 1, 128);
    if (errors.any()) errors.raise();

    const ads::ExpressionResult evaluated = ads::evaluate_postfix(expression);
    if (!evaluated.ok) {
        throw api::ApiError(400, "EXPRESSION_ERROR",
                            "Invalid postfix expression: " + evaluated.error,
                            {{"field", "expression"}, {"reason", evaluated.error}});
    }
    double final_value = 0.0;
    try {
        final_value = std::stod(evaluated.value);
    } catch (const std::exception&) {
        final_value = 0.0;
    }

    TraceBuilder trace;
    ads::LinkedStack<double> stack;
    trace.add("INITIALIZE",
              "Scan the postfix tokens left to right: push numbers, and an operator pops two values and pushes the result.",
              {{"stack", json::array()}});
    std::size_t i = 0;
    while (i < expression.size()) {
        if (std::isspace(static_cast<unsigned char>(expression[i]))) {
            ++i;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(expression[i])) || expression[i] == '.') {
            double value = 0.0;
            bool fraction = false;
            double scale = 0.1;
            std::string token;
            while (i < expression.size() &&
                   (std::isdigit(static_cast<unsigned char>(expression[i])) || expression[i] == '.')) {
                const char c = expression[i];
                token.push_back(c);
                if (c == '.') {
                    fraction = true;
                } else if (!fraction) {
                    value = value * 10.0 + (c - '0');
                } else {
                    value += (c - '0') * scale;
                    scale *= 0.1;
                }
                ++i;
            }
            stack.push(value);
            trace.add("PUSH_OPERAND",
                      "Read number '" + token + "' -> push " + format_number(value) + " onto the stack.",
                      {{"token", token}, {"value", value}, {"stack", stack_of_doubles(stack)}});
        } else if (ads::is_operator(expression[i])) {
            const char op = expression[i++];
            const double right = *stack.pop();
            const double left = *stack.pop();
            double computed = 0.0;
            switch (op) {
                case '+': computed = left + right; break;
                case '-': computed = left - right; break;
                case '*': computed = left * right; break;
                case '/': computed = right == 0.0 ? 0.0 : left / right; break;
                case '^': {
                    double power = 1.0;
                    for (int e = 0; e < static_cast<int>(right); ++e) power *= left;
                    computed = power;
                    break;
                }
                default: break;
            }
            stack.push(computed);
            trace.add("APPLY_OPERATOR",
                      "Operator '" + std::string(1, op) + "' pops " + format_number(right) +
                          " (right) then " + format_number(left) + " (left); " + format_number(left) +
                          " " + std::string(1, op) + " " + format_number(right) + " = " +
                          format_number(computed) + ", which is pushed back.",
                      {{"operator", std::string(1, op)},
                       {"left", left},
                       {"right", right},
                       {"result", computed},
                       {"stack", stack_of_doubles(stack)}});
        } else {
            ++i;  // unreachable for validated expressions
        }
    }
    trace.add("RESULT",
              "The scan ended with exactly one value on the stack: " + format_number(final_value) + ".",
              {{"result", final_value}, {"formatted", format_number(final_value)},
               {"stack", stack_of_doubles(stack)}});

    ExecResult result;
    result.output = {{"expression", expression},
                     {"result", final_value},
                     {"formatted", format_number(final_value)},
                     {"tokens", split_whitespace(expression)}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 5 - Monotonic stack and queues
// ===========================================================================
namespace {

ExecResult run_next_element(const json& in, FieldErrors& errors, bool greater) {
    reject_unknown(in, {"values"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 64, -1000000, 1000000);
    if (errors.any()) errors.raise();

    const std::vector<int>& v = values.values;
    const ads::MonotonicResult computed =
        greater ? ads::next_greater_element(v) : ads::next_smaller_element(v);

    TraceBuilder trace;
    ads::LinkedStack<std::size_t> stack;

    auto snapshot_indices = [&stack]() {
        json out = json::array();
        const std::vector<std::size_t> top_first = stack.to_vector();
        for (auto it = top_first.rbegin(); it != top_first.rend(); ++it) {
            out.push_back(static_cast<int>(*it));
        }
        return out;
    };
    auto snapshot_values = [&stack, &v]() {
        json out = json::array();
        const std::vector<std::size_t> top_first = stack.to_vector();
        for (auto it = top_first.rbegin(); it != top_first.rend(); ++it) out.push_back(v[*it]);
        return out;
    };

    const std::string word = greater ? "greater" : "smaller";
    const std::string answer_word = greater ? "next greater" : "next smaller";
    trace.add("INITIALIZE",
              "Scan left to right keeping a monotonic stack of indices whose " + answer_word +
                  " value has not been found yet. Stack holds indices; values are shown alongside.",
              {{"stack_indices", json::array()}, {"stack_values", json::array()}});

    for (std::size_t i = 0; i < v.size(); ++i) {
        while (!stack.empty() &&
               (greater ? v[*stack.peek()] < v[i] : v[*stack.peek()] > v[i])) {
            const std::size_t resolved = *stack.pop();
            trace.add("POP_RESOLVE",
                      "values[" + std::to_string(resolved) + "]=" + std::to_string(v[resolved]) +
                          " is resolved and popped: the first later " + word + " value is " +
                          std::to_string(v[i]) + " at index " + std::to_string(i) + ".",
                      {{"resolved_index", static_cast<int>(resolved)},
                       {"resolved_value", v[resolved]},
                       {"resolved_by_index", static_cast<int>(i)},
                       {"resolved_by_value", v[i]},
                       {"stack_indices", snapshot_indices()},
                       {"stack_values", snapshot_values()}});
        }
        stack.push(i);
        trace.add("PUSH",
                  "Push index " + std::to_string(i) + " (value " + std::to_string(v[i]) +
                      "); it waits for a later value " + word + " than " + std::to_string(v[i]) + ".",
                  {{"index", static_cast<int>(i)},
                   {"value", v[i]},
                   {"stack_indices", snapshot_indices()},
                   {"stack_values", snapshot_values()}});
    }
    json remaining = json::array();
    {
        const std::vector<std::size_t> top_first = stack.to_vector();
        for (auto it = top_first.rbegin(); it != top_first.rend(); ++it) {
            remaining.push_back(static_cast<int>(*it));
        }
    }
    trace.add("UNRESOLVED",
              "End of scan: no later value is " + word + " for the indices still on the stack, so their " +
                  answer_word + " value stays -1.",
              {{"unresolved_indices", remaining},
               {"stack_indices", snapshot_indices()},
               {"stack_values", snapshot_values()}});

    int unresolved = 0;
    for (int answer : computed.output) {
        if (answer == -1) ++unresolved;
    }
    ExecResult result;
    result.output = {{"values", computed.output},
                     {"input_values", v},
                     {"unresolved_count", unresolved}};
    result.trace = std::move(trace);
    return result;
}

json queue_snapshot(const ads::LinkedQueue<int>& queue) {
    ads::LinkedQueue<int> copy = queue;
    std::vector<int> values;
    while (!copy.empty()) values.push_back(*copy.pop());
    return json_array<ads::LinkedQueue<int>>(values);
}

json stack_sim_queue_snapshot(const ads::StackUsingQueues<int>& stack) {
    ads::StackUsingQueues<int> copy = stack;
    std::vector<int> values;
    while (!copy.empty()) values.push_back(*copy.pop());
    return json_array<ads::StackUsingQueues<int>>(values);
}

json queue_sim_queue_snapshot(const ads::QueueUsingStacks<int>& queue) {
    ads::QueueUsingStacks<int> copy = queue;
    std::vector<int> values;
    while (!copy.empty()) values.push_back(*copy.pop());
    return json_array<ads::QueueUsingStacks<int>>(values);
}

}  // namespace

ExecResult h_next_greater(const json& in, FieldErrors& errors) {
    return run_next_element(in, errors, true);
}

ExecResult h_next_smaller(const json& in, FieldErrors& errors) {
    return run_next_element(in, errors, false);
}

ExecResult h_linked_queue_ops(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"operations"}, errors);
    const auto ops = parse_named_ops(
        in, errors, {"ENQUEUE", "DEQUEUE", "FRONT", "BACK", "TRAVERSE"}, {"ENQUEUE"}, 64);
    if (errors.any()) errors.raise();

    ads::LinkedQueue<int> queue;
    TraceBuilder trace;
    trace.add("INITIALIZE", "Create an empty linked FIFO queue (front = back = null).",
              {{"queue", json::array()}, {"size", 0}});

    json results = json::array();
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const NamedOp& op = ops[i];
        json result_value = nullptr;
        std::string explanation;
        if (op.op == "ENQUEUE") {
            const int value = static_cast<int>(op.value);
            queue.push(value);
            result_value = value;
            explanation = "Enqueue " + std::to_string(value) +
                          " at the back: link a new node after the tail and move the tail pointer (O(1)).";
        } else if (op.op == "DEQUEUE") {
            const auto removed = queue.pop();
            result_value = removed.has_value() ? json(*removed) : json(nullptr);
            explanation = removed.has_value()
                              ? "Dequeue the front node (" + std::to_string(*removed) +
                                    "): unlink the head and advance it to the next node (O(1))."
                              : "The queue is empty, so dequeue returns null.";
        } else if (op.op == "FRONT") {
            const int* front = queue.front();
            result_value = front != nullptr ? json(*front) : json(nullptr);
            explanation = front != nullptr ? "Inspect the front of the queue (" + std::to_string(*front) + ")."
                                           : "The queue is empty, so front returns null.";
        } else if (op.op == "BACK") {
            const int* back = queue.back();
            result_value = back != nullptr ? json(*back) : json(nullptr);
            explanation = back != nullptr ? "Inspect the back of the queue (" + std::to_string(*back) + ")."
                                          : "The queue is empty, so back returns null.";
        } else {  // TRAVERSE
            result_value = queue_snapshot(queue);
            explanation = "Walk from front to back following next pointers: " + result_value.dump() + ".";
        }
        trace.add(op.op, explanation,
                  {{"operation_index", static_cast<int>(i)},
                   {"op", op.op},
                   {"value", op.op == "ENQUEUE" ? json(op.value) : json(nullptr)},
                   {"result", result_value},
                   {"queue", queue_snapshot(queue)},
                   {"size", queue.size()}});
        results.push_back({{"op", op.op}, {"result", result_value}, {"size", queue.size()}});
    }

    ExecResult result;
    result.output = {{"final_queue", queue_snapshot(queue)},
                     {"size", queue.size()},
                     {"front", queue.front() != nullptr ? json(*queue.front()) : json(nullptr)},
                     {"back", queue.back() != nullptr ? json(*queue.back()) : json(nullptr)},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_stack_using_queues(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"operations"}, errors);
    const auto ops = parse_named_ops(in, errors, {"PUSH", "POP", "TOP"}, {"PUSH"}, 32);
    if (errors.any()) errors.raise();

    ads::StackUsingQueues<int> stack;
    TraceBuilder trace;
    trace.add("INITIALIZE",
              "A StackUsingQueues keeps the top at the FRONT of the secondary queue; the primary queue is scratch space.",
              {{"stack", json::array()}, {"size", 0}});

    json results = json::array();
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const NamedOp& op = ops[i];
        json result_value = nullptr;
        std::string explanation;
        if (op.op == "PUSH") {
            const int value = static_cast<int>(op.value);
            const std::size_t older = stack.size();
            stack.push(value);
            result_value = value;
            explanation = "Enqueue " + std::to_string(value) +
                          " into the primary queue, then dequeue and re-enqueue all " +
                          std::to_string(older) + " older element(s) behind it; the newest value is now at the front (O(n)).";
        } else if (op.op == "POP") {
            const auto removed = stack.pop();
            result_value = removed.has_value() ? json(*removed) : json(nullptr);
            explanation = removed.has_value()
                              ? "Dequeue from the front of the secondary queue: " + std::to_string(*removed) +
                                    " was the most recently pushed value (the top)."
                              : "The simulated stack is empty, so pop returns null.";
        } else {  // TOP
            const int* top = stack.top();
            result_value = top != nullptr ? json(*top) : json(nullptr);
            explanation = top != nullptr ? "The front of the secondary queue is the top (" + std::to_string(*top) + ")."
                                         : "The simulated stack is empty, so top returns null.";
        }
        trace.add(op.op, explanation,
                  {{"operation_index", static_cast<int>(i)},
                   {"op", op.op},
                   {"value", op.op == "PUSH" ? json(op.value) : json(nullptr)},
                   {"result", result_value},
                   {"stack", stack_sim_queue_snapshot(stack)},
                   {"size", stack.size()}});
        results.push_back({{"op", op.op}, {"result", result_value}, {"size", stack.size()}});
    }

    ExecResult result;
    result.output = {{"final_stack", stack_sim_queue_snapshot(stack)},
                     {"size", stack.size()},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_queue_using_stacks(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"operations"}, errors);
    const auto ops = parse_named_ops(
        in, errors, {"ENQUEUE", "PUSH", "DEQUEUE", "POP", "FRONT", "TOP", "TRAVERSE"},
        {"ENQUEUE", "PUSH"}, 32);
    if (errors.any()) errors.raise();

    ads::QueueUsingStacks<int> queue;
    TraceBuilder trace;
    trace.add("INITIALIZE",
              "A QueueUsingStacks has an inbox stack for pushes and an outbox stack whose top is the queue front.",
              {{"queue", json::array()}, {"size", 0}});

    json results = json::array();
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const NamedOp& op = ops[i];
        json result_value = nullptr;
        std::string explanation;
        if (op.op == "ENQUEUE" || op.op == "PUSH") {
            const int value = static_cast<int>(op.value);
            queue.push(value);
            result_value = value;
            explanation = "Push " + std::to_string(value) + " onto the inbox stack (O(1)).";
        } else if (op.op == "DEQUEUE" || op.op == "POP") {
            const auto removed = queue.pop();
            result_value = removed.has_value() ? json(*removed) : json(nullptr);
            explanation = removed.has_value()
                              ? "If the outbox was empty it was refilled by popping the whole inbox into it "
                                "(reversing the order); then pop the outbox top: " + std::to_string(*removed) + "."
                              : "Both stacks are empty, so dequeue returns null.";
        } else if (op.op == "FRONT" || op.op == "TOP") {
            const int* front = queue.front();
            result_value = front != nullptr ? json(*front) : json(nullptr);
            explanation = front != nullptr
                              ? "Refill the outbox if necessary, then inspect its top: " + std::to_string(*front) + "."
                              : "Both stacks are empty, so front returns null.";
        } else {  // TRAVERSE
            result_value = queue_sim_queue_snapshot(queue);
            explanation = "Front-to-back order (outbox top to bottom, then inbox bottom to top): " +
                          result_value.dump() + ".";
        }
        trace.add(op.op, explanation,
                  {{"operation_index", static_cast<int>(i)},
                   {"op", op.op},
                   {"value", (op.op == "ENQUEUE" || op.op == "PUSH") ? json(op.value) : json(nullptr)},
                   {"result", result_value},
                   {"queue", queue_sim_queue_snapshot(queue)},
                   {"size", queue.size()}});
        results.push_back({{"op", op.op}, {"result", result_value}, {"size", queue.size()}});
    }

    ExecResult result;
    result.output = {{"final_queue", queue_sim_queue_snapshot(queue)},
                     {"size", queue.size()},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

}  // namespace stms::services::adlab
