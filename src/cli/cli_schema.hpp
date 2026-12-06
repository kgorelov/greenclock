#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "cli/cli_parser.hpp"
#include "cli/cli_types.hpp"
#include "drivers/ds3231_codec.hpp"

namespace cli {

enum class CompletionKind : uint8_t {
    None = 0,
    GetField,
    SetFieldOrValue,
    Button,
    Sound,
    Diag,
    NightOverride,
    Patch,
    PatchReset,
    SmpsMode,
};

struct SubDirSpec {
    DirId parent;
    const char* name;
    DirId target;
};

struct CommandSpec {
    DirId dir;
    const char* name;
    CompletionKind completion;
};

struct CliMutationContext {
    CliServices& services;
    drivers::DateTime dt{};
    bool time_changed = false;
};

struct FieldDescriptor {
    DirId dir;
    const char* name;
    bool writable;
    bool exportable;
    const char* const* values;
    size_t value_count;
    void (*format)(const CliServices& services, CliWriter& out, bool for_export);
    bool (*parse_and_set)(CliMutationContext& ctx, std::string_view val, CliWriter& err);
};

enum class EntryKind : uint8_t {
    None = 0,
    SubDir,
    Command,
    Field,
};

struct ResolvedEntry {
    EntryKind kind = EntryKind::None;
    const char* name = nullptr;
    DirId subdir_target = DirId::Root;
    CompletionKind completion = CompletionKind::None;
    bool ambiguous = false;
};

struct PathWalkResult {
    DirId dir = DirId::Root;
    size_t next_token = 0;
};

const char* dir_path(DirId dir);
DirId parent_dir(DirId dir);

PathWalkResult walk_path_tokens(DirId start_dir, const TokenStream& tokens, size_t max_tokens);
ResolvedEntry resolve_dir_entry(DirId dir, std::string_view token, bool include_fields);
const FieldDescriptor* resolve_field(DirId dir,
                                     std::string_view token,
                                     bool writable_only,
                                     bool& ambiguous);

bool parse_melody_id(std::string_view s, uint8_t& out);
bool parse_button_id(std::string_view s, drivers::Button& out);
bool parse_night_override(std::string_view val, services::NightOverride& out);

void execute_get(const CliServices& services,
                 DirId dir,
                 const std::string_view* args,
                 size_t argc,
                 CliWriter& out);

bool execute_set(CliServices& services,
                 DirId dir,
                 const std::string_view* args,
                 size_t argc,
                 CliWriter& out);

void export_config(const CliServices& services, CliWriter& out);
void print_dir_help(DirId dir, CliWriter& out);

template <typename Fn>
void for_each_subdir(DirId parent, Fn&& fn) {
    extern const SubDirSpec kSubDirs[];
    extern const size_t kSubDirCount;
    for (size_t i = 0; i < kSubDirCount; ++i) {
        if (kSubDirs[i].parent == parent) {
            fn(kSubDirs[i]);
        }
    }
}

template <typename Fn>
void for_each_command(DirId dir, Fn&& fn) {
    extern const CommandSpec kCommands[];
    extern const size_t kCommandCount;
    for (size_t i = 0; i < kCommandCount; ++i) {
        if (kCommands[i].dir == dir) {
            fn(kCommands[i]);
        }
    }
}

template <typename Fn>
void for_each_field(DirId dir, Fn&& fn) {
    extern const FieldDescriptor kFields[];
    extern const size_t kFieldCount;
    for (size_t i = 0; i < kFieldCount; ++i) {
        if (kFields[i].dir == dir) {
            fn(kFields[i]);
        }
    }
}

extern const char* const kValuesSound[];
extern const size_t kValuesSoundCount;
extern const char* const kValuesDiagSubcmds[];
extern const size_t kValuesDiagSubcmdsCount;
extern const char* const kValuesDiagEnv[];
extern const size_t kValuesDiagEnvCount;
extern const char* const kValuesDiagSuite[];
extern const size_t kValuesDiagSuiteCount;
extern const char* const kValuesOverride[];
extern const size_t kValuesOverrideCount;
extern const char* const kValuesButtons[];
extern const size_t kValuesButtonsCount;
extern const char* const kValuesPatch[];
extern const size_t kValuesPatchCount;
extern const char* const kValuesOscMode[];
extern const size_t kValuesOscModeCount;
extern const char* const kValuesSmps[];
extern const size_t kValuesSmpsCount;

}  // namespace cli
