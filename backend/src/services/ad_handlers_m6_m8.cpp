#include "ad_internal.hpp"

#include <optional>

#include "stms/ads/avl_tree.hpp"
#include "stms/ads/binary_tree.hpp"

namespace stms::services::adlab {

namespace {

// ---------------------------------------------------------------------------
// Tree snapshot helpers. Every snapshot is a nested {value, left, right}
// object with `null` for absent children, plus node metadata where relevant.
// ---------------------------------------------------------------------------
json bt_snapshot(const ads::BinaryTree<int>::Node* node) {
    if (node == nullptr) return nullptr;
    return {{"value", node->value},
            {"left", bt_snapshot(node->left.get())},
            {"right", bt_snapshot(node->right.get())}};
}

json bst_snapshot(const ads::BinarySearchTree<int>::Node* node) {
    if (node == nullptr) return nullptr;
    return {{"value", node->value},
            {"left", bst_snapshot(node->left.get())},
            {"right", bst_snapshot(node->right.get())}};
}

json avl_snapshot(const ads::AVLTree<int>::Node* node) {
    if (node == nullptr) return nullptr;
    return {{"value", node->value},
            {"height", node->height},
            {"bf", ads::AVLTree<int>::balance_factor(node)},
            {"left", avl_snapshot(node->left.get())},
            {"right", avl_snapshot(node->right.get())}};
}

json rb_snapshot(const ads::RedBlackTree<int>::Node* node,
                 const ads::RedBlackTree<int>::Node* nil) {
    if (node == nil) return nullptr;
    return {{"value", node->value},
            {"color", node->red ? "RED" : "BLACK"},
            {"left", rb_snapshot(node->left, nil)},
            {"right", rb_snapshot(node->right, nil)}};
}

// ---------------------------------------------------------------------------
// Generic root-to-leaf comparison path for a binary search tree shaped node.
// ---------------------------------------------------------------------------
template <typename Node, typename LeftFn, typename RightFn>
std::vector<int> comparison_path(const Node* root, int value, LeftFn left, RightFn right,
                                 bool& found) {
    std::vector<int> path;
    found = false;
    const Node* node = root;
    while (node != nullptr) {
        path.push_back(node->value);
        if (node->value == value) {
            found = true;
            break;
        }
        node = value < node->value ? left(node) : right(node);
    }
    return path;
}

struct TreeOp {
    std::string op;
    long long value = 0;
};

std::vector<TreeOp> parse_tree_ops(const json& in, FieldErrors& errors) {
    std::vector<TreeOp> ops;
    if (!in.contains("operations")) {
        errors.add("operations", "operations is required");
        return ops;
    }
    const json& arr = in.at("operations");
    if (!arr.is_array()) {
        errors.add("operations", "operations must be an array of {op, value} objects");
        return ops;
    }
    if (arr.empty() || arr.size() > 32) {
        errors.add("operations", "operations must contain between 1 and 32 items");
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
        TreeOp spec;
        spec.op = item.at("op").get<std::string>();
        if (spec.op != "INSERT" && spec.op != "SEARCH" && spec.op != "DELETE") {
            errors.add(path + ".op",
                       "Unsupported tree operation '" + spec.op +
                           "'; allowed: INSERT, SEARCH, DELETE");
            continue;
        }
        long long value = 0;
        bool valid = true;
        if (!item.contains("value")) {
            errors.add(path + ".value", "value is required for " + spec.op);
            valid = false;
        } else if (!read_int_value(item.at("value"), value) || value < -1000000 ||
                   value > 1000000) {
            errors.add(path + ".value", "value must be an integer between -1000000 and 1000000");
            valid = false;
        } else {
            spec.value = value;
        }
        if (valid) ops.push_back(spec);
    }
    return ops;
}

std::string op_past_tense(const std::string& op) {
    if (op == "INSERT") return "Inserted";
    if (op == "DELETE") return "Deleted";
    return "Searched";
}

}  // namespace

// ===========================================================================
// Module 6 - Binary tree build + traversals
// ===========================================================================
ExecResult h_build_and_traverse(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values"}, errors);
    std::vector<std::optional<int>> level_order;
    if (!in.contains("values")) {
        errors.add("values", "values is required");
    } else if (!in.at("values").is_array()) {
        errors.add("values", "values must be a level-order array of integers and nulls");
    } else {
        const json& arr = in.at("values");
        if (arr.empty() || arr.size() > 63) {
            errors.add("values", "values must contain between 1 and 63 entries");
        } else {
            for (std::size_t i = 0; i < arr.size(); ++i) {
                const json& item = arr[i];
                const std::string path = "values[" + std::to_string(i) + "]";
                if (item.is_null()) {
                    if (i == 0) {
                        errors.add(path, "values[0] (the root) must be an integer, not null");
                    }
                    level_order.push_back(std::nullopt);
                    continue;
                }
                long long value = 0;
                if (!read_int_value(item, value) || value < -1000000 || value > 1000000) {
                    errors.add(path, "must be null or an integer between -1000000 and 1000000");
                    level_order.push_back(std::nullopt);
                    continue;
                }
                level_order.push_back(static_cast<int>(value));
            }
        }
    }
    if (errors.any()) errors.raise();

    ads::BinaryTree<int> tree;
    tree.build_level_order(level_order);

    const std::vector<int> preorder = tree.preorder();
    const std::vector<int> inorder = tree.inorder();
    const std::vector<int> postorder = tree.postorder();
    const std::vector<int> level = tree.level_order();
    const std::vector<int> top = tree.top_view();
    const std::vector<int> right = tree.right_view();
    const json snapshot = bt_snapshot(tree.root());

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Read " + std::to_string(level_order.size()) +
                  " level-order entries; a FIFO queue hands children to nodes left to right.",
              {{"input", in.at("values")}, {"tree", nullptr}});
    trace.add("BUILD_LEVEL_ORDER",
              "Attach each non-null value as the next left or right child of the node at the "
              "front of the queue; null entries mean that child slot stays empty. The completed "
              "tree holds " +
                  std::to_string(tree.count()) + " node(s) with height " +
                  std::to_string(tree.height()) + ".",
              {{"tree", snapshot},
               {"node_count", tree.count()},
               {"height", tree.height()}});

    auto add_traversal = [&trace, &snapshot](const char* name, const std::string& rule,
                                             const std::vector<int>& order) {
        trace.add(std::string("START_TRAVERSAL_") + name, rule,
                  {{"traversal", name}, {"order", std::vector<int>{}}});
        std::vector<int> visited;
        visited.reserve(order.size());
        for (std::size_t i = 0; i < order.size(); ++i) {
            visited.push_back(order[i]);
            trace.add(std::string("VISIT_") + name,
                      "Visit node " + std::to_string(order[i]) + " (" + std::to_string(i + 1) +
                          " of " + std::to_string(order.size()) + ") in " + name + " order.",
                      {{"traversal", name},
                       {"visit_index", static_cast<int>(i)},
                       {"value", order[i]},
                       {"order", visited}});
        }
        trace.add(std::string("COMPLETE_") + name,
                  std::string(name) + " traversal: " + join_ints(order) + ".",
                  {{"traversal", name}, {"order", order}, {"tree", snapshot}});
    };
    add_traversal("PREORDER", "Node -> Left -> Right: visit the node, then recursively walk the left subtree, then the right subtree.",
                  preorder);
    add_traversal("INORDER", "Left -> Node -> Right: recursively walk the left subtree, visit the node, then the right subtree.",
                  inorder);
    add_traversal("POSTORDER", "Left -> Right -> Node: visit both subtrees before the node.",
                  postorder);
    add_traversal("LEVEL_ORDER", "Breadth-first: use a FIFO queue so all nodes on one depth are visited left to right before the next depth.",
                  level);

    trace.add("RESULT",
              "All four traversals, height, top view and right view were computed from the same "
              "hand-built tree.",
              {{"tree", snapshot}, {"top_view", top}, {"right_view", right}});

    ExecResult result;
    result.output = {{"preorder", preorder},
                     {"inorder", inorder},
                     {"postorder", postorder},
                     {"level_order", level},
                     {"height", tree.height()},
                     {"size", tree.count()},
                     {"top_view", top},
                     {"right_view", right},
                     {"render", ads::BinaryTree<int>::render(tree.root())},
                     {"tree", snapshot}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 7 - Binary search tree operations
// ===========================================================================
ExecResult h_bst_operations(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"initial_values", "operations"}, errors);
    const auto initial = read_int_array(in, "initial_values", errors, false, 0, 24, -1000000, 1000000);
    const auto normalized_ops = parse_tree_ops(in, errors);
    std::vector<TreeOp> ops;
    for (const TreeOp& op : normalized_ops) ops.push_back({op.op, op.value});
    if (errors.any()) errors.raise();

    ads::BinarySearchTree<int> tree;
    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Start with an empty binary search tree; every value inserted first is compared "
              "against the root and descends left when smaller or right when larger.",
              {{"tree", nullptr}, {"initial_values", initial.values}});

    int initial_inserted = 0;
    for (std::size_t i = 0; i < initial.values.size(); ++i) {
        const int value = initial.values[i];
        bool found = false;
        const std::vector<int> path = comparison_path(
            tree.root(), value,
            [](const auto* node) { return node->left.get(); },
            [](const auto* node) { return node->right.get(); }, found);
        const bool ok = tree.insert(value);
        if (ok) ++initial_inserted;
        trace.add("BUILD_INSERT",
                  ok ? "Insert " + std::to_string(value) + " by following the search path [" +
                           join_ints(path) + "] to the first empty child slot."
                     : "Value " + std::to_string(value) + " already exists along [" +
                           join_ints(path) + "]; a BST stores each value once, so it is ignored.",
                  {{"value", value},
                   {"ok", ok},
                   {"path", path},
                   {"tree", bst_snapshot(tree.root())}});
    }

    json results = json::array();
    int comparisons = 0;
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const TreeOp& op = ops[i];
        const int value = static_cast<int>(op.value);
        bool found = false;
        const std::vector<int> path = comparison_path(
            tree.root(), value,
            [](const auto* node) { return node->left.get(); },
            [](const auto* node) { return node->right.get(); }, found);
        comparisons += static_cast<int>(path.size());

        bool ok = false;
        std::string note;
        if (op.op == "INSERT") {
            ok = tree.insert(value);
            note = ok ? "Attached at the empty child slot reached by the path."
                      : "Duplicate value: the search stopped at the existing node and nothing changed.";
        } else if (op.op == "SEARCH") {
            ok = tree.contains(value);
            note = ok ? "Target found after comparing along the root-to-node path."
                      : "Search reached an empty child slot, so the value is not in the tree.";
        } else {
            ok = tree.remove(value);
            note = ok ? "Unlinked by the standard BST delete rules (leaf, one child, or in-order "
                        "successor for two children)."
                      : "Value not present; the tree is unchanged.";
        }

        std::string explanation = op_past_tense(op.op) + " " + std::to_string(value) +
                                  " by walking [" + join_ints(path) + "] (" +
                                  std::to_string(path.size()) + " comparison(s)): " + note;
        if (op.op == "DELETE" && ok) {
            explanation += " The root is now " +
                           (tree.root() != nullptr ? std::to_string(tree.root()->value)
                                                   : std::string("null")) +
                           ".";
        }
        trace.add(op.op, explanation,
                  {{"operation_index", static_cast<int>(i)},
                   {"op", op.op},
                   {"value", value},
                   {"ok", ok},
                   {"path", path},
                   {"comparisons", static_cast<int>(path.size())},
                   {"note", note},
                   {"tree", bst_snapshot(tree.root())},
                   {"inorder", tree.inorder()}});
        results.push_back({{"op", op.op},
                           {"value", value},
                           {"ok", ok},
                           {"path", path},
                           {"comparisons", static_cast<int>(path.size())},
                           {"note", note}});
    }

    const std::vector<int> inorder = tree.inorder();
    const std::vector<int> top = tree.top_view();
    const std::vector<int> right = tree.right_view();
    const json snapshot = bst_snapshot(tree.root());

    trace.add("RESULT",
              "In-order traversal visits the BST in ascending order: " + join_ints(inorder) +
                  ". Height " + std::to_string(tree.height()) + ", size " +
                  std::to_string(tree.size()) + ", invariant valid: " +
                  (tree.is_valid() ? "yes" : "no") + ".",
              {{"tree", snapshot}, {"inorder", inorder}});

    ExecResult result;
    result.output = {{"inorder", inorder},
                     {"height", tree.height()},
                     {"size", tree.size()},
                     {"is_valid", tree.is_valid()},
                     {"render", tree.render()},
                     {"top_view", top},
                     {"right_view", right},
                     {"tree", snapshot},
                     {"comparisons", comparisons},
                     {"initial_inserted", initial_inserted},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 8 - AVL tree operations
// ===========================================================================
ExecResult h_avl_operations(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"initial_values", "operations"}, errors);
    const auto initial = read_int_array(in, "initial_values", errors, false, 0, 24, -1000000, 1000000);
    const auto ops = parse_tree_ops(in, errors);
    if (errors.any()) errors.raise();

    ads::AVLTree<int> tree;
    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Start with an empty AVL tree. Each node stores its height; after every change the "
              "balance factor (left height - right height) is kept within [-1, 1].",
              {{"tree", nullptr}, {"initial_values", initial.values}});

    for (std::size_t i = 0; i < initial.values.size(); ++i) {
        const int value = initial.values[i];
        tree.clear_rotations();
        const bool ok = tree.insert(value);
        const std::vector<std::string> rotations = tree.rotations();
        trace.add("BUILD_INSERT",
                  ok ? "Insert " + std::to_string(value) +
                           " by plain BST descent, then refresh heights on the way back up" +
                           (rotations.empty() ? std::string("; balance factors stay within [-1, 1], no rotation needed.")
                                              : std::string("; the first unbalanced node is repaired with ") +
                                                    std::to_string(rotations.size()) + " rotation(s).")
                     : "Duplicate value " + std::to_string(value) + " ignored by the AVL tree.",
                  {{"value", value},
                   {"ok", ok},
                   {"rotations", rotations},
                   {"tree", avl_snapshot(tree.root())}});
    }

    json results = json::array();
    int total_rotations = 0;
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const TreeOp& op = ops[i];
        const int value = static_cast<int>(op.value);
        bool found = false;
        const std::vector<int> path = comparison_path(
            tree.root(), value,
            [](const auto* node) { return node->left.get(); },
            [](const auto* node) { return node->right.get(); }, found);
        tree.clear_rotations();
        bool ok = false;
        std::string note;
        if (op.op == "INSERT") {
            ok = tree.insert(value);
            note = ok ? "Inserted as a leaf, then heights and balance factors were restored."
                      : "Duplicate value ignored.";
        } else if (op.op == "SEARCH") {
            ok = tree.contains(value);
            note = ok ? "Found along the search path in O(log n)." : "Not present in the tree.";
        } else {
            ok = tree.remove(value);
            note = ok ? "Removed; when two children exist the in-order successor replaces the node, "
                        "then rebalancing runs up to the root."
                      : "Value not present; the tree is unchanged.";
        }
        const std::vector<std::string> rotations = tree.rotations();
        total_rotations += static_cast<int>(rotations.size());

        std::string explanation = op_past_tense(op.op) + " " + std::to_string(value) +
                                  " (search path [" + join_ints(path) + "]). " + note;
        if (!rotations.empty()) {
            explanation += " Rotations: ";
            for (std::size_t r = 0; r < rotations.size(); ++r) {
                if (r > 0) explanation += "; ";
                explanation += rotations[r];
            }
            explanation += ".";
        } else {
            explanation += " No rotation was required.";
        }

        trace.add(op.op, explanation,
                  {{"operation_index", static_cast<int>(i)},
                   {"op", op.op},
                   {"value", value},
                   {"ok", ok},
                   {"path", path},
                   {"rotations", rotations},
                   {"note", note},
                   {"tree", avl_snapshot(tree.root())},
                   {"inorder", tree.inorder()},
                   {"height", tree.height()},
                   {"is_balanced", tree.is_balanced()}});
        results.push_back({{"op", op.op},
                           {"value", value},
                           {"ok", ok},
                           {"path", path},
                           {"path_found", found},
                           {"rotations", rotations},
                           {"note", note}});
    }

    const std::vector<int> inorder = tree.inorder();
    const json snapshot = avl_snapshot(tree.root());
    trace.add("RESULT",
              "AVL tree is balanced: " + std::string(tree.is_balanced() ? "yes" : "no") +
                  " (height " + std::to_string(tree.height()) + ", size " +
                  std::to_string(tree.size()) + ", " + std::to_string(total_rotations) +
                  " rotation(s) in total). In-order: " + join_ints(inorder) + ".",
              {{"tree", snapshot}, {"inorder", inorder}});

    ExecResult result;
    result.output = {{"inorder", inorder},
                     {"height", tree.height()},
                     {"size", tree.size()},
                     {"is_balanced", tree.is_balanced()},
                     {"render", ads::AVLTree<int>::render(tree.root())},
                     {"tree", snapshot},
                     {"rotations", tree.rotations()},
                     {"rotation_count", total_rotations},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 8 - Red-Black tree operations
// ===========================================================================
ExecResult h_rb_operations(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"initial_values", "operations"}, errors);
    const auto initial = read_int_array(in, "initial_values", errors, false, 0, 24, -1000000, 1000000);
    const auto ops = parse_tree_ops(in, errors);
    if (errors.any()) errors.raise();

    ads::RedBlackTree<int> tree;
    auto path_for = [&tree](int value) {
        bool found = false;
        const auto* nil = tree.nil();
        const std::vector<int> path = comparison_path(
            tree.root() == nil ? nullptr : tree.root(), value,
            [nil](const auto* node) { return node->left == nil ? nullptr : node->left; },
            [nil](const auto* node) { return node->right == nil ? nullptr : node->right; }, found);
        return std::make_pair(path, found);
    };
    auto snapshot = [&tree]() { return rb_snapshot(tree.root(), tree.nil()); };

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Start with an empty Red-Black tree sharing one black sentinel NIL. The tree must "
              "keep the root black, never allow a red node to have a red child, and hold an equal "
              "number of black nodes on every path from a node to NIL.",
              {{"tree", nullptr}, {"initial_values", initial.values}});

    for (std::size_t i = 0; i < initial.values.size(); ++i) {
        const int value = initial.values[i];
        const bool ok = tree.insert(value);
        trace.add("BUILD_INSERT",
                  ok ? "Insert " + std::to_string(value) +
                           " as a RED leaf, then run insert fixup: recolour when the uncle is red, "
                           "otherwise rotate the parent/uncle pair and recolour."
                     : "Duplicate value " + std::to_string(value) + " ignored by the Red-Black tree.",
                  {{"value", value},
                   {"ok", ok},
                   {"tree", snapshot()},
                   {"is_valid", tree.is_valid()}});
    }

    json results = json::array();
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const TreeOp& op = ops[i];
        const int value = static_cast<int>(op.value);
        const auto [path, found_before] = path_for(value);
        bool ok = false;
        std::string note;
        if (op.op == "INSERT") {
            ok = tree.insert(value);
            note = ok ? "Inserted as a RED leaf; insert fixup restored the Red-Black invariants."
                      : "Duplicate value ignored.";
        } else if (op.op == "SEARCH") {
            ok = tree.contains(value);
            note = ok ? "Found along the search path in O(log n)." : "Not present in the tree.";
        } else {
            ok = tree.remove(value);
            note = ok ? "Removed by splicing (or replacing with the in-order successor when it had "
                        "two children), then delete fixup repaired any double-black deficit."
                      : "Value not present; the tree is unchanged.";
        }
        const bool valid = tree.is_valid();
        std::string explanation = op_past_tense(op.op) + " " + std::to_string(value) +
                                  " (search path [" + join_ints(path) + "]). " + note +
                                  " Invariant valid: " + (valid ? "yes" : "no") + ".";
        trace.add(op.op, explanation,
                  {{"operation_index", static_cast<int>(i)},
                   {"op", op.op},
                   {"value", value},
                   {"ok", ok},
                   {"path", path},
                   {"note", note},
                   {"tree", snapshot()},
                   {"inorder", tree.inorder()},
                   {"height", tree.height()},
                   {"is_valid", valid},
                   {"render", tree.render()}});
        results.push_back({{"op", op.op},
                           {"value", value},
                           {"ok", ok},
                           {"path", path},
                           {"path_found", found_before},
                           {"note", note},
                           {"is_valid", valid}});
    }

    const std::vector<int> inorder = tree.inorder();
    const json tree_json = snapshot();
    trace.add("RESULT",
              "Red-Black invariants hold: " + std::string(tree.is_valid() ? "yes" : "no") +
                  " (height " + std::to_string(tree.height()) + ", size " +
                  std::to_string(tree.size()) + ", root " +
                  (tree.root() != tree.nil() ? std::to_string(tree.root()->value) +
                                                   (tree.root()->red ? " RED" : " BLACK")
                                             : std::string("NIL (empty)")) +
                  "). In-order: " + join_ints(inorder) + ".",
              {{"tree", tree_json}, {"inorder", inorder}});

    ExecResult result;
    result.output = {{"inorder", inorder},
                     {"height", tree.height()},
                     {"size", tree.size()},
                     {"is_valid", tree.is_valid()},
                     {"render", tree.render()},
                     {"tree", tree_json},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 8 - Side-by-side AVL vs Red-Black comparison
// ===========================================================================
ExecResult h_compare_avl_rb(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 32, -1000000, 1000000);
    if (errors.any()) errors.raise();

    ads::AVLTree<int> avl;
    ads::RedBlackTree<int> rb;
    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Two empty trees receive the same insertion order: an AVL tree (height per node, "
              "balance factor in [-1, 1]) and a CLRS-style Red-Black tree (node colours plus a "
              "shared black sentinel NIL).",
              {{"values", values.values}});

    int total_rotations = 0;
    for (std::size_t i = 0; i < values.values.size(); ++i) {
        const int value = values.values[i];
        avl.clear_rotations();
        const bool avl_inserted = avl.insert(value);
        const bool rb_inserted = rb.insert(value);
        const std::vector<std::string> rotations = avl.rotations();
        total_rotations += static_cast<int>(rotations.size());
        std::string explanation = "Insert " + std::to_string(value) +
                                  " into both trees. AVL height " +
                                  std::to_string(avl.height()) + " (balance factor at root " +
                                  std::to_string(ads::AVLTree<int>::balance_factor(avl.root())) +
                                  "), Red-Black height " + std::to_string(rb.height()) + ".";
        if (!rotations.empty()) {
            explanation += " AVL rotations: ";
            for (std::size_t r = 0; r < rotations.size(); ++r) {
                if (r > 0) explanation += "; ";
                explanation += rotations[r];
            }
            explanation += ".";
        }
        if (!avl_inserted || !rb_inserted) explanation += " Duplicate value ignored where applicable.";
        trace.add("INSERT_BOTH", explanation,
                  {{"value", value},
                   {"avl_tree", avl_snapshot(avl.root())},
                   {"rb_tree", rb_snapshot(rb.root(), rb.nil())},
                   {"avl_height", avl.height()},
                   {"rb_height", rb.height()},
                   {"avl_rotations", rotations},
                   {"avl_total_rotations", total_rotations},
                   {"avl_balanced", avl.is_balanced()},
                   {"rb_valid", rb.is_valid()}});
    }

    const std::vector<int> avl_inorder = avl.inorder();
    const std::vector<int> rb_inorder = rb.inorder();
    const json avl_tree = avl_snapshot(avl.root());
    const json rb_tree = rb_snapshot(rb.root(), rb.nil());
    trace.add("RESULT",
              "Both trees hold " + std::to_string(avl.size()) + " and " +
                  std::to_string(rb.size()) + " node(s) with " +
                  (avl_inorder == rb_inorder ? std::string("the same in-order sequence: ")
                                             : std::string("different in-order sequences: ")) +
                  join_ints(avl_inorder) + ". Heights: AVL " + std::to_string(avl.height()) +
                  ", Red-Black " + std::to_string(rb.height()) + ". AVL used " +
                  std::to_string(total_rotations) + " rotation(s).",
              {{"avl_tree", avl_tree}, {"rb_tree", rb_tree}});

    ExecResult result;
    result.output = {
        {"values", values.values},
        {"avl",
         {{"inorder", avl_inorder},
          {"height", avl.height()},
          {"size", avl.size()},
          {"is_balanced", avl.is_balanced()},
          {"rotations", avl.rotations()},
          {"rotation_count", total_rotations},
          {"render", ads::AVLTree<int>::render(avl.root())},
          {"tree", avl_tree}}},
        {"rb",
         {{"inorder", rb_inorder},
          {"height", rb.height()},
          {"size", rb.size()},
          {"is_valid", rb.is_valid()},
          {"render", rb.render()},
          {"tree", rb_tree}}},
        {"same_inorder", avl_inorder == rb_inorder},
        {"height_difference", static_cast<int>(avl.height()) - static_cast<int>(rb.height())}};
    result.trace = std::move(trace);
    return result;
}

}  // namespace stms::services::adlab
