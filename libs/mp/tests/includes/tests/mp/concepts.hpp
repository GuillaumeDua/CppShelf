#pragma once

#include <csl/mp.hpp>

#include <type_traits>

namespace test::concepts::brace_constructible_from {
    struct aggregate{ int i; char c; };
    struct explicit_from_int{ explicit explicit_from_int(int) {} };

    using csl::mp::concepts::brace_constructible_from;

    static_assert(brace_constructible_from<aggregate>);
    static_assert(brace_constructible_from<aggregate, int, char>);
    static_assert(not brace_constructible_from<aggregate, int, char, int>);
    static_assert(not brace_constructible_from<aggregate, char *>);
    static_assert(brace_constructible_from<explicit_from_int, int>);
    static_assert(not brace_constructible_from<explicit_from_int>);
    // narrowing
    static_assert(not brace_constructible_from<int, double>);
}
namespace test::concepts::non_narrowing_constructible_from {
    using csl::mp::concepts::non_narrowing_constructible_from;

    static_assert(non_narrowing_constructible_from<int, int>);
    static_assert(not non_narrowing_constructible_from<int, double>);
    static_assert(non_narrowing_constructible_from<const int &, int &>);
    static_assert(not non_narrowing_constructible_from<int &, const int &>);
}
namespace test::type_pack {
    struct incomplete;

    static_assert(std::is_empty_v<csl::mp::type_pack<>>);
    static_assert(std::is_empty_v<csl::mp::type_pack<incomplete, void, int, int>>);
    static_assert(csl::mp::concepts::instance<csl::mp::type_pack<int, char>, csl::mp::type_pack>);
    static_assert(not csl::mp::concepts::tuple_like<csl::mp::type_pack<int, char>>);
}
