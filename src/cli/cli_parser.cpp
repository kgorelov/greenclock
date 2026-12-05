#include "cli/cli_parser.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "services/tty_cli.hpp"

namespace cli {

void CliWriter::write(const char* text) {
    io_.write_str(text);
}

void CliWriter::write_sv(std::string_view sv) {
    char buf[192]{};
    while (!sv.empty()) {
        const size_t chunk = std::min(sv.size(), sizeof(buf) - 1);
        std::memcpy(buf, sv.data(), chunk);
        buf[chunk] = '\0';
        io_.write_str(buf);
        sv.remove_prefix(chunk);
    }
}

void CliWriter::fmt(const char* format, ...) {
    char buf[192]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);
    io_.write_str(buf);
}

TokenStream tokenize_line(std::string_view line) {
    TokenStream out{};
    size_t pos = 0;

    while (pos < line.size() && out.count < TokenStream::kMaxTokens) {
        while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) {
            ++pos;
        }
        if (pos >= line.size() || line[pos] == '#') {
            break;
        }
        if (line[pos] == '=') {
            out.items[out.count++] = line.substr(pos, 1);
            ++pos;
            continue;
        }

        const size_t start = pos;
        while (pos < line.size() &&
               line[pos] != ' ' &&
               line[pos] != '\t' &&
               line[pos] != '=' &&
               line[pos] != '#') {
            ++pos;
        }
        out.items[out.count++] = line.substr(start, pos - start);
    }

    return out;
}

}  // namespace cli
