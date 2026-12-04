#include "builtins.hpp"
#include "shell.hpp"

#include <limits.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>


extern char** environ;

namespace msh::builtins {
    namespace {
        bool is_valid_identifier(const std::string& name) {
            if (name.empty()) {
                return false;
            }
            if (!std::isalpha(static_cast<unsigned char>(name[0])) && name[0] != '_') {
                return false;
            }
            for (std::size_t i = 1; i < name.size(); ++i) {
                if (!std::isalnum(static_cast<unsigned char>(name[i])) && name[i] != '_') {
                    return false;
                }
            }
            return true;
        }

        std::string get_cwd_string() {
            char buf[PATH_MAX];
            if (getcwd(buf, sizeof(buf)) != nullptr) {
                return std::string(buf);
            }
            return {};
        }

        int builtin_cd(const std::vector<std::string>& args) {
            if (args.size() > 2) {
                std::cerr << "msh: cd: too many arguments\n";
                return 1;
            }

            std::string target;
            bool print_dir = false;

            if (args.size() == 1) {
                const char* home = std::getenv("HOME");
                if (!home || *home == '\0') {
                    std::cerr << "msh: cd: HOME not set\n";
                    return 1;
                }
                target = home;
            } else if (args[1] == "-") {
                const char* oldpwd = std::getenv("OLDPWD");
                if (!oldpwd || *oldpwd == '\0') {
                    std::cerr << "msh: cd: OLDPWD not set\n";
                    return 1;
                }
                target = oldpwd;
                print_dir = true;
            } else {
                target = args[1];
            }

            std::string old_cwd = get_cwd_string();
            if (old_cwd.empty()) {
                const char* pwd_env = std::getenv("PWD");
                if (pwd_env) {
                    old_cwd = pwd_env;
                }
            }

            if (chdir(target.c_str()) != 0) {
                std::cerr << "msh: cd: " << target << ": " << std::strerror(errno) << "\n";
                return 1;
            }

            if (!old_cwd.empty()) {
                setenv("OLDPWD", old_cwd.c_str(), 1);
            }

            std::string new_cwd = get_cwd_string();
            if (!new_cwd.empty()) {
                setenv("PWD", new_cwd.c_str(), 1);
                if (print_dir) {
                    std::cout << new_cwd << "\n";
                }
            } else if (print_dir) {
                std::cout << target << "\n";
            }
            return 0;
        }

        int builtin_pwd() {
            std::string cwd = get_cwd_string();
            if (cwd.empty()) {
                std::cerr << "msh: pwd: " << std::strerror(errno) << "\n";
                return 1;
            }
            std::cout << cwd << "\n";
            return 0;
        }

        int builtin_echo(const std::vector<std::string>& args) {
            bool newline = true;
            std::size_t start = 1;

            if (args.size() > 1 && args[1] == "-n") {
                newline = false;
                start = 2;
            }

            for (std::size_t i = start; i < args.size(); ++i) {
                if (i > start) {
                    std::cout << ' ';
                }
                std::cout << args[i];
            }
            if (newline) {
                std::cout << '\n';
            }
            std::cout.flush();
            return 0;
        }

        int builtin_export(const std::vector<std::string>& args) {
            if (args.size() == 1) {
                std::vector<std::string> entries;
                if (environ) {
                    for (char** env = environ; *env != nullptr; ++env) {
                        entries.emplace_back(*env);
                    }
                }
                std::sort(entries.begin(), entries.end());
                for (const auto& entry : entries) {
                    std::cout << "export " << entry << "\n";
                }
                return 0;
            }

            int status = 0;
            for (std::size_t i = 1; i < args.size(); ++i) {
                const std::string& arg = args[i];
                std::size_t eq = arg.find('=');
                if (eq == std::string::npos) {
                    if (!is_valid_identifier(arg)) {
                        std::cerr << "msh: export: '" << arg << "': not a valid identifier\n";
                        status = 1;
                        continue;
                    }
                    if (std::getenv(arg.c_str()) == nullptr) {
                        setenv(arg.c_str(), "", 0);
                    }
                } else {
                    std::string name = arg.substr(0, eq);
                    std::string value = arg.substr(eq + 1);
                    if (!is_valid_identifier(name)) {
                        std::cerr << "msh: export: '" << arg << "': not a valid identifier\n";
                        status = 1;
                        continue;
                    }
                    if (setenv(name.c_str(), value.c_str(), 1) != 0) {
                        std::cerr << "msh: export: " << std::strerror(errno) << "\n";
                        status = 1;
                    }
                }
            }
            return status;
        }

        int builtin_unset(const std::vector<std::string>& args) {
            int status = 0;
            for (std::size_t i = 1; i < args.size(); ++i) {
                const std::string& name = args[i];
                if (!is_valid_identifier(name)) {
                    std::cerr << "msh: unset: '" << name << "': not a valid identifier\n";
                    status = 1;
                    continue;
                }
                unsetenv(name.c_str());
            }
            return status;
        }

        int builtin_exit(const std::vector<std::string>& args, Shell& shell) {
            if (args.size() > 2) {
                std::cerr << "msh: exit: too many arguments\n";
                return 1;
            }

            int code = shell.last_status();
            if (args.size() == 2) {
                try {
                    std::size_t pos = 0;
                    long parsed = std::stol(args[1], &pos, 10);
                    if (pos != args[1].size()) {
                        throw std::invalid_argument("trailing characters");
                    }
                    code = static_cast<int>(parsed & 0xff);
                } catch (...) {
                    std::cerr << "msh: exit: " << args[1] << ": numeric argument required\n";
                    shell.request_exit(2);
                    return 2;
                }
            }

            shell.request_exit(code);
            return code;
        }

        int builtin_jobs(Shell& shell) {
            shell.jobs().reap_background(false);
            for (const auto& job : shell.jobs().list()) {
                const char* state_str = "Running";
                if (job.state == JobState::Stopped) {
                    state_str = "Stopped";
                } else if (job.state == JobState::Done) {
                    state_str = "Done";
                }
                std::cout << "[" << job.id << "] " << state_str << "\t" << job.command << "\n";
            }
            return 0;
        }

        Job* resolve_job_arg(const std::vector<std::string>& args, Shell& shell, const char* cmd_name) {
            if (args.size() > 2) {
                std::cerr << "msh: " << cmd_name << ": too many arguments\n";
                return nullptr;
            }
            if (args.size() == 1) {
                Job* job = shell.jobs().most_recent();
                if (!job) {
                    std::cerr << "msh: " << cmd_name << ": current: no such job\n";
                }
                return job;
            }

            std::string spec = args[1];
            if (!spec.empty() && spec[0] == '%') {
                spec = spec.substr(1);
            }
            try {
                std::size_t pos = 0;
                int id = std::stoi(spec, &pos, 10);
                if (pos != spec.size()) {
                    throw std::invalid_argument("trailing");
                }
                Job* job = shell.jobs().find_by_id(id);
                if (!job) {
                    std::cerr << "msh: " << cmd_name << ": " << args[1] << ": no such job\n";
                }
                return job;
            } catch (...) {
                std::cerr << "msh: " << cmd_name << ": " << args[1] << ": no such job\n";
                return nullptr;
            }
        }

        int builtin_fg(const std::vector<std::string>& args, Shell& shell) {
            Job* job = resolve_job_arg(args, shell, "fg");
            if (!job) {
                return 1;
            }

            const int job_id = job->id;
            const pid_t pgid = job->pgid;
            std::cout << job->command << "\n";

            std::fill(job->stopped.begin(), job->stopped.end(), false);
            job->state = JobState::Running;

            if (shell.interactive() && shell.terminal_fd() >= 0) {
                tcsetpgrp(shell.terminal_fd(), pgid);
            }

            if (kill(-pgid, SIGCONT) < 0) {
                std::cerr << "msh: fg: " << std::strerror(errno) << "\n";
                if (shell.interactive() && shell.terminal_fd() >= 0) {
                    tcsetpgrp(shell.terminal_fd(), shell.pgid());
                }
                return 1;
            }

            return shell.jobs().wait_for_foreground(job_id, shell.interactive(), shell.pgid(), shell.terminal_fd());
        }

        int builtin_bg(const std::vector<std::string>& args, Shell& shell) {
            Job* job = resolve_job_arg(args, shell, "bg");
            if (!job) {
                return 1;
            }

            std::fill(job->stopped.begin(), job->stopped.end(), false);
            job->state = JobState::Running;

            if (kill(-job->pgid, SIGCONT) < 0) {
                std::cerr << "msh: bg: " << std::strerror(errno) << "\n";
                return 1;
            }

            std::cout << "[" << job->id << "] " << job->command << " &\n";
            return 0;
        }

        int builtin_type(const std::vector<std::string>& args) {
            int status = 0;
            for (std::size_t i = 1; i < args.size(); ++i) {
                const std::string& cmd = args[i];
                if (is_builtin(cmd)) {
                    std::cout << cmd << " is a shell builtin\n";
                    continue;
                }
                auto resolved = find_in_path(cmd);
                if (resolved.has_value()) {
                    std::cout << cmd << " is " << *resolved << "\n";
                } else {
                    std::cerr << "msh: type: " << cmd << ": not found\n";
                    status = 1;
                }
            }
            return status;
        }

        int builtin_help() {
            std::cout
                << "mini-posix-sh (msh) - simple POSIX shell in C++\n"
                << "Builtins:\n"
                << "  cd [dir | -]         Change working directory\n"
                << "  pwd                  Print working directory\n"
                << "  echo [-n] [args...]  Write arguments to stdout\n"
                << "  export [NAME[=VAL]]  Set or display environment variables\n"
                << "  unset NAME...        Remove environment variables\n"
                << "  jobs                 List active background/stopped jobs\n"
                << "  fg [%id]             Bring job to foreground\n"
                << "  bg [%id]             Resume stopped job in background\n"
                << "  type cmd...          Show command resolution\n"
                << "  exit [code]          Exit the shell\n"
                << "  help                 Show this help message\n"
                << "Features: pipelines (|), redirections (<, >, >>, 2>, 2>&1),\n"
                << "  lists (;, &&, ||), background (&), quotes, globs, $VAR/$?/$$/~\n";
            return 0;
        }

        bool is_executable_file(const std::string& path) {
            struct stat st{};
            if (stat(path.c_str(), &st) != 0) {
                return false;
            }
            if (S_ISDIR(st.st_mode)) {
                return false;
            }
            return access(path.c_str(), X_OK) == 0;
        }
    }

    bool is_builtin(const std::string& name) {
        return name == "cd" || name == "pwd" || 
            name == "echo" || name == "export" ||
            name == "unset" || name == "exit" ||
            name == "jobs" || name == "fg" ||
            name == "bg" || name == "type" || 
            name == "help" || name == "true" || 
            name == "false" || name == ":";
    }

    int run(const std::vector<std::string>& args, Shell& shell) {
        if (args.empty()) {
            return 0;
        }
        const std::string& cmd = args[0];
        if (cmd == "cd") {
            return builtin_cd(args);
        }
        if (cmd == "pwd") {
            return builtin_pwd();
        }
        if (cmd == "echo") {
            return builtin_echo(args);
        }
        if (cmd == "export") {
            return builtin_export(args);
        }
        if (cmd == "unset") {
            return builtin_unset(args);
        }
        if (cmd == "exit") {
            return builtin_exit(args, shell);
        }
        if (cmd == "jobs") {
            return builtin_jobs(shell);
        }
        if (cmd == "fg") {
            return builtin_fg(args, shell);
        }
        if (cmd == "bg") {
            return builtin_bg(args, shell);
        }
        if (cmd == "type") {
            return builtin_type(args);
        }
        if (cmd == "help") {
            return builtin_help();
        }
        if (cmd == "true" || cmd == ":") {
            return 0;
        }
        if (cmd == "false") {
            return 1;
        }
        return 127;
    }

    std::optional<std::string> find_in_path(const std::string& command) {
        if (command.empty()) {
            return std::nullopt;
        }
        if (command.find('/') != std::string::npos) {
            if (is_executable_file(command)) {
                return command;
            }
            return std::nullopt;
        }

        const char* path_env = std::getenv("PATH");
        if (!path_env) {
            return std::nullopt;
        }

        std::stringstream ss(path_env);
        std::string dir;
        while (std::getline(ss, dir, ':')) {
            if (dir.empty()) {
                dir = ".";
            }
            std::string candidate = dir;
            if (candidate.back() != '/') {
                candidate.push_back('/');
            }
            candidate += command;
            if (is_executable_file(candidate)) {
                return candidate;
            }
        }
        return std::nullopt;
    }
}