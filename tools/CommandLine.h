#pragma once

#include <iostream>
#include <span>
#include <string_view>

namespace OpenNFS::Tools {
    struct Command {
        std::string_view name;
        std::string_view usage;
        int (*run)(int argc, char **argv);
    };

    inline int RunCommands(int argc, char **argv, std::span<Command const> commands) {
        auto printHelp = [&] {
            std::cout << "Usage: " << argv[0] << " <command> [arguments]\n\n";
            for (auto const &command : commands)
                std::cout << "  " << command.usage << '\n';
        };
        if (argc < 2) {
            printHelp();
            return 2;
        }
        std::string_view const name = argv[1];
        if (name == "--help" || name == "-h") {
            printHelp();
            return 0;
        }
        for (auto const &command : commands) {
            if (command.name != name)
                continue;
            if (argc == 3 && std::string_view(argv[2]) == "--help") {
                std::cout << "Usage: " << argv[0] << ' ' << command.usage << '\n';
                return 0;
            }
            return command.run(argc - 1, argv + 1);
        }
        std::cerr << "Unknown command: " << name << '\n';
        printHelp();
        return 2;
    }
} // namespace OpenNFS::Tools
