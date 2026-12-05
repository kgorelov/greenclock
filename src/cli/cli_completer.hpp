#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "cli/cli_schema.hpp"

namespace cli {

class LineEditor;

struct CompletionCandidates {
    static constexpr size_t kMaxCandidates = 32;
    std::array<std::string_view, kMaxCandidates> names{};
    std::array<const char*, kMaxCandidates> kinds{};
    size_t count = 0;
    std::string_view partial{};

    void add(std::string_view name, const char* kind);
};

CompletionCandidates collect_completions(DirId cwd, std::string_view line);

void apply_tab_completion(DirId cwd, LineEditor& editor, CliWriter& out);

}  // namespace cli
