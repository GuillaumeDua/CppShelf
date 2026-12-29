#include <csl/ag.hpp>
#include <csl/ag/formatting/backend/std_format.hpp>
#include <csl/ag/formatting/typeinfo.hpp>
#include <csl/ecs.hpp>
#include <csl/ensure.hpp>
#include <csl/ensure/formatting/backend/std_format.hpp>
#include <csl/functional.hpp>
#include <csl/mp.hpp>
#include <csl/typeinfo.hpp>
#include <csl/wf.hpp>

#include <format>

struct point { int x, y; };
static_assert(csl::ag::size_v<point> == 2);

// formatting a value directly is a per-type opt-in
template <>
struct std::formatter<point> : csl::ag::formatting::std_formatter<point>{}; // NOLINT(cert-dcl58-cpp)
static_assert(std::formattable<point, char>);

// ... which the library never installs on its own
struct without_formatter { int i; };
static_assert(not std::formattable<without_formatter, char>);

using id = csl::ensure::strong_type<int, struct id_tag>;
static_assert(std::is_constructible_v<id, int>);
static_assert(std::formattable<id, char>);

static_assert(std::is_same_v<
    csl::functional::function_trait<bool(int, char)>::result_type,
    bool
>);

static_assert(std::is_same_v<
    std::tuple_element_t<0, csl::mp::tuple<int, char>>,
    int
>);

static_assert(csl::typeinfo::type_name_v<int> == "int");

static_assert(csl::ecs::components<int, char>::index_of<char> == 1);

// typeinfo bridge: csl::ag::formatting::type_name is csl::typeinfo-backed (compile-time)
static_assert(csl::ag::formatting::type_name_v<int> == "int");

auto main() -> int {
    using namespace csl::ag::formatting;
    constexpr auto value = point{ .x = 1, .y = 2 };

    const bool ok =
            std::format("{}", value | typenamed) == "{int: 1, int: 2}"
        and std::format("{}", value) == "{1, 2}"
        and std::format("{:t}", value) == "{int: 1, int: 2}"
    ;
    return ok ? 0 : 1;
}
