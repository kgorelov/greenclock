#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "cli/cli_types.hpp"
#include "domain/string_utils.hpp"

namespace cli {

struct TokenStream {
    static constexpr size_t kMaxTokens = 48;
    std::array<std::string_view, kMaxTokens> items{};
    size_t count = 0;
};

/**
 * Tokenizes a CLI input string into zero-copy std::string_view slices,
 * stopping at '#' comments and treating '=' as a standalone token.
 */
TokenStream tokenize_line(std::string_view line);

/**
 * Unambiguous case-insensitive prefix matcher helper.
 * Returns matched index, or -1 if none, or -2 if ambiguous.
 */
template <typename Range, typename GetName>
int match_unique_prefix(const Range& items, std::string_view token, GetName get_name) {
    int match_idx = -1;
    int matches = 0;
    int idx = 0;
    for (const auto& item : items) {
        const std::string_view name = get_name(item);
        if (domain::eq_ci(name, token)) {
            return idx;
        }
        if (domain::starts_with_ci(name, token)) {
            match_idx = idx;
            ++matches;
        }
        ++idx;
    }
    if (matches == 0) {
        return -1;
    }
    return (matches == 1) ? match_idx : -2;
}

}  // namespace cli
