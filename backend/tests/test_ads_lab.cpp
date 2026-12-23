#include "catch.hpp"

#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "stms/api/errors.hpp"
#include "stms/persistence/database.hpp"
#include "stms/persistence/repositories.hpp"
#include "stms/services/ad_catalog.hpp"
#include "stms/services/ad_service.hpp"
#include "stms/services/source_service.hpp"
#include "stms/util/ids.hpp"

using namespace stms;
using nlohmann::json;

namespace {

struct AdsFixture {
    std::filesystem::path path;
    std::unique_ptr<persistence::Database> db;
    std::unique_ptr<persistence::SqliteAdsRepository> repo;
    std::unique_ptr<services::AdService> ads;

    AdsFixture()
        : path(std::filesystem::temp_directory_path() /
               ("stms_ads_" + util::generate_id("t-") + ".sqlite")) {
        db = std::make_unique<persistence::Database>(path.string());
        persistence::apply_migrations(*db, STMS_TEST_SCHEMA_PATH);
        repo = std::make_unique<persistence::SqliteAdsRepository>(*db);
        ads = std::make_unique<services::AdService>(*db, *repo);
    }
    ~AdsFixture() {
        ads.reset();
        repo.reset();
        db.reset();
        std::error_code ec;
        std::filesystem::remove(path, ec);
        for (const char* suffix : {"-wal", "-shm", "-journal"}) {
            std::filesystem::remove(path.string() + suffix, ec);
        }
    }

    json run(int module, const std::string& algorithm, const json& input,
             const std::string& operation = "RUN") {
        return ads->execute(json{{"module_number", module},
                                 {"algorithm", algorithm},
                                 {"operation", operation},
                                 {"input", input}});
    }

    api::ApiError expect_error(int module, const std::string& algorithm, const json& input,
                               const std::string& operation = "RUN") {
        try {
            run(module, algorithm, input, operation);
        } catch (const api::ApiError& error) {
            return error;
        }
        FAIL("Expected an ApiError for " + algorithm);
        throw std::runtime_error("unreachable");
    }
};

std::vector<json> all_operations() {
    std::vector<json> out;
    for (const json& module : services::ad_catalog()) {
        for (const json& topic : module.at("topics")) {
            for (const json& operation : topic.at("operations")) out.push_back(operation);
        }
    }
    return out;
}

}  // namespace

// ===========================================================================
// Catalog metadata
// ===========================================================================

TEST_CASE("ads lab: catalog exposes 10 modules, 11 topics and 36 algorithms", "[ads-lab]") {
    AdsFixture fixture;
    const json catalog = fixture.ads->catalog();
    REQUIRE(catalog.is_array());
    REQUIRE(catalog.size() == 10);

    std::set<int> module_numbers;
    std::set<std::string> slugs;
    std::set<std::string> algorithms;
    int topic_count = 0;
    int operation_count = 0;

    for (const json& module : catalog) {
        const int module_number = module.at("module_number").get<int>();
        CHECK(module_number >= 1);
        CHECK(module_number <= 10);
        module_numbers.insert(module_number);
        REQUIRE(module.contains("title"));
        REQUIRE(module.contains("summary"));
        REQUIRE(module.at("topics").is_array());

        for (const json& topic : module.at("topics")) {
            ++topic_count;
            const std::string slug = topic.at("slug").get<std::string>();
            slugs.insert(slug);
            CHECK(topic.at("module_number") == module_number);
            for (const char* field :
                 {"title", "concept", "invariant", "traffic_use", "complexity", "edge_cases"}) {
                CHECK(topic.contains(field));
            }
            CHECK(topic.at("edge_cases").is_array());
            CHECK_FALSE(topic.at("edge_cases").empty());
            CHECK(topic.at("complexity").contains("time"));
            CHECK(topic.at("complexity").contains("space"));

            for (const json& operation : topic.at("operations")) {
                ++operation_count;
                const std::string algorithm = operation.at("algorithm").get<std::string>();
                CHECK(algorithms.insert(algorithm).second);
                CHECK(operation.at("module_number") == module_number);
                CHECK(operation.at("topic") == slug);
                CHECK(operation.at("operation") == "RUN");
                CHECK(operation.at("label").is_string());
                CHECK(operation.at("description").is_string());
                CHECK(operation.at("sample_input").is_object());
                CHECK(operation.at("input_schema").contains("fields"));
                CHECK(operation.at("complexity").contains("time"));
                CHECK(operation.at("complexity").contains("space"));
                CHECK(operation.at("complexity").contains("explanation"));
                CHECK_FALSE(operation.at("source_id").get<std::string>().empty());
                CHECK_FALSE(operation.at("symbol").get<std::string>().empty());
                for (const json& field : operation.at("input_schema").at("fields")) {
                    CHECK(field.contains("name"));
                    CHECK(field.contains("type"));
                    CHECK(field.contains("description"));
                }
            }
        }
    }
    CHECK(module_numbers.size() == 10);
    CHECK(topic_count == 11);
    CHECK(operation_count == 36);
    CHECK(algorithms.size() == 36);

    const std::set<std::string> expected_slugs = {
        "hash-table",           "sliding-window",      "linked-list",
        "linked-list-algorithms", "stacks",             "monotonic-queue",
        "binary-tree",          "binary-search-tree",  "balanced-trees",
        "heaps",                "priority-queue"};
    CHECK(slugs == expected_slugs);

    CHECK(services::ad_find_operation(5, "NEXT_GREATER_ELEMENT") != nullptr);
    CHECK(services::ad_find_operation(1, "NEXT_GREATER_ELEMENT") == nullptr);
    CHECK(services::ad_find_operation(1, "NO_SUCH_ALGORITHM") == nullptr);
    CHECK(services::ad_find_topic("balanced-trees") != nullptr);
    CHECK(services::ad_find_topic("nope") == nullptr);
    CHECK(services::ad_operation_source_id(*services::ad_find_operation(9, "BUILD_HEAP")) ==
          "include/stms/ads/heap.hpp");
}

// ===========================================================================
// Every compiled handler executes its documented sample input
// ===========================================================================

TEST_CASE("ads lab: every catalogued algorithm runs its sample input with a trace", "[ads-lab]") {
    AdsFixture fixture;
    services::SourceService sources;

    for (const json& operation : all_operations()) {
        const int module = operation.at("module_number").get<int>();
        const std::string algorithm = operation.at("algorithm").get<std::string>();
        const json input = operation.at("sample_input");

        json result;
        REQUIRE_NOTHROW(result = fixture.run(module, algorithm, input));
        INFO("algorithm: " << algorithm);
        CHECK(result.at("execution_id").get<std::string>().rfind("ads-", 0) == 0);
        CHECK(result.at("module_number") == module);
        CHECK(result.at("algorithm") == algorithm);
        CHECK(result.at("operation") == "RUN");
        CHECK(result.at("output").is_object());
        CHECK(result.at("input") == input);
        CHECK(result.at("elapsed_us").get<long long>() >= 0);
        CHECK_FALSE(result.at("created_at_utc").get<std::string>().empty());
        CHECK(result.at("source_id") == operation.at("source_id"));
        CHECK(result.at("symbol") == operation.at("symbol"));

        const json& complexity = result.at("complexity");
        CHECK_FALSE(complexity.at("time").get<std::string>().empty());
        CHECK_FALSE(complexity.at("space").get<std::string>().empty());
        CHECK_FALSE(complexity.at("explanation").get<std::string>().empty());

        const json& trace = result.at("trace");
        REQUIRE(trace.is_array());
        REQUIRE(trace.size() >= 2);
        for (std::size_t index = 0; index < trace.size(); ++index) {
            CHECK(trace[index].at("sequence") == static_cast<int>(index + 1));
            CHECK_FALSE(trace[index].at("action").get<std::string>().empty());
            CHECK(trace[index].at("explanation").get<std::string>().size() > 10);
        }

        // The code panel can always resolve the source named by the operation.
        const json source = sources.source_for_algorithm(
            algorithm, operation.at("source_id").get<std::string>(),
            operation.at("symbol").get<std::string>());
        CHECK(source.at("highlight_line").get<int>() >= 1);
        CHECK(source.at("code").get<std::string>().size() > 200);
    }

    const json executions = fixture.ads->list_executions(100);
    CHECK(executions.at("count") == 36);
    CHECK(executions.at("items").size() == 36);
    CHECK(executions.at("items").at(0).contains("trace"));
    CHECK(executions.at("items").at(0).at("output").is_object());
}

// ===========================================================================
// Algorithm outputs (spot checks against the documented sample inputs)
// ===========================================================================

TEST_CASE("ads lab: module 1 hashing, windows and two pointers", "[ads-lab]") {
    AdsFixture fixture;

    json chaining = fixture.run(1, "CHAINING_DEMO",
                                json{{"values", {18, 29, 37, 41, 53, 66, 79, 95}},
                                     {"capacity", 8},
                                     {"deletes", {37}}});
    CHECK(chaining.at("output").at("operation") == "CHAINING_DEMO");
    CHECK(chaining.at("output").at("size") == 7);
    CHECK(chaining.at("output").at("capacity") == 16);
    CHECK(chaining.at("output").at("resizes") == 1);
    CHECK(chaining.at("output").at("collisions") >= 1);
    CHECK(chaining.at("output").at("buckets").size() == 16);
    CHECK(chaining.at("output").at("deletes").at(0).at("key") == 37);
    CHECK(chaining.at("output").at("lookups").at(0).at("found") == false);

    json open = fixture.run(1, "OPEN_ADDRESSING_DEMO",
                            json{{"values", {18, 29, 37, 41, 53}},
                                 {"capacity", 8},
                                 {"deletes", {29}},
                                 {"lookups", {37, 29, 53}}});
    CHECK(open.at("output").at("size") == 4);
    CHECK(open.at("output").at("tombstones") == 1);
    CHECK(open.at("output").at("slots").size() == 8);
    CHECK(open.at("output").at("lookups").at(0).at("found") == true);
    CHECK(open.at("output").at("lookups").at(1).at("found") == false);
    CHECK(open.at("output").at("lookups").at(2).at("found") == true);
    bool saw_tombstone = false;
    for (const json& slot : open.at("output").at("slots")) {
        if (slot.at("state") == "TOMBSTONE") saw_tombstone = true;
    }
    CHECK(saw_tombstone);

    json window = fixture.run(1, "MAX_SUM_FIXED_WINDOW",
                              json{{"values", {12, 7, 3, 10, 9, 15, 8, 11}}, {"k", 3}});
    CHECK(window.at("output").at("max_sum") == 34);
    CHECK(window.at("output").at("window_size") == 3);
    CHECK(window.at("output").at("window_start") == 3);
    CHECK(window.at("output").at("window_end") == 6);
    CHECK(window.at("output").at("window_values") == json::array({10, 9, 15}));

    json shortest = fixture.run(1, "MIN_SUBARRAY_LEN",
                                json{{"values", {4, 2, 2, 7, 8, 1, 2, 8, 10}}, {"target", 15}});
    CHECK(shortest.at("output").at("found") == true);
    CHECK(shortest.at("output").at("min_length") == 2);
    CHECK(shortest.at("output").at("window_values") == json::array({7, 8}));

    json pair = fixture.run(1, "PAIR_SUM",
                            json{{"values", {2, 5, 8, 12, 16, 23, 38, 56}}, {"target", 28}});
    CHECK(pair.at("output").at("found") == true);
    CHECK(pair.at("output").at("left_index") == 1);
    CHECK(pair.at("output").at("right_index") == 5);
    CHECK(pair.at("output").at("left_value") == 5);
    CHECK(pair.at("output").at("right_value") == 23);

    json kadane = fixture.run(1, "MAX_SUBARRAY_KADANE",
                              json{{"values", {3, -1, 4, -1, 5, -9, 2, 6, -3, 4}}});
    CHECK(kadane.at("output").at("max_sum") == 10);
    CHECK(kadane.at("output").at("window_start") == 0);
    CHECK(kadane.at("output").at("window_end") == 5);
    CHECK(kadane.at("output").at("subarray") == json::array({3, -1, 4, -1, 5}));
}

TEST_CASE("ads lab: modules 2 and 3 linked lists", "[ads-lab]") {
    AdsFixture fixture;

    json singly = fixture.run(
        2, "SINGLY_LINKED_LIST",
        json::parse(R"({"values":[10,20,30],"operations":[
          {"op":"INSERT_HEAD","value":5},
          {"op":"INSERT_AT","index":2,"value":15},
          {"op":"DELETE_VALUE","value":20},
          {"op":"TRAVERSE"}]})"));    CHECK(singly.at("output").at("values") == json::array({5, 10, 15, 30}));
    CHECK(singly.at("output").at("head_value") == 5);
    CHECK(singly.at("output").at("tail_value") == 30);
    CHECK(singly.at("output").at("results").size() == 4);

    json doubly = fixture.run(
        2, "DOUBLY_LINKED_LIST",
        json::parse(R"({"values":[10,20,30],"operations":[
          {"op":"INSERT_TAIL","value":40},
          {"op":"DELETE_AT","index":1},
          {"op":"INSERT_AT","index":1,"value":15},
          {"op":"TRAVERSE"},
          {"op":"TRAVERSE_REVERSE"}]})"));    CHECK(doubly.at("output").at("values") == json::array({10, 15, 30, 40}));
    CHECK(doubly.at("output").at("size") == 4);
    CHECK(doubly.at("output").at("results").size() == 5);

    json circular = fixture.run(
        2, "CIRCULAR_LINKED_LIST",
        json::parse(R"({"values":[10,20,30],"operations":[
          {"op":"INSERT_TAIL","value":40},
          {"op":"DELETE_AT","index":1},
          {"op":"INSERT_HEAD","value":5},
          {"op":"TRAVERSE"}]})"));    CHECK(circular.at("output").at("values") == json::array({5, 10, 30, 40}));
    CHECK(circular.at("output").at("ring_closed") == true);

    json reverse = fixture.run(3, "REVERSE_LIST", json{{"values", {10, 20, 30, 40, 50}}});
    CHECK(reverse.at("output").at("original") == json::array({10, 20, 30, 40, 50}));
    CHECK(reverse.at("output").at("reversed") == json::array({50, 40, 30, 20, 10}));
    CHECK(reverse.at("output").at("size") == 5);

    json cycle = fixture.run(3, "FLOYD_CYCLE",
                             json{{"values", {10, 20, 30, 40, 50, 60}}, {"cycle_to", 2}});
    CHECK(cycle.at("output").at("has_cycle") == true);
    CHECK(cycle.at("output").at("list_length") == 6);
    CHECK(cycle.at("output").at("cycle_entry_index") == 2);
    CHECK(cycle.at("output").at("cycle_entry_value") == 30);
    CHECK(cycle.at("output").at("cycle_length") == 4);
    json no_cycle = fixture.run(3, "FLOYD_CYCLE",
                                json{{"values", {10, 20, 30}}, {"cycle_to", -1}});
    CHECK(no_cycle.at("output").at("has_cycle") == false);
    CHECK(no_cycle.at("output").at("cycle_length") == 0);

    json merged = fixture.run(3, "MERGE_SORTED_LISTS",
                              json{{"left", {2, 6, 10, 14}}, {"right", {1, 4, 8, 12, 16}}});
    CHECK(merged.at("output").at("merged") ==
          json::array({1, 2, 4, 6, 8, 10, 12, 14, 16}));
    CHECK(merged.at("output").at("size") == 9);

    json added = fixture.run(3, "ADD_TWO_NUMBERS",
                             json{{"a", {2, 4, 3}}, {"b", {5, 6, 4}}});
    CHECK(added.at("output").at("sum_digits") == json::array({7, 0, 8}));
    CHECK(added.at("output").at("sum_text") == "807");

    json intersect = fixture.run(3, "INTERSECT_SORTED_LISTS",
                                 json{{"left", {1, 2, 4, 6, 9}}, {"right", {2, 3, 4, 8, 9}}});
    CHECK(intersect.at("output").at("intersection") == json::array({2, 4, 9}));
    CHECK(intersect.at("output").at("count") == 3);

    json flatten = fixture.run(
        3, "FLATTEN_MULTILEVEL",
        json::parse(R"({"nodes":[
          {"value":1,"child":[{"value":2},{"value":3,"child":[{"value":5}]}]},
          {"value":4}]})"));    CHECK(flatten.at("output").at("flattened") == json::array({1, 2, 3, 5, 4}));
    CHECK(flatten.at("output").at("node_count") == 5);
}

TEST_CASE("ads lab: modules 4 and 5 stacks, expressions and queues", "[ads-lab]") {
    AdsFixture fixture;

    json stack = fixture.run(
        4, "LINKED_STACK_OPS",
        json::parse(R"({"operations":[
          {"op":"PUSH","value":9},{"op":"PUSH","value":3},{"op":"PUSH","value":7},
          {"op":"PEEK"},{"op":"POP"},{"op":"POP"},{"op":"POP"},{"op":"POP"}]})"));    CHECK(stack.at("output").at("final_stack") == json::array());
    CHECK(stack.at("output").at("size") == 0);
    CHECK(stack.at("output").at("top").is_null());
    CHECK(stack.at("output").at("results").at(3).at("result") == 7);
    CHECK(stack.at("output").at("results").at(7).at("result").is_null());

    json min_stack = fixture.run(
        4, "MIN_STACK_OPS",
        json::parse(R"({"operations":[
          {"op":"PUSH","value":5},{"op":"PUSH","value":2},{"op":"PUSH","value":8},
          {"op":"MIN"},{"op":"POP"},{"op":"MIN"},{"op":"POP"},{"op":"MIN"}]})"));    CHECK(min_stack.at("output").at("final_stack") == json::array({5}));
    CHECK(min_stack.at("output").at("min") == 5);
    CHECK(min_stack.at("output").at("results").at(3).at("result") == 2);
    CHECK(min_stack.at("output").at("results").at(5).at("result") == 2);
    CHECK(min_stack.at("output").at("results").at(7).at("result") == 5);

    json balanced = fixture.run(4, "BALANCED_SYMBOLS",
                                json{{"expression", "{[()()]} + (12 * [3])"}});
    CHECK(balanced.at("output").at("balanced") == true);
    CHECK(balanced.at("output").at("final_stack") == json::array());
    json unbalanced = fixture.run(4, "BALANCED_SYMBOLS", json{{"expression", "([)]"}});
    CHECK(unbalanced.at("output").at("balanced") == false);
    CHECK_FALSE(unbalanced.at("output").at("error").get<std::string>().empty());

    json postfix = fixture.run(4, "INFIX_TO_POSTFIX",
                               json{{"expression", "a + b * (c - d) ^ e / f"}});
    CHECK(postfix.at("output").at("postfix") == "a b c d - e ^ * f / +");
    CHECK(postfix.at("output").at("tokens").size() == 11);

    json evaluated = fixture.run(4, "EVALUATE_POSTFIX",
                                 json{{"expression", "3 4 + 2 * 7 /"}});
    CHECK(evaluated.at("output").at("result") == Approx(2.0));
    CHECK(evaluated.at("output").at("formatted") == "2");

    json greater = fixture.run(5, "NEXT_GREATER_ELEMENT",
                               json{{"values", {4, 5, 2, 10, 8}}});
    CHECK(greater.at("output").at("values") == json::array({5, 10, 10, -1, -1}));
    CHECK(greater.at("output").at("unresolved_count") == 2);
    json smaller = fixture.run(5, "NEXT_SMALLER_ELEMENT",
                               json{{"values", {4, 5, 2, 10, 8}}});
    CHECK(smaller.at("output").at("values") == json::array({2, 2, -1, 8, -1}));

    json queue = fixture.run(
        5, "LINKED_QUEUE_OPS",
        json::parse(R"({"operations":[
          {"op":"ENQUEUE","value":4},{"op":"ENQUEUE","value":7},
          {"op":"FRONT"},{"op":"DEQUEUE"},{"op":"ENQUEUE","value":2},
          {"op":"BACK"},{"op":"TRAVERSE"}]})"));    CHECK(queue.at("output").at("final_queue") == json::array({7, 2}));
    CHECK(queue.at("output").at("front") == 7);
    CHECK(queue.at("output").at("back") == 2);

    json stack_q = fixture.run(
        5, "STACK_USING_QUEUES",
        json::parse(R"({"operations":[
          {"op":"PUSH","value":3},{"op":"PUSH","value":5},{"op":"TOP"},
          {"op":"POP"},{"op":"PUSH","value":7},{"op":"TOP"}]})"));    CHECK(stack_q.at("output").at("results").at(2).at("result") == 5);
    CHECK(stack_q.at("output").at("results").at(5).at("result") == 7);

    json queue_s = fixture.run(
        5, "QUEUE_USING_STACKS",
        json::parse(R"({"operations":[
          {"op":"ENQUEUE","value":3},{"op":"ENQUEUE","value":5},{"op":"FRONT"},
          {"op":"DEQUEUE"},{"op":"ENQUEUE","value":7},{"op":"FRONT"}]})"));    CHECK(queue_s.at("output").at("final_queue") == json::array({5, 7}));
    CHECK(queue_s.at("output").at("results").at(2).at("result") == 3);
    CHECK(queue_s.at("output").at("results").at(5).at("result") == 5);
}

TEST_CASE("ads lab: modules 6, 7 and 8 trees", "[ads-lab]") {
    AdsFixture fixture;

    json tree = fixture.run(6, "BUILD_AND_TRAVERSE",
                            json{{"values", {1, 2, 3, 4, 5, nullptr, 6, nullptr, nullptr, 7}}});
    CHECK(tree.at("output").at("preorder") == json::array({1, 2, 4, 5, 7, 3, 6}));
    CHECK(tree.at("output").at("inorder") == json::array({4, 2, 7, 5, 1, 3, 6}));
    CHECK(tree.at("output").at("postorder") == json::array({4, 7, 5, 2, 6, 3, 1}));
    CHECK(tree.at("output").at("level_order") == json::array({1, 2, 3, 4, 5, 6, 7}));
    CHECK(tree.at("output").at("height") == 4);
    CHECK(tree.at("output").at("size") == 7);
    CHECK(tree.at("output").at("right_view") == json::array({1, 3, 6, 7}));
    CHECK(tree.at("output").at("top_view").size() == 5);
    CHECK(tree.at("output").at("tree").at("value") == 1);

    json bst = fixture.run(
        7, "BST_OPERATIONS",
        json::parse(R"({"initial_values":[50,30,70,20,40,60,80],"operations":[
          {"op":"INSERT","value":35},{"op":"SEARCH","value":60},
          {"op":"SEARCH","value":65},{"op":"DELETE","value":30},
          {"op":"INSERT","value":90}]})"));    CHECK(bst.at("output").at("inorder") ==
          json::array({20, 35, 40, 50, 60, 70, 80, 90}));
    CHECK(bst.at("output").at("size") == 8);
    CHECK(bst.at("output").at("height") == 4);
    CHECK(bst.at("output").at("is_valid") == true);
    CHECK(bst.at("output").at("results").at(1).at("ok") == true);
    CHECK(bst.at("output").at("results").at(2).at("ok") == false);

    const json tree_ops = json::array({json{{"op", "INSERT"}, {"value", 10}},
                                      json{{"op", "INSERT"}, {"value", 20}},
                                      json{{"op", "INSERT"}, {"value", 30}},
                                      json{{"op", "INSERT"}, {"value", 40}},
                                      json{{"op", "INSERT"}, {"value", 50}},
                                      json{{"op", "INSERT"}, {"value", 25}},
                                      json{{"op", "DELETE"}, {"value", 40}},
                                      json{{"op", "SEARCH"}, {"value", 25}}});
    json avl = fixture.run(8, "AVL_OPERATIONS", json{{"operations", tree_ops}});
    CHECK(avl.at("output").at("inorder") == json::array({10, 20, 25, 30, 50}));
    CHECK(avl.at("output").at("size") == 5);
    CHECK(avl.at("output").at("height") == 3);
    CHECK(avl.at("output").at("is_balanced") == true);
    CHECK(avl.at("output").at("rotation_count") == 4);
    CHECK(avl.at("output").at("results").at(2).at("rotations").size() == 1);
    CHECK(avl.at("output").at("results").at(5).at("rotations").size() == 2);
    CHECK(avl.at("output").at("tree").contains("bf"));
    CHECK(avl.at("output").at("tree").at("left").contains("bf"));

    json rb = fixture.run(8, "RED_BLACK_OPERATIONS", json{{"operations", tree_ops}});
    CHECK(rb.at("output").at("inorder") == json::array({10, 20, 25, 30, 50}));
    CHECK(rb.at("output").at("size") == 5);
    CHECK(rb.at("output").at("is_valid") == true);
    CHECK(rb.at("output").at("results").at(7).at("ok") == true);
    CHECK(rb.at("output").at("tree").contains("color"));

    json comparison = fixture.run(8, "COMPARE_AVL_RB",
                                  json{{"values", {10, 20, 30, 40, 50, 25, 5, 60, 70, 15}}});
    CHECK(comparison.at("output").at("same_inorder") == true);
    CHECK(comparison.at("output").at("avl").at("size") == 10);
    CHECK(comparison.at("output").at("rb").at("size") == 10);
    CHECK(comparison.at("output").at("avl").at("is_balanced") == true);
    CHECK(comparison.at("output").at("rb").at("is_valid") == true);
}

TEST_CASE("ads lab: modules 9 and 10 heaps and priority queues", "[ads-lab]") {
    AdsFixture fixture;

    json build = fixture.run(9, "BUILD_HEAP",
                             json{{"values", {3, 9, 2, 1, 4, 5}}, {"heap_type", "MAX"}});
    CHECK(build.at("output").at("heap") == json::array({9, 4, 5, 1, 3, 2}));
    CHECK(build.at("output").at("root") == 9);
    CHECK(build.at("output").at("is_valid_heap") == true);
    CHECK(build.at("output").at("states").size() == 3);
    json build_min = fixture.run(9, "BUILD_HEAP",
                                 json{{"values", {3, 9, 2, 1, 4, 5}}, {"heap_type", "MIN"}});
    CHECK(build_min.at("output").at("heap").at(0) == 1);
    CHECK(build_min.at("output").at("heap_type") == "MIN");

    json insert_extract = fixture.run(
        9, "HEAP_INSERT_EXTRACT",
        json::parse(R"({"values":[4,10,3,5,1],"operations":[
          {"op":"INSERT","value":8},{"op":"EXTRACT"},
          {"op":"INSERT","value":12},{"op":"EXTRACT"}]})"));    CHECK(insert_extract.at("output").at("initial_heap") == json::array({10, 5, 3, 4, 1}));
    CHECK(insert_extract.at("output").at("extracted") == json::array({10, 12}));
    CHECK(insert_extract.at("output").at("final_heap") == json::array({8, 5, 3, 4, 1}));
    CHECK(insert_extract.at("output").at("is_valid_heap") == true);
    CHECK(insert_extract.at("output").at("results").size() == 4);

    json heap_sort = fixture.run(9, "HEAP_SORT",
                                 json{{"values", {5, 1, 9, 3, 7, 2}}, {"heap_type", "MAX"}});
    CHECK(heap_sort.at("output").at("sorted") == json::array({9, 7, 5, 3, 2, 1}));
    CHECK(heap_sort.at("output").at("order") == "DESCENDING");
    json heap_sort_min = fixture.run(9, "HEAP_SORT",
                                     json{{"values", {5, 1, 9, 3, 7, 2}}, {"heap_type", "MIN"}});
    CHECK(heap_sort_min.at("output").at("sorted") == json::array({1, 2, 3, 5, 7, 9}));

    json converted = fixture.run(9, "CONVERT_HEAP", json{{"values", {1, 3, 2, 7, 4, 5, 6}}});
    CHECK(converted.at("output").at("valid_min_heap") == true);
    CHECK(converted.at("output").at("comparisons") == 6);
    CHECK(converted.at("output").at("max_heap") == json::array({7, 4, 6, 3, 1, 5, 2}));
    CHECK(converted.at("output").at("max_heap_root") == 7);
    CHECK(converted.at("output").at("is_valid_max_heap") == true);

    const json requests = json::array({json{{"code", "AMB-01"}, {"priority", 9}, {"wait_ms", 1200}},
                                       json{{"code", "CAR-04"}, {"priority", 4}, {"wait_ms", 800}},
                                       json{{"code", "FIRE-02"}, {"priority", 9}, {"wait_ms", 2000}},
                                       json{{"code", "BUS-07"}, {"priority", 6}, {"wait_ms", 2400}},
                                       json{{"code", "POL-03"}, {"priority", 8}, {"wait_ms", 900}}});
    json pq = fixture.run(10, "PRIORITY_QUEUE_OPS",
                          json{{"requests", requests}, {"serve_count", 3}});
    CHECK(pq.at("output").at("served_count") == 3);
    CHECK(pq.at("output").at("served").at(0).at("code") == "AMB-01");
    CHECK(pq.at("output").at("served").at(1).at("code") == "FIRE-02");
    CHECK(pq.at("output").at("served").at(2).at("code") == "POL-03");
    CHECK(pq.at("output").at("remaining_count") == 2);
    CHECK(pq.at("output").at("remaining").at(0).at("code") == "BUS-07");
    // Trace step sequences are always 1..n and never overwritten by extras.
    for (std::size_t i = 0; i < pq.at("trace").size(); ++i) {
        CHECK(pq.at("trace").at(i).at("sequence") == static_cast<int>(i + 1));
    }

    json pq_all = fixture.run(10, "PRIORITY_QUEUE_OPS", json{{"requests", requests}});
    CHECK(pq_all.at("output").at("served_count") == 5);
    CHECK(pq_all.at("output").at("remaining_count") == 0);
    CHECK(pq_all.at("output").at("empty") == true);

    const json entries = json::array({json{{"code", "AMB-01"}, {"priority", 9}, {"wait_ms", 1200}},
                                      json{{"code", "CAR-04"}, {"priority", 4}, {"wait_ms", 800}},
                                      json{{"code", "FIRE-02"}, {"priority", 9}, {"wait_ms", 2000}},
                                      json{{"code", "BUS-07"}, {"priority", 6}, {"wait_ms", 2400}}});
    json sorted_requests = fixture.run(10, "HEAP_SORT_REQUESTS", json{{"entries", entries}});
    CHECK(sorted_requests.at("output").at("sorted_codes") ==
          json::array({"BUS-07", "FIRE-02", "AMB-01", "CAR-04"}));
    json by_priority = fixture.run(10, "HEAP_SORT_REQUESTS",
                                   json{{"entries", entries}, {"sort_by", "priority"}});
    CHECK(by_priority.at("output").at("sorted_codes") ==
          json::array({"FIRE-02", "AMB-01", "BUS-07", "CAR-04"}));
}

// ===========================================================================
// Request validation, security and structured errors
// ===========================================================================

TEST_CASE("ads lab: rejects unknown fields and user-supplied source code", "[ads-lab]") {
    AdsFixture fixture;
    const json valid = json{{"values", {1, 2, 3}}, {"k", 2}};

    for (const std::string field : {"code", "source", "source_code", "cpp", "compile"}) {
        json request = json{{"module_number", 1},
                            {"algorithm", "MAX_SUM_FIXED_WINDOW"},
                            {"input", valid}};
        request[field] = "#include <bits/stdc++.h>";
        try {
            fixture.ads->execute(request);
            FAIL("Expected source-like field to be rejected: " + field);
        } catch (const api::ApiError& caught) {
            CHECK(caught.status == 400);
            CHECK(caught.code == "VALIDATION_ERROR");
            CHECK(caught.details.at("fields").contains(field));
            CHECK(std::string(caught.what()).find("never compiles") != std::string::npos);
        }
    }

    json unknown = json{{"module_number", 1},
                        {"algorithm", "MAX_SUM_FIXED_WINDOW"},
                        {"input", valid},
                        {"mystery", 42}};
    try {
        fixture.ads->execute(unknown);
        FAIL("Expected unknown top-level field to be rejected");
    } catch (const api::ApiError& caught) {
        CHECK(caught.status == 400);
        CHECK(caught.details.at("fields").contains("mystery"));
    }

    // No rejected request was persisted.
    CHECK(fixture.ads->list_executions(100).at("count") == 0);
}

TEST_CASE("ads lab: validates the request envelope", "[ads-lab]") {
    AdsFixture fixture;

    try {
        fixture.ads->execute(json::array());
        FAIL("Non-object request must be rejected");
    } catch (const api::ApiError& error) {
        CHECK(error.status == 400);
        CHECK(error.code == "VALIDATION_ERROR");
    }

    try {
        fixture.ads->execute(json{{"algorithm", "MAX_SUM_FIXED_WINDOW"},
                                  {"input", {{"values", {1, 2}}, {"k", 2}}}});
        FAIL("Missing module_number must be rejected");
    } catch (const api::ApiError& error) {
        CHECK(error.status == 400);
        CHECK(error.details.at("fields").contains("module_number"));
    }
    CHECK(fixture.expect_error(11, "MAX_SUM_FIXED_WINDOW",
                               json{{"values", {1, 2}}, {"k", 2}})
              .details.at("fields")
              .contains("module_number"));
    CHECK(fixture.expect_error(0, "MAX_SUM_FIXED_WINDOW",
                               json{{"values", {1, 2}}, {"k", 2}})
              .status == 400);
    CHECK(fixture.expect_error(1, "MAX_SUM_FIXED_WINDOW", json{{"values", {1, 2}}, {"k", 2}},
                               "COMPILE")
              .details.at("field") == "operation");
    CHECK(fixture.expect_error(1, "NEXT_GREATER_ELEMENT",
                               json{{"values", {1, 2}}, {"k", 2}})
              .code == "UNSUPPORTED_ALGORITHM");
    CHECK(fixture.expect_error(5, "MAX_SUM_FIXED_WINDOW",
                               json{{"values", {1, 2}}, {"k", 2}})
              .code == "UNSUPPORTED_ALGORITHM");
}

TEST_CASE("ads lab: validates algorithm input fields with structured field errors", "[ads-lab]") {
    AdsFixture fixture;

    CHECK(fixture.expect_error(1, "MAX_SUM_FIXED_WINDOW", json{{"values", {1, 2, 3}}})
              .details.at("field") == "k");
    CHECK(fixture.expect_error(1, "MAX_SUM_FIXED_WINDOW",
                               json{{"values", {1, 2, 3}}, {"k", 4}})
              .details.at("field") == "k");
    CHECK(fixture.expect_error(1, "MAX_SUM_FIXED_WINDOW",
                               json{{"values", {1, 2, 3}}, {"k", "2"}})
              .details.at("field") == "k");
    CHECK(fixture.expect_error(1, "MAX_SUM_FIXED_WINDOW", json{{"values", json::array()}, {"k", 1}})
              .details.at("field") == "values");
    CHECK(fixture.expect_error(1, "MAX_SUM_FIXED_WINDOW",
                               json{{"values", {1, 2, 3}}, {"k", 2}, {"evil", 1}})
              .details.at("field") == "evil");
    CHECK(fixture.expect_error(1, "CHAINING_DEMO", json{{"values", {1, 2}}, {"capacity", 1}})
              .details.at("field") == "capacity");
    CHECK(fixture.expect_error(1, "CHAINING_DEMO", json{{"values", {1, 2}}, {"capacity", 99}})
              .status == 400);
    CHECK(fixture.expect_error(1, "CHAINING_DEMO", json{{"values", {1, 2}}, {"capacity", "8"}})
              .status == 400);
    CHECK(fixture.expect_error(5, "NEXT_GREATER_ELEMENT", json{{"values", "not-an-array"}})
              .details.at("field") == "values");
    CHECK(fixture.expect_error(7, "BST_OPERATIONS",
                               json{{"operations", json::array({json{{"op", "FLY"}}})}})
              .status == 400);
    CHECK(fixture.expect_error(7, "BST_OPERATIONS",
                               json{{"operations", json::array({json{{"op", "SEARCH"}}})}})
              .details.at("field") == "operations[0].value");
    CHECK(fixture.expect_error(
          10, "PRIORITY_QUEUE_OPS",
          json::parse(R"({"requests":[{"code":"A","priority":11,"wait_ms":1}]})"))
          .details.at("field") == "requests[0].priority");
    CHECK(fixture.expect_error(
          10, "PRIORITY_QUEUE_OPS",
          json::parse(R"({"requests":[{"code":"A","priority":5,"wait_ms":1}],"serve_count":40})"))
          .details.at("field") == "serve_count");
    CHECK(fixture.expect_error(9, "CONVERT_HEAP", json{{"values", {5, 1, 2}}})
              .details.at("field") == "values");

    // Unbalanced input is a valid result (HTTP 200), not an error.
    json unbalanced = fixture.run(4, "BALANCED_SYMBOLS", json{{"expression", "((("}});
    CHECK(unbalanced.at("output").at("balanced") == false);
    CHECK_FALSE(unbalanced.at("output").at("error").get<std::string>().empty());

    // Expression errors carry the dedicated code and a field.
    CHECK(fixture.expect_error(4, "INFIX_TO_POSTFIX", json{{"expression", "3 + ) 4"}})
              .code == "EXPRESSION_ERROR");
    CHECK(fixture.expect_error(4, "EVALUATE_POSTFIX", json{{"expression", "3 +"}})
              .code == "EXPRESSION_ERROR");
    CHECK(fixture.expect_error(4, "EVALUATE_POSTFIX", json{{"expression", "3 0 /"}})
              .details.at("field") == "expression");

    CHECK(fixture.ads->list_executions(100).at("count") == 1);
}

// ===========================================================================
// Curated source catalogue (Code Explorer + ADS Lab code panel)
// ===========================================================================

TEST_CASE("ads lab: curated sources resolve only allow-listed files", "[ads-lab]") {
    services::SourceService sources;
    const json listed = sources.list_files();
    REQUIRE(listed.at("items").size() == 11);
    CHECK(listed.at("count") == 11);
    CHECK_FALSE(listed.at("items").at(0).contains("code"));

    for (const json& file : listed.at("items")) {
        const std::string id = file.at("id").get<std::string>();
        CHECK(sources.has_file(id));
        CHECK_FALSE(sources.content(id).empty());
        CHECK(file.at("line_count").get<int>() > 10);
        CHECK(file.at("language") == "cpp");
        for (const json& annotation : file.at("annotations")) {
            // Every annotation must point at a real line in the embedded file.
            CHECK(annotation.at("line").get<int>() >= 1);
            CHECK_FALSE(annotation.at("note").get<std::string>().empty());
        }
        const json detail = sources.get_file(id);
        CHECK(detail.at("code").get<std::string>() == sources.content(id));
        CHECK(detail.contains("annotations"));
    }

    CHECK(services::SourceService::find_line("alpha\nbeta\ngamma", "gamma") == 3);
    CHECK(services::SourceService::find_line("alpha\nbeta", "missing") == 0);

    try {
        sources.get_file("include/stms/ads/../../secret.hpp");
        FAIL("Unknown source must not be served");
    } catch (const api::ApiError& error) {
        CHECK(error.status == 404);
        CHECK(error.code == "SOURCE_NOT_FOUND");
    }

    for (const json& operation : all_operations()) {
        const json source = sources.source_for_algorithm(
            operation.at("algorithm").get<std::string>(),
            operation.at("source_id").get<std::string>(),
            operation.at("symbol").get<std::string>());
        CHECK(source.at("algorithm") == operation.at("algorithm"));
        CHECK(source.at("highlight_line").get<int>() >= 1);
    }
}
