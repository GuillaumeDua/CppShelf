#pragma once

// NOTE: Detectable by other csl libraries/headers (via #if defined(...)), even when not reachable
// through __has_include (e.g. Compiler Explorer raw-URL includes).
#define CSL_ECS__INCLUDED

#if not __cplusplus >= 202002L
# error "csl/ecs.hpp requires C++20"
#endif

#include <algorithm>
#include <bitset>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

// csl::mp is used when it is included before this header. Otherwise, the subset below stands in for it.
//
// WARNING: ODR - include <csl/mp.hpp> before this header either in every translation unit of a program, or in none.
namespace csl::ecs::details::mp {
#if defined(CSL_MP__INCLUDED)
    using csl::mp::type_traits::contains_v;
    using csl::mp::type_traits::index_of_v;
    using csl::mp::type_traits::is_uniqued_v;
    using csl::mp::functions::for_each;
    using csl::mp::concepts::brace_constructible_from;
#else
    // Adapted from csl::mp, restricted to std::tuple. Keep the semantics in sync.
    template <typename, typename>
    struct contains;
    template <typename... Ts, typename T>
    struct contains<std::tuple<Ts...>, T>: std::bool_constant<(false or ... or std::is_same_v<T, Ts>)> {};
    template <typename tuple_type, typename T>
    constexpr static auto contains_v = contains<tuple_type, T>::value;

    // index of the first occurence of T, if any, and tuple_size otherwise
    template <typename, typename>
    struct index_of;
    template <typename... Ts, typename T>
    struct index_of<std::tuple<Ts...>, T>: std::integral_constant<std::size_t, [] {
        std::size_t index{0};
        static_cast<void>((false or ... or (std::is_same_v<T, Ts> or (++index, false))));
        return index;
    }()> {};
    template <typename tuple_type, typename T>
    constexpr static auto index_of_v = index_of<tuple_type, T>::value;

    template <typename>
    struct is_uniqued;
    template <typename... Ts>
    struct is_uniqued<std::tuple<Ts...>> {
    private:

        template <typename T>
        constexpr static std::size_t count = (std::size_t{0} + ... + std::size_t{std::is_same_v<T, Ts>});

    public:

        constexpr static bool value = (true and ... and (count<Ts> == 1));
    };
    template <typename tuple_type>
    constexpr static auto is_uniqued_v = is_uniqued<tuple_type>::value;

    template <typename To, typename... From>
    concept brace_constructible_from = requires { To{std::declval<From>()...}; };

    template <typename... Ts, typename F>
    constexpr auto for_each(std::tuple<Ts...> & value, F && function) {
        std::apply([&function](auto &... elements) { (std::invoke(function, elements), ...); }, value);
        return function;
    }
#endif
} // namespace csl::ecs::details::mp

namespace csl::ecs::details {
    /// @brief Constructs a T with parentheses if possible, with braces otherwise
    template <typename T, typename... Ts>
    [[nodiscard]] constexpr T construct(Ts &&... args) {
        if constexpr (std::is_constructible_v<T, Ts...>)
            return T(std::forward<Ts>(args)...);
        else if constexpr (mp::brace_constructible_from<T, Ts...>)
            return T{ std::forward<Ts>(args)... };
        else
            static_assert(false, "csl::ecs::details::construct: T is not constructible from these arguments");
    }
}

namespace csl::ecs {
    using id_type = std::size_t;

    /// @brief Designates one entity for its whole lifetime, across `manager::reorder()`
    /// @note Default-constructed: designates no entity
    /// @warning `generation` overflows after 2^32 - 1 entities created in the same slot, then restarts at 1.
    ///          From there, the handle of a destroyed entity may designate a newer one.
    struct entity_handle {
        std::uint32_t slot       = 0;
        std::uint32_t generation = 0; // distinguishes the successive entities of a slot

        friend bool operator==(const entity_handle &, const entity_handle &) = default;
    };

    template <typename... ts_components>
    struct components { // MP helper for component types

        static_assert(details::mp::is_uniqued_v<std::tuple<ts_components...>>);

        constexpr static inline auto count = sizeof...(ts_components);
        template <typename T>
        requires(details::mp::contains_v<std::tuple<ts_components...>, T>)
        constexpr static inline auto index_of = details::mp::index_of_v<std::tuple<ts_components...>, T>;
        template <std::size_t index>
        using type_at = std::tuple_element_t<index, std::tuple<ts_components...>>;

        template <typename T>
        constexpr static inline bool contains = details::mp::contains_v<std::tuple<ts_components...>, T>;

        using mask_type = std::bitset<sizeof...(ts_components)>;
    };

    template <typename... ts_components>
    struct entity { // todo : private members, friendship with manager ?

        static_assert(details::mp::is_uniqued_v<std::tuple<ts_components...>>);
        using components_type = components<ts_components...>;

        operator id_type() const { return id; }

        void reset(id_type new_id) { // create a valid entry
            id       = new_id;
            is_alive = false;
            components_mask.reset();
        }

        id_type       id;               // unique per entity, index in the storage.
        entity_handle handle;           // allow persistent access, even if `id` changed
        bool          is_alive = false; // !to_garbage
        typename components_type::mask_type components_mask; // ts_components -> bools "is_active"
    };

    template <typename... ts_components>
    struct components_storage { // per-component contiguous storage

        static_assert(details::mp::is_uniqued_v<std::tuple<ts_components...>>);
        static_assert((std::is_default_constructible_v<ts_components> && ...));
        // refs are not default-constructible
        static_assert(not std::disjunction_v<std::is_reference<ts_components>...>);

        using components_type = components<ts_components...>;

        constexpr static inline auto count = components_type::count;

        components_storage() {}

        template <typename T>
        auto & get(std::size_t index) {
            return std::get<std::vector<T>>(content).at(index);
        }
        template <typename T>
        auto const & get(std::size_t index) const {
            return std::get<std::vector<T>>(content).at(index);
        }

        void resize(std::size_t size) {
            details::mp::for_each(content, [&size](auto & value) { value.resize(size); });
        }
        void reserve(std::size_t size) {
            details::mp::for_each(content, [&size](auto & value) { value.reserve(size); });
        }
        auto size() const { // size is always the same of all vectors
            static_assert(count > 0);
            return std::get<0>(content).size();
        }
        auto capacity() const { // size is always the same of all vectors
            static_assert(count > 0);
            return std::get<0>(content).capacity();
        }
        void clear() {
            details::mp::for_each(content, [](auto & value) { value.clear(); });
        }

        void swap_index(std::size_t lhs_index, std::size_t rhs_index) {
            details::mp::for_each(content, [&](auto & component_vector) {
                std::swap(component_vector.at(lhs_index), component_vector.at(rhs_index));
            });
        }

    private:

        using underlying_type = std::tuple<std::vector<ts_components>...>;
        underlying_type content;
    };

    template <typename... ts_components>
    struct contract { // establish a contract. e.g a requierement

        static_assert(details::mp::is_uniqued_v<std::tuple<ts_components...>>);
        using components_type = components<ts_components...>;
        using parameters      = std::tuple<ts_components &...>;
    };

    template <typename... ts_components>
    struct manager { // manage an entitiy collection
        // entities and components are synchronized by index

        static_assert(details::mp::is_uniqued_v<std::tuple<ts_components...>>);

        using entity_type             = typename ecs::entity<ts_components...>;
        using contract_type           = ecs::contract<ts_components...>;
        using components_type         = typename ecs::components<ts_components...>;
        using components_storage_type = typename ecs::components_storage<ts_components...>;

        manager(std::size_t initial_capacity) {
            reserve_capacity(std::max<decltype(capacity())>(initial_capacity, 1));
        }

        auto & entity_at(id_type id) {
            assert(id < entities_count());
            assert(entities.at(id).is_alive);

            return entities.at(id);
        }
        auto & entity_at(id_type id) const {
            assert(id < entities_count());
            assert(entities.at(id).is_alive);

            return entities.at(id);
        }
        /// @return the current id of the entity, or `std::nullopt` if it was destroyed
        /// @pre `handle` comes from this manager
        [[nodiscard]] std::optional<id_type> find(entity_handle handle) const noexcept {
            if (handle.slot >= ids_by_slot.size())
                return std::nullopt;

            auto const   id     = ids_by_slot[handle.slot];
            auto const & entity = entities[id];
            if (not entity.is_alive or entity.handle != handle)
                return std::nullopt;
            return id;
        }

        auto create_index() { // create a new initialized entity
            // like std::vector, double capacity if needed
            // return the entity id, and its handle

            assert(entity_creation_index <= size());
            assert(capacity() >= size());
            assert(capacity() > 0);

            if (capacity() == entity_creation_index)
                reserve_capacity(capacity() * 2);

            auto   index{entity_creation_index++};
            auto & entity = entities.at(index);
            assert(not entity.is_alive);
            // Not incremented on destruction, as `is_alive` can be written without calling `destroy_entity`
            if (++entity.handle.generation == 0)
                entity.handle.generation = 1; // 0 means "no entity"
            entity.components_mask.reset();
            entity.is_alive = true;

            return std::make_tuple(entity.id, entity.handle);
        }

        // returned references may point to the wrong element after reordering
        template <typename... requiered_components>
        constexpr decltype(auto) create_entity() {
            static_assert((components_type::template contains<requiered_components> && ...));
            static_assert((std::is_default_constructible_v<requiered_components> && ...));

            auto [entity_id, handle] = create_index();
            auto & entity            = entities.at(entity_id);

            using return_type = std::tuple<entity_type &, std::tuple<requiered_components &...>>;
            return return_type{
                entity,
                std::tuple<requiered_components &...>{
                    entity_add_component<requiered_components>(entity.id)...
                }
            };
        }

        template <typename... requiered_components, typename... requiered_components_args>
        constexpr decltype(auto) create_entity_impl(requiered_components_args &&... args) {
            static_assert(sizeof...(requiered_components) == sizeof...(requiered_components_args));
            static_assert(sizeof...(requiered_components) != 0);
            static_assert((components_type::template contains<requiered_components> && ...));
            static_assert(details::mp::is_uniqued_v<std::tuple<requiered_components...>>);

            auto [entity_id, handle] = create_index();
            auto & entity            = entities.at(entity_id);

            using return_type = std::tuple<entity_type &, std::tuple<requiered_components &...>>;
            return return_type{
                entity,
                std::tuple<requiered_components &...>{entity_add_component<requiered_components>(
                    entity.id,
                    std::forward<requiered_components_args>(args)
                )...}
            };
        }

        template <typename... requiered_components, typename... requiered_components_args>
        constexpr decltype(auto) create_entity(requiered_components_args &&... args) {
            return create_entity_impl<requiered_components...>(
                std::forward<requiered_components_args>(args)...
            );
        }
        template <
            typename... requiered_components,
            typename... requiered_components_args,
            template <typename...> class tuple_type>
        constexpr decltype(auto) create_entity(
            tuple_type<requiered_components_args...> && args_as_tuple
        ) {
            return std::apply(
                [this](requiered_components_args... args) {
                    return create_entity_impl<requiered_components...>(
                        std::forward<requiered_components_args>(args)...
                    );
                },
                std::forward<tuple_type<requiered_components_args...>>(args_as_tuple)
            );
        }

        void destroy_entity(id_type id) {
            entity_at(id).is_alive = false;
            need_reorder = true;
        }

        auto entities_count() const { return entity_creation_index; }
        void clear() noexcept {
            for (std::size_t index{0}; index < capacity(); ++index)
                entities[index].reset(index);
            entity_creation_index = 0;
        }
        // reorder (optimize) internal storage and indexes
        // WARNING : all previously acquiered reference to content (entities, components) may be invalidated then.
        void reorder() { 

            if (not need_reorder)
                return;
            need_reorder = false;

            // Alive entities keep their relative order
            std::stable_partition(std::begin(entities), std::end(entities), [](entity_type const & entity) {
                return entity.is_alive;
            });

            // reorder alive entities
            for (std::size_t entity_it{0}; entity_it < entity_creation_index; ++entity_it) {
                auto & entity = entities[entity_it];
                if (not entity.is_alive) { // update creation index
                    entity_creation_index = entity_it;
                    break;
                }
                if (entity_it != entity.id) { // update entity if needed
                    components.swap_index(entity_it, entity.id);
                    entity.id                          = entity_it;
                    ids_by_slot.at(entity.handle.slot) = entity_it;
                }
            }
            // reorder dead entities
            for (std::size_t entity_it{entity_creation_index}; entity_it < entities.size(); ++entity_it) {
                auto & entity = entities[entity_it];
                if (entity_it != entity.id) { // update entity if needed
                    entity.id                          = entity_it;
                    ids_by_slot.at(entity.handle.slot) = entity_it;
                }
            }
        }

        template <typename component, typename... component_args_types>
        auto & entity_add_component(id_type id, component_args_types &&... component_args) {
            static_assert(components_type::template contains<component>);

            auto & entity          = entities.at(id);
            auto & component_value = components.template get<component>(entity.id);

            // The slot always holds a live object: so we assign to it rather than constructing over it.
            // See benchmark against destroy-then-construct and placement new here: https://godbolt.org/z/MjPP7cb49
            component_value = details::construct<component>(std::forward<component_args_types>(component_args)...);

            entity.components_mask[components_type::template index_of<component>] = true;
            return component_value;
        }
        template <typename component>
        void entity_remove_component(id_type id) {
            static_assert(components_type::template contains<component>);
            // TODO: reset the component value
            entity_at(id).components_mask[components_type::template index_of<component>] = false;
        }

        template <typename component>
        auto entity_has_component(id_type id) const {
            static_assert(components_type::template contains<component>);
            return entities.at(id).components_mask[components_type::template index_of<component>];
        }
        template <typename... requiered_components>
        [[nodiscard]] bool entity_has_components(id_type id) const {
            static_assert((components_type::template contains<requiered_components> && ...));

            auto const & mask = entity_at(id).components_mask;
            return (true and ... and mask[components_type::template index_of<requiered_components>]);
        }

        template <typename component>
        auto & entity_get_component(id_type entity_id) {
            static_assert(components_type::template contains<component>);
            if (!entity_has_component<component>(entity_id))
                throw std::runtime_error(
                    "ecs::manager::entity_get_component : requested component does not exists"
                );
            return components.template get<component>(entity_id);
        }

        // QUESTION: should entity.is_alive be enforced by (documented/implicit) contract,
        //           so the check is removed from here (or debug-only ?)
        template <typename function_type>
        void for_each_entities(function_type func) { // for each (alive) entities
            for (id_type index{0}; index < entity_creation_index; ++index)
                if (auto & entity = entities.at(index); entity.is_alive)
                    func(entity);
        }
        template <typename function_type>
        void for_each_entities(function_type func) const {
            for (id_type index{0}; index < entity_creation_index; ++index)
                if (auto & entity = entities.at(index); entity.is_alive)
                    func(entity);
        }
        template <typename function_type, typename... requiered_components>
        void for_each_entities(contract<requiered_components...>, function_type func) {
            for_each_entities([this, &func](auto & entity) {
                bool const match_requierement
                    = entity_has_components<requiered_components...>(entity.id);
                if (match_requierement)
                    (func(entity, components.template get<requiered_components>(entity.id)...));
            });
        }
        // todo : avoid multiple `for_each_entities` calls : detect contracts collisions inclusively
        template <typename function_type, typename... requiered_components>
        void for_each_entities(contract<requiered_components...>, function_type func) const {
            for_each_entities([this, &func](auto & entity) {
                bool const match_requierement
                    = entity_has_components<requiered_components...>(entity.id);
                if (match_requierement)
                    (func(entity, components.template get<requiered_components>(entity.id)...));
            });
        }

        auto const & get_entities() const { return entities; }
        auto const & get_components() const { return components; }

    private:

        std::vector<entity_type> entities;
        std::vector<id_type> ids_by_slot; // act a convertor [entity_handle::slot -> id_type]
        components_storage_type components;
        std::size_t             entity_creation_index{0};
        // keeps track of entity destruction, to avoid ineffective `reorder()` calls
        bool need_reorder = false;

        auto size() const {
            static_assert(components_type::count != 0);
            assert(entities.size() == components.size());
            return entities.size();
        }
        auto capacity() const {
            assert(entities.capacity() == components.capacity());
            assert(entities.capacity() == ids_by_slot.capacity());
            return entities.capacity();
        }
        void reserve_capacity(std::size_t new_capacity) { // extend capacity
            // initialize entities

            auto const previous_capacity = capacity();

            assert(new_capacity >= previous_capacity); // avoid useless calls
            assert(entities.capacity() == components.capacity());
            assert(entities.capacity() == ids_by_slot.capacity());

            if (not std::in_range<decltype(entity_handle::slot)>(new_capacity - 1))
                throw std::length_error("ecs::manager : capacity exceeds the range of entity_handle::slot");

            entities.resize(new_capacity);
            ids_by_slot.resize(new_capacity);
            components.resize(new_capacity);

            for (auto created_index{previous_capacity}; created_index < new_capacity;
                 ++created_index) {
                auto & entity{entities[created_index]};
                entity.reset(created_index);
                entity.handle.slot         = static_cast<decltype(entity_handle::slot)>(created_index);
                ids_by_slot[created_index] = created_index;
            }
        }
    };
} // namespace csl::ecs
