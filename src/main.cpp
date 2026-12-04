#include "shell.hpp"

#include <iostream>
#include <string>


namespace {
    void print_usage(const char* argv0) {
        std::cout << "Usage: " << argv0 << " [-c command | script_file]\n";
    }
}

int main(int argc, char* argv[]) {
    msh::Shell shell;

    if (argc >= 2) {
        std::string arg1 = argv[1];
        if (arg1 == "-h" || arg1 == "--help") {
            print_usage(argv[0]);
            return 0;
        }
        if (arg1 == "-c") {
            if (argc < 3) {
                std::cerr << "msh: -c: option requires an argument\n";
                return 2;
            }
            shell.init(true);
            int status = shell.eval_line(argv[2]);
            return shell.should_exit() ? shell.exit_code() : status;
        }
        shell.init(true);
        return shell.run_file(arg1);
    }

    shell.init(false);
    if (shell.interactive()) {
        return shell.run_interactive();
    }
    return shell.run_stream(std::cin, "<stdin>");
}