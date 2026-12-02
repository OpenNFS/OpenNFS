#include "../../tools/CommandLine.h"
#include <stdexcept>
#include <string_view>

namespace {
    int calls{};
    int CheckArguments(int argc, char **argv) {
        ++calls;
        if (argc != 3 || std::string_view(argv[0]) != "check" || std::string_view(argv[1]) != "asset with spaces.bnk" ||
            std::string_view(argv[2]) != "--play")
            throw std::runtime_error("Subcommand arguments changed");
        return 7;
    }
} // namespace

int main() {
    using namespace OpenNFS::Tools;
    constexpr Command commands[]{{"check", "check asset [--play]", CheckArguments}};
    char executable[] = "tool", command[] = "check", path[] = "asset with spaces.bnk", flag[] = "--play";
    char help[] = "--help", unknown[] = "missing";
    char *valid[]{executable, command, path, flag};
    char *rootHelp[]{executable, help};
    char *commandHelp[]{executable, command, help};
    char *bad[]{executable, unknown};
    if (RunCommands(4, valid, commands) != 7 || calls != 1)
        throw std::runtime_error("Command result was lost");
    if (RunCommands(2, rootHelp, commands) != 0 || RunCommands(3, commandHelp, commands) != 0 || calls != 1)
        throw std::runtime_error("Help ran a command");
    if (RunCommands(1, valid, commands) != 2 || RunCommands(2, bad, commands) != 2 || calls != 1)
        throw std::runtime_error("Invalid command was accepted");
}
