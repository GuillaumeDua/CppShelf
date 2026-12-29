#include <csl/ecs.hpp>

#include <cstdlib>
#include <iostream>
#include <string>

struct position{ float x, y; };
struct velocity{ float x, y; };

auto main() -> int {
    csl::ecs::manager<position, velocity, std::string> world{ 8 };

    world.create_entity<position, std::string>(position{ 0.f, 0.f }, "rock");
    world.create_entity<position, velocity, std::string>(position{ 0.f, 0.f }, velocity{ 1.f, 2.f }, "bird");

    // entities without a velocity are skipped
    world.for_each_entities(
        csl::ecs::contract<position, velocity>{},
        [](auto &, position & where, const velocity & speed) {
            where.x += speed.x;
            where.y += speed.y;
        }
    );

    world.for_each_entities(
        csl::ecs::contract<std::string, position>{},
        [](const auto & entity, const std::string & name, const position & where) {
            std::cout << entity.id << ": " << name << " { " << where.x << ", " << where.y << " }\n";
        }
    );

    const auto & bird = world.entity_get_component<position>(1);
    return bird.x == 1.f and bird.y == 2.f ? EXIT_SUCCESS : EXIT_FAILURE;
}
