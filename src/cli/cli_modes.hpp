#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "cli/cli_types.hpp"

namespace services {
class SoundDiagnostics;
}

namespace cli {

bool handle_interactive_char(int ch, uint64_t now_us, CliServices& services, CliWriter& out);
void print_watch_line(const CliServices& services, CliWriter& out);
void inject_button_sequence(CliServices& services, drivers::Button btn, bool long_press, uint64_t now_us);

CliMode cmd_buttons(std::string_view cmd,
                    const std::string_view* args,
                    size_t argc,
                    uint64_t now_us,
                    CliServices& services,
                    CliWriter& out);

void cmd_sounds_action(std::string_view cmd,
                       const std::string_view* args,
                       size_t argc,
                       uint64_t now_us,
                       CliServices& services,
                       services::SoundDiagnostics& diag,
                       CliWriter& out);

void cmd_synth_action(std::string_view cmd,
                      const std::string_view* args,
                      size_t argc,
                      uint64_t now_us,
                      CliServices& services,
                      CliWriter& out);

void cmd_patch_action(std::string_view cmd,
                      const std::string_view* args,
                      size_t argc,
                      uint64_t now_us,
                      CliServices& services,
                      CliWriter& out);

CliMode cmd_midi_action(std::string_view cmd,
                        const std::string_view* args,
                        size_t argc,
                        uint64_t now_us,
                        CliServices& services,
                        CliWriter& out);

void cmd_nightmode_switch(const std::string_view* args,
                          size_t argc,
                          CliServices& services,
                          CliWriter& out);

void cmd_system(std::string_view cmd,
                const std::string_view* args,
                size_t argc,
                const CliServices& services,
                CliWriter& out);

}  // namespace cli
