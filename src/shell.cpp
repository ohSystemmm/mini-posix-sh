#include "shell.hpp"
#include "executor.hpp"
#include "lexer.hpp"
#include "parser.hpp"

#include <limits.h>
#include <signal.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>


namespace msh {
    namespace {
        std::string shorten_home(const std::string& cwd) {
            const char* home = std::getenv("HOME");
            if (!home || *home == '\0') {
                return cwd;
            }
            std::string home_str(home);
            if (cwd == home_str) {
                return "~";
            }
            if (cwd.size() > home_str.size() && cwd.compare(0, home_str.size(), home_str) == 0 && cwd[home_str.size()] == '/') {
                return "~" + cwd.substr(home_str.size());
            }
            return cwd;
        }

        bool has_unquoted_trailing_backslash(const std::string& line) {
            bool in_single = false;
            bool in_double = false;
            bool escaped = false;

            for (char ch : line) {
                if (escaped) {
                    escaped = false;
                    continue;
                }
                if (in_single) {
                    if (ch == '\'') {
                        in_single = false;
                    }
                    continue;
                }
                if (ch == '\\') {
                    escaped = true;
                    continue;
                }
                if (ch == '"' && !in_single) {
                    in_double = !in_double;
                    continue;
                }
                if (ch == '\'' && !in_double) {
                    in_single = true;
                    continue;
                }
            }
            return escaped;
        }
    }

    void Shell::init(bool force_non_interactive) {
        terminal_fd_ = STDIN_FILENO;
        interactive_ = !force_non_interactive && (isatty(terminal_fd_) == 1);

        if (interactive_) {
            while (tcgetpgrp(terminal_fd_) != (shell_pgid_ = getpgrp())) {
                kill(-shell_pgid_, SIGTTIN);
            }
            signal(SIGINT, SIG_IGN);
            signal(SIGQUIT, SIG_IGN);
            signal(SIGTSTP, SIG_IGN);
            signal(SIGTTIN, SIG_IGN);
            signal(SIGTTOU, SIG_IGN);

            shell_pgid_ = getpid();
            if (setpgid(shell_pgid_, shell_pgid_) < 0 && errno != EPERM) {
                std::cerr << "msh: setpgid: " << std::strerror(errno) << "\n";
            }
            tcsetpgrp(terminal_fd_, shell_pgid_);
        } else {
            shell_pgid_ = getpgrp();
        }
    }

    void Shell::request_exit(int code) {
        should_exit_ = true;
        exit_code_ = code;
    }

    std::string Shell::build_prompt() const {
        char buf[PATH_MAX];
        std::string cwd = (getcwd(buf, sizeof(buf)) != nullptr) ? std::string(buf) : "?";
        return shorten_home(cwd) + "$ ";
    }

    int Shell::eval_line(const std::string& line) {
        LexResult lex = Lexer::tokenize(line);
        if (!lex.ok) {
            std::cerr << "msh: " << lex.error << "\n";
            last_status_ = 2;
            return last_status_;
        }

        if (lex.tokens.empty()) {
            return last_status_;
        }

        ParseResult parsed = Parser::parse(lex.tokens, line);
        if (!parsed.ok) {
            std::cerr << "msh: " << parsed.error << "\n";
            last_status_ = 2;
            return last_status_;
        }

        return Executor::execute(parsed.commands, *this);
    }

    int Shell::run_interactive() {
        std::string buffer;
        std::string line;

        while (!should_exit_) {
            jobs_.reap_background(true);

            std::cout << (buffer.empty() ? build_prompt() : "> ") << std::flush;

            if (!std::getline(std::cin, line)) {
                if (std::cin.eof()) {
                    std::cout << "\n";
                    break;
                }
                if (errno == EINTR) {
                    std::cin.clear();
                    continue;
                }
                break;
            }

            if (has_unquoted_trailing_backslash(line)) {
                buffer += line.substr(0, line.size() - 1);
                continue;
            }

            buffer += line;
            eval_line(buffer);
            buffer.clear();
        }

        jobs_.reap_background(false);
        return should_exit_ ? exit_code_ : last_status_;
    }

    int Shell::run_stream(std::istream& input, const std::string& /*source_name*/) {
        std::string buffer;
        std::string line;

        while (!should_exit_ && std::getline(input, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (has_unquoted_trailing_backslash(line)) {
                buffer += line.substr(0, line.size() - 1);
                continue;
            }

            buffer += line;
            eval_line(buffer);
            buffer.clear();
            jobs_.reap_background(false);
        }

        if (!buffer.empty() && !should_exit_) {
            eval_line(buffer);
        }

        jobs_.reap_background(false);
        return should_exit_ ? exit_code_ : last_status_;
    }

    int Shell::run_file(const std::string& path) {
        std::ifstream file(path);
        if (!file.is_open()) {
            std::cerr << "msh: " << path << ": " << std::strerror(errno) << "\n";
            return 127;
        }
        return run_stream(file, path);
    }
}