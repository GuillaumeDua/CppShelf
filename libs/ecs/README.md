# csl::ecs

Entity-component-system pattern for C++20/23.

Part of [CppShelf](https://github.com/GuillaumeDua/CppShelf) - a collection of single-header, header-only C++ libraries.

## Include

```cpp
#include <csl/ecs.hpp>
```

## Standalone, or with csl::mp

`ecs.hpp` has no dependency beyond the standard library.  
When `<csl/mp.hpp>` is included first, `csl::ecs` uses its type traits and algorithms instead of its embedded copies:

```cpp
#include <csl/mp.hpp>  // optional, must come first to be detected
#include <csl/ecs.hpp>
```

> **Warning**: pick one of the two forms for the whole program.  
> Mixing them across translation units breaks the one-definition rule.

## Usage

`csl::ecs::manager<components...>` owns the entities and one contiguous storage per component type.  
Component types are unique, default-constructible, move-assignable, and not `bool`.

```cpp
struct position{ float x, y; };
struct velocity{ float x, y; };

csl::ecs::manager<position, velocity> world{ 8 }; // initial capacity

world.create_entity<position>(position{ 0.f, 0.f });
world.create_entity<position, velocity>(position{ 0.f, 0.f }, velocity{ 1.f, 2.f });

// visits only the entities that hold every component of the contract
world.for_each_entities(
    csl::ecs::contract<position, velocity>{},
    [](auto & entity, position & where, velocity & speed) {
        where.x += speed.x;
        where.y += speed.y;
    }
);
```

## Entity identifiers

| Identifier      | Meaning                          | After `reorder()`                             |
| --------------- | -------------------------------- | --------------------------------------------- |
| `id`            | index of the entity in storage   | may designate another entity                  |
| `persistent_id` | stable handle                    | resolved to an `id` by `convert_to_index()`   |

`destroy_entity(id)` marks an entity as dead; `reorder()` then compacts the storage.  
`for_each_entities` skips dead entities, so calling `reorder()` before iterating is optional.  
Its callback may destroy entities, but must not create any nor call `reorder()`.  
References to entities and components are invalidated by `reorder()`, and by any creation that grows the capacity.
