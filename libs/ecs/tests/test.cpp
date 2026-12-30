#if not defined(CSL_ECS_TEST__WITH_MP)
# error "CSL_ECS_TEST__WITH_MP must be defined to 0 or 1"
#endif

#if CSL_ECS_TEST__WITH_MP
# include <csl/mp.hpp>
#endif
#include <csl/ecs.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#if CSL_ECS_TEST__WITH_MP
TEST_CASE("ecs: uses csl::mp when included first", "[ecs][compile_time]") {
    using tuple_type = std::tuple<int, char>;
    STATIC_REQUIRE(&csl::ecs::details::mp::index_of_v<tuple_type, char> == &csl::mp::type_traits::index_of_v<tuple_type, char>);
}
#elif defined(CSL_MP__INCLUDED)
# error "the standalone tests must not include csl::mp"
#endif

template <typename components_type, typename T>
concept has_index_of = requires { components_type::template index_of<T>; };

TEST_CASE("ecs: type-list utilities", "[ecs][compile_time]") {
    namespace mp = csl::ecs::details::mp;

    STATIC_REQUIRE(mp::is_uniqued_v<std::tuple<>>);
    STATIC_REQUIRE(mp::is_uniqued_v<std::tuple<int, char>>);
    STATIC_REQUIRE(not mp::is_uniqued_v<std::tuple<int, char, int>>);
    STATIC_REQUIRE(not mp::contains_v<std::tuple<>, int>);
    STATIC_REQUIRE(mp::index_of_v<std::tuple<int, char, int>, int> == 0);
    STATIC_REQUIRE(mp::index_of_v<std::tuple<int, char>, bool> == 2);

    auto values = std::tuple{ 1, 2. };
    mp::for_each(values, [](auto & value) { value *= 2; });
    CHECK(values == std::tuple{ 2, 4. });
}

TEST_CASE("ecs::components", "[ecs][compile_time]") {
    using components_type = csl::ecs::components<int, double, bool>;

    STATIC_REQUIRE(components_type::count == 3);
    STATIC_REQUIRE(components_type::index_of<int> == 0);
    STATIC_REQUIRE(components_type::index_of<double> == 1);
    STATIC_REQUIRE(components_type::index_of<bool> == 2);
    STATIC_REQUIRE(has_index_of<components_type, bool>);
    STATIC_REQUIRE(not has_index_of<components_type, char>);
    STATIC_REQUIRE(components_type::contains<double>);
    STATIC_REQUIRE(not components_type::contains<char>);
    STATIC_REQUIRE(std::is_same_v<double, components_type::type_at<1>>);
}

TEST_CASE("ecs::components_storage", "[ecs]") {
    using storage_type = csl::ecs::components_storage<std::string, int, double>;
    STATIC_REQUIRE(storage_type::count == 3);
    STATIC_REQUIRE(std::is_same_v<int, storage_type::components_type::type_at<1>>);

    storage_type storage;
    storage.resize(42);
    REQUIRE(storage.size() == 42);

    storage.get<int>(1) = 13;
    storage.get<int>(2) = 42;
    storage.swap_index(1, 2);
    CHECK(storage.get<int>(1) == 42);
    CHECK(storage.get<int>(2) == 13);

    storage.clear();
    CHECK(storage.size() == 0);
}

TEST_CASE("ecs::manager: create, destroy, reorder, match a contract", "[ecs]") {
    using manager_type = csl::ecs::manager<int, double, std::string>;
    manager_type manager{ 5 };

    { // 0
        auto [entity, components] = manager.create_entity<>();
        entity.is_alive = false;
    }
    { // 1
        auto [entity, components] = manager.create_entity<int>();
        std::get<0>(components) = 11;
        CHECK(entity.id == 1);
        CHECK(manager.entity_add_component<std::string>(entity.id, std::size_t{ 5 }, '1') == "11111");
    }
    { // 2
        auto [entity, components] = manager.create_entity<>();
        manager.entity_add_component<int>(entity.id, 22);
        manager.destroy_entity(entity);
    }
    { // 3
        const auto [entity_id, handle] = manager.create_index();
        manager.entity_add_component<int>(entity_id, 33);
    }
    // 4
    const auto last_handle = std::get<0>(manager.create_entity<double, int, std::string>(444., 44, "44444")).handle;
    REQUIRE(manager.entities_count() == 5);

    manager.reorder();
    REQUIRE(manager.entities_count() == 3);

    std::vector<std::reference_wrapper<manager_type::entity_type>> matched;
    manager.for_each_entities(
        csl::ecs::contract<std::string, int>{},
        [&matched](auto & entity, std::string &, int &) { matched.push_back(entity); }
    );

    REQUIRE(matched.size() == 2);
    CHECK(matched.at(0).get().is_alive);
    CHECK(manager.entity_get_component<int>(matched.at(0).get()) == 11);
    CHECK(manager.entity_get_component<std::string>(matched.at(0).get()) == "11111");
    CHECK(matched.at(1).get().is_alive);
    CHECK(manager.entity_get_component<int>(matched.at(1).get()) == 44);
    CHECK(manager.entity_get_component<std::string>(matched.at(1).get()) == "44444");

    // handles survive a reorder
    const auto last_index = manager.find(last_handle);
    REQUIRE(last_index == 2);
    CHECK(manager.entity_get_component<int>(*last_index) == 44);
}

TEST_CASE("ecs::manager: reorder keeps components attached to their entity", "[ecs]") {
    constexpr std::size_t count = 64;
    csl::ecs::manager<std::size_t, std::string> manager{ count };

    // each component holds the slot of its owner
    for (std::size_t index = 0; index < count; ++index)
        manager.create_entity<std::size_t, std::string>(index, std::to_string(index));

    const auto check_components = [&manager](std::size_t expected_count) {
        REQUIRE(manager.entities_count() == expected_count);
        manager.for_each_entities(
            csl::ecs::contract<std::size_t, std::string>{},
            [&](auto & entity, std::size_t & number, std::string & text) {
                CHECK(number == entity.handle.slot);
                CHECK(text == std::to_string(entity.handle.slot));
                CHECK(manager.find(entity.handle) == entity.id);
            }
        );
    };

    for (std::size_t index = 0; index < count; index += 3)
        manager.destroy_entity(index);
    manager.reorder();
    check_components(42);

    // storage already permuted by the first reorder
    for (std::size_t index = 1; index < 42; index += 2)
        manager.destroy_entity(index);
    manager.reorder();
    check_components(21);
}

TEST_CASE("ecs::manager: a handle never designates another entity", "[ecs]") {
    csl::ecs::manager<int> manager{ 4 };
    const auto create = [&manager](int value) { return std::get<0>(manager.create_entity<int>(value)).handle; };

    const auto first = create(10);
    const auto second = create(20);
    CHECK(manager.find(first) == 0);
    CHECK(manager.find(second) == 1);
    CHECK(manager.find({}) == std::nullopt);
    CHECK(manager.find({ .slot = 1000, .generation = 1 }) == std::nullopt);

    SECTION("destroyed, then its slot is reused") {
        manager.destroy_entity(0);
        CHECK(manager.find(first) == std::nullopt);
        manager.reorder();
        CHECK(manager.find(first) == std::nullopt);
        CHECK(manager.find(second) == 0);

        std::vector<csl::ecs::entity_handle> created;
        for (int value = 0; value < 3; ++value)
            created.push_back(create(value));
        CHECK(std::ranges::count(created, first.slot, &csl::ecs::entity_handle::slot) == 1);
        CHECK(manager.find(first) == std::nullopt);
        for (int value = 0; value < 3; ++value)
            CHECK(manager.entity_get_component<int>(manager.find(created[static_cast<std::size_t>(value)]).value()) == value);
    }
    SECTION("clear, after a reorder") {
        manager.destroy_entity(0);
        manager.reorder();
        manager.clear();
        CHECK(manager.find(second) == std::nullopt);

        for (int value = 0; value < 4; ++value)
            create(value);
        CHECK(manager.find(first) == std::nullopt);
        CHECK(manager.find(second) == std::nullopt);
        manager.for_each_entities([&](auto & entity) { CHECK(manager.find(entity.handle) == entity.id); });
    }
    SECTION("the capacity grows") {
        for (int value = 0; value < 10; ++value)
            create(value);
        CHECK(manager.find(first) == 0);
        CHECK(manager.find(second) == 1);
    }
}

TEST_CASE("ecs::manager: generation overflow restarts at 1", "[ecs]") {
    csl::ecs::manager<int> manager{ 1 };

    std::get<0>(manager.create_entity<>()).handle.generation = std::numeric_limits<decltype(csl::ecs::entity_handle::generation)>::max();
    manager.clear();

    const auto handle = std::get<1>(manager.create_index());
    CHECK(handle == csl::ecs::entity_handle{ .slot = 0, .generation = 1 });
    CHECK(manager.find({}) == std::nullopt);
}

TEST_CASE("ecs::manager: capacity is limited by the range of a slot", "[ecs]") {
    constexpr auto max_capacity = std::size_t{ std::numeric_limits<decltype(csl::ecs::entity_handle::slot)>::max() } + 1;
    CHECK_THROWS_AS(csl::ecs::manager<int>{ max_capacity + 1 }, std::length_error);
}

TEST_CASE("ecs::manager: for_each_entities skips dead entities", "[ecs]") {
    csl::ecs::manager<int> manager{ 4 };
    for (int value = 0; value < 4; ++value)
        manager.create_entity<int>(value);
    manager.destroy_entity(1);

    std::vector<int> visited;
    SECTION("destroyed before iterating") {
        manager.for_each_entities(csl::ecs::contract<int>{}, [&](auto &, int & value) { visited.push_back(value); });
        CHECK(visited == std::vector{ 0, 2, 3 });
    }
    SECTION("const access") {
        std::as_const(manager).for_each_entities(
            csl::ecs::contract<int>{},
            [&](const auto &, const int & value) { visited.push_back(value); }
        );
        CHECK(visited == std::vector{ 0, 2, 3 });
    }
    SECTION("destroyed by the callback") {
        manager.for_each_entities(csl::ecs::contract<int>{}, [&](auto & entity, int & value) {
            visited.push_back(value);
            if (value == 0) {
                manager.destroy_entity(entity.id);
                manager.destroy_entity(2);
            }
        });
        CHECK(visited == std::vector{ 0, 3 });
    }
}

TEST_CASE("ecs::manager: create_entity from values", "[ecs]") {
    csl::ecs::manager<int, double, std::string> manager{ 1 };

    auto [entity, components] = manager.create_entity<int, std::string>(42, std::string{ "hello, world" });
    CHECK(std::get<int &>(components) == 42);
    CHECK(std::get<std::string &>(components) == "hello, world");
}

TEST_CASE("ecs::manager: create_entity from a tuple", "[ecs]") {
    csl::ecs::manager<int, double, std::string> manager{ 1 };

    auto [entity, components] = manager.create_entity<int, std::string>(std::forward_as_tuple(42, "hello, world"));
    CHECK(std::get<int &>(components) == 42);
    CHECK(std::get<std::string &>(components) == "hello, world");
}

TEST_CASE("ecs::manager: add, query and remove a component", "[ecs]") {
    struct position{ int x; int y; };
    csl::ecs::manager<position, double> manager{ 1 };

    const auto entity_id = std::get<0>(manager.create_index());
    CHECK(not manager.entity_has_component<position>(entity_id));
    CHECK_THROWS_AS(manager.entity_get_component<position>(entity_id), std::runtime_error);

    manager.entity_add_component<position>(entity_id, 1, 2);
    CHECK(manager.entity_has_component<position>(entity_id));
    CHECK(manager.entity_has_components<>(entity_id));
    CHECK(manager.entity_has_components<position>(entity_id));
    CHECK(not manager.entity_has_components<position, double>(entity_id));
    CHECK(manager.entity_get_component<position>(entity_id).y == 2);

    manager.entity_remove_component<position>(entity_id);
    CHECK(not manager.entity_has_component<position>(entity_id));
}

struct instance_counter {
    instance_counter() { ++alive_count; }
    explicit instance_counter(int number) : value{ number } {
        if (number < 0)
            throw std::invalid_argument{ "negative" };
        ++alive_count;
    }
    instance_counter(const instance_counter & other) : value{ other.value } { ++alive_count; }
    instance_counter & operator=(const instance_counter &) = default;
    ~instance_counter() { --alive_count; }

    int value = 0;
    static inline int alive_count = 0;
};

TEST_CASE("ecs::manager: adding a component does not leak the previous one", "[ecs]") {
    REQUIRE(instance_counter::alive_count == 0);
    {
        csl::ecs::manager<instance_counter> manager{ 1 };
        const auto entity_id = std::get<0>(manager.create_index());

        manager.entity_add_component<instance_counter>(entity_id, 1);
        manager.entity_add_component<instance_counter>(entity_id, 2);
        CHECK(manager.entity_get_component<instance_counter>(entity_id).value == 2);
        CHECK(instance_counter::alive_count == 1);
    }
    CHECK(instance_counter::alive_count == 0);
}

TEST_CASE("ecs::manager: a component constructor that throws changes nothing", "[ecs]") {
    csl::ecs::manager<instance_counter> manager{ 1 };
    const auto entity_id = std::get<0>(manager.create_index());

    CHECK_THROWS_AS(manager.entity_add_component<instance_counter>(entity_id, -1), std::invalid_argument);
    CHECK(not manager.entity_has_component<instance_counter>(entity_id));

    manager.entity_add_component<instance_counter>(entity_id, 1);
    CHECK_THROWS_AS(manager.entity_add_component<instance_counter>(entity_id, -1), std::invalid_argument);
    CHECK(manager.entity_get_component<instance_counter>(entity_id).value == 1);
}

TEST_CASE("ecs::manager: a component can be replaced from its own value", "[ecs]") {
    csl::ecs::manager<std::string> manager{ 1 };
    const auto entity_id = std::get<0>(manager.create_index());

    auto & text = manager.entity_add_component<std::string>(entity_id, "longer than the small string buffer");
    manager.entity_add_component<std::string>(entity_id, text, std::size_t{ 12 });
    CHECK(text == "the small string buffer");
}

TEST_CASE("ecs::manager: a component constructible with braces only", "[ecs]") {
    using component_type = std::vector<int>;
    STATIC_REQUIRE(not std::is_constructible_v<component_type, int, int, int>);

    csl::ecs::manager<component_type> manager{ 1 };
    const auto entity_id = std::get<0>(manager.create_index());
    CHECK(manager.entity_add_component<component_type>(entity_id, 1, 2, 3) == component_type{ 1, 2, 3 });
}

template <std::size_t>
struct tag{};

template <std::size_t... indexes>
auto make_tags_manager(std::index_sequence<indexes...>) -> csl::ecs::manager<tag<indexes>...>;

TEST_CASE("ecs::manager: more components than bits in a word", "[ecs]") {
    decltype(make_tags_manager(std::make_index_sequence<100>{})) manager{ 1 };

    const auto entity_id = std::get<0>(manager.create_index());
    manager.entity_add_component<tag<2>>(entity_id);
    manager.entity_add_component<tag<70>>(entity_id);

    CHECK(manager.entity_has_components<tag<2>, tag<70>>(entity_id));
    CHECK(manager.entity_has_components<tag<70>, tag<2>>(entity_id));
    CHECK(not manager.entity_has_components<tag<2>, tag<71>>(entity_id));
    CHECK(not manager.entity_has_components<tag<6>, tag<70>>(entity_id));
}

TEST_CASE("ecs::manager: capacity grows on demand", "[ecs]") {
    csl::ecs::manager<int> manager{ 0 };

    for (int value = 0; value < 10; ++value)
        manager.create_entity<int>(value);

    REQUIRE(manager.entities_count() == 10);
    CHECK(manager.entity_get_component<int>(0) == 0);
    CHECK(manager.entity_get_component<int>(9) == 9);
}

TEST_CASE("ecs::manager: const access", "[ecs]") {
    csl::ecs::manager<int, char> manager{ 2 };
    manager.create_entity<int>(1);
    manager.create_entity<int, char>(2, 'b');

    int sum = 0;
    std::as_const(manager).for_each_entities(
        csl::ecs::contract<int>{},
        [&sum](const auto &, const int & value) { sum += value; }
    );
    CHECK(sum == 3);
}
