#include "cli/cli_completer.hpp"

#include <cctype>

#include "cli/line_editor.hpp"
#include "domain/string_utils.hpp"

namespace cli {

namespace {

void collect_set_completions(DirId dir,
                             const TokenStream& tokens,
                             size_t cmd_idx,
                             CompletionCandidates& out) {
    const size_t argc = tokens.count;
    const std::string_view last_tok = (argc > cmd_idx + 1) ? tokens.items[argc - 1] : std::string_view{};
    const std::string_view prev_tok = (argc > cmd_idx + 2) ? tokens.items[argc - 2] : std::string_view{};

    const FieldDescriptor* value_field = nullptr;
    bool amb = false;

    if (!last_tok.empty() && last_tok == "=" && !prev_tok.empty()) {
        value_field = resolve_field(dir, prev_tok, true, amb);
    } else if (!last_tok.empty()) {
        const FieldDescriptor* f = resolve_field(dir, last_tok, true, amb);
        if (f != nullptr && prev_tok != "=") {
            value_field = f;
        }
    }

    if (value_field != nullptr) {
        for (size_t i = 0; i < value_field->value_count; ++i) {
            out.add(value_field->values[i], "value");
        }
        return;
    }

    for_each_field(dir, [&](const FieldDescriptor& f) {
        if (f.writable) {
            out.add(f.name, "field");
        }
    });
}

void collect_diag_completions(const TokenStream& tokens,
                              size_t cmd_idx,
                              CompletionCandidates& out) {
    if (tokens.count == cmd_idx + 1) {
        for (size_t i = 0; i < kValuesDiagSubcmdsCount; ++i) {
            out.add(kValuesDiagSubcmds[i], "diag");
        }
        return;
    }
    if (tokens.count == cmd_idx + 2) {
        if (domain::eq_ci(tokens.items[cmd_idx + 1], "env")) {
            for (size_t i = 0; i < kValuesDiagEnvCount; ++i) {
                out.add(kValuesDiagEnv[i], "env");
            }
        } else if (domain::eq_ci(tokens.items[cmd_idx + 1], "suite")) {
            for (size_t i = 0; i < kValuesDiagSuiteCount; ++i) {
                out.add(kValuesDiagSuite[i], "suite");
            }
        }
    }
}

void collect_command_completions(DirId dir,
                                 const ResolvedEntry& cmd,
                                 const TokenStream& tokens,
                                 size_t cmd_idx,
                                 CompletionCandidates& out) {
    switch (cmd.completion) {
        case CompletionKind::GetField:
            for_each_field(dir, [&](const FieldDescriptor& f) { out.add(f.name, "field"); });
            break;
        case CompletionKind::SetFieldOrValue:
            collect_set_completions(dir, tokens, cmd_idx, out);
            break;
        case CompletionKind::Button:
            for (size_t i = 0; i < kValuesButtonsCount; ++i) {
                out.add(kValuesButtons[i], "button");
            }
            break;
        case CompletionKind::Sound:
            for (size_t i = 0; i < kValuesSoundCount; ++i) {
                out.add(kValuesSound[i], "sound");
            }
            break;
        case CompletionKind::NightOverride:
            for (size_t i = 0; i < kValuesOverrideCount; ++i) {
                out.add(kValuesOverride[i], "mode");
            }
            break;
        case CompletionKind::Diag:
            collect_diag_completions(tokens, cmd_idx, out);
            break;
        case CompletionKind::Patch:
            for (size_t i = 0; i < kValuesPatchCount; ++i) {
                out.add(kValuesPatch[i], "patch");
            }
            break;
        case CompletionKind::PatchReset:
            out.add("all", "scope");
            for (size_t i = 0; i < kValuesPatchCount; ++i) {
                out.add(kValuesPatch[i], "patch");
            }
            break;
        case CompletionKind::SmpsMode:
            for (size_t i = 0; i < kValuesSmpsCount; ++i) {
                out.add(kValuesSmps[i], "mode");
            }
            break;
        case CompletionKind::None:
            break;
    }
}

size_t common_prefix_len(const CompletionCandidates& cands) {
    size_t lcp = cands.names[0].size();
    for (size_t i = 1; i < cands.count; ++i) {
        size_t j = 0;
        while (j < lcp && j < cands.names[i].size() &&
               std::tolower(static_cast<unsigned char>(cands.names[0][j])) ==
                   std::tolower(static_cast<unsigned char>(cands.names[i][j]))) {
            ++j;
        }
        lcp = j;
    }
    return lcp;
}

}  // namespace

void CompletionCandidates::add(std::string_view name, const char* kind) {
    if (count < kMaxCandidates && domain::starts_with_ci(name, partial)) {
        names[count] = name;
        kinds[count] = kind;
        ++count;
    }
}

CompletionCandidates collect_completions(DirId cwd, std::string_view line) {
    size_t tok_start = line.size();
    while (tok_start > 0) {
        const char c = line[tok_start - 1];
        if (c == ' ' || c == '\t' || c == '=' || c == '/') {
            break;
        }
        --tok_start;
    }

    CompletionCandidates out{};
    out.partial = line.substr(tok_start);

    std::string_view head = line.substr(0, tok_start);
    while (!head.empty() && (head.front() == ' ' || head.front() == '\t')) {
        head.remove_prefix(1);
    }
    DirId start_dir = cwd;
    if (!head.empty() && head.front() == '/') {
        start_dir = DirId::Root;
        head.remove_prefix(1);
    }

    const TokenStream tokens = tokenize_line(head);
    const PathWalkResult path = walk_path_tokens(start_dir, tokens, tokens.count);

    if (path.next_token == tokens.count) {
        for_each_subdir(path.dir, [&](const SubDirSpec& sd) { out.add(sd.name, "dir"); });
        for_each_command(path.dir, [&](const CommandSpec& cmd) { out.add(cmd.name, "cmd"); });
        if (out.partial.empty()) {
            for_each_field(path.dir, [&](const FieldDescriptor& f) {
                out.add(f.name, f.writable ? "field (rw)" : "field (ro)");
            });
        }
        return out;
    }

    const ResolvedEntry cmd = resolve_dir_entry(path.dir, tokens.items[path.next_token], true);
    if (!cmd.ambiguous && cmd.kind == EntryKind::Command) {
        collect_command_completions(path.dir, cmd, tokens, path.next_token, out);
    }
    return out;
}

void apply_tab_completion(DirId cwd, LineEditor& editor, CliWriter& out) {
    const CompletionCandidates cands = collect_completions(cwd, editor.view());
    if (cands.count == 0) {
        return;
    }

    if (!cands.partial.empty() && cands.count == 1) {
        const std::string_view full = cands.names[0];
        if (editor.length() + (full.size() - cands.partial.size()) + 2 < editor.capacity()) {
            editor.append_text(full.substr(cands.partial.size()));
            editor.append_text(" ");
        }
        return;
    }

    if (!cands.partial.empty() && cands.count > 1) {
        const size_t lcp = common_prefix_len(cands);
        if (lcp > cands.partial.size()) {
            editor.append_text(cands.names[0].substr(cands.partial.size(), lcp - cands.partial.size()));
        }
    }

    out.write("\r\n");
    for (size_t i = 0; i < cands.count; ++i) {
        out.fmt("  %-16.*s (%s)\r\n",
                static_cast<int>(cands.names[i].size()),
                cands.names[i].data(),
                cands.kinds[i]);
    }
    out.fmt("[admin@GreenClock] %s> ", dir_path(cwd));
    out.write(editor.buffer());
}

}  // namespace cli
