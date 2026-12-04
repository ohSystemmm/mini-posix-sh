#include "executor.hpp"
#include "builtins.hpp"
#include "expander.hpp"
#include "shell.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>


namespace msh {
    namespace {
        struct SavedFd {
            int target_fd = -1;
            int backup_fd = -1;
        };

        void restore_fds(const std::vector<SavedFd>& saved) {
            for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
                if (it->backup_fd >= 0) {
                    dup2(it->backup_fd, it->target_fd);
                    close(it->backup_fd);
                } else {
                    close(it->target_fd);
                }
            }
        }

        bool save_fd(int target_fd, std::vector<SavedFd>* saved) {
            if (!saved) {
                return true;
            }
            int backup = fcntl(target_fd, F_DUPFD_CLOEXEC, 10);
            if (backup < 0 && errno != EBADF) {
                std::cerr << "msh: fcntl: " << std::strerror(errno) << "\n";
                return false;
            }
            saved->push_back(SavedFd{target_fd, backup});
            return true;
        }

        bool apply_redirections(const std::vector<Redirection>& redirections, int last_status, std::vector<SavedFd>* saved) {
            for (const auto& redir : redirections) {
                const int target_fd = (redir.fd >= 0) ? redir.fd : (redir.type == Redirection::Type::Input ? STDIN_FILENO : STDOUT_FILENO);
                std::string target = Expander::expand_word(redir.target, last_status);

                if (!save_fd(target_fd, saved)) {
                    return false;
                }

                if (redir.type == Redirection::Type::DupOutput) {
                    if (target == "-") {
                        close(target_fd);
                        continue;
                    }
                    int src_fd = -1;
                    try {
                        std::size_t pos = 0;
                        src_fd = std::stoi(target, &pos, 10);
                        if (pos != target.size() || src_fd < 0) {
                            throw std::invalid_argument("invalid fd");
                        }
                    } catch (...) {
                        std::cerr << "msh: " << target << ": ambiguous or invalid file descriptor\n";
                        return false;
                    }
                    if (dup2(src_fd, target_fd) < 0) {
                        std::cerr << "msh: " << target << ": " << std::strerror(errno) << "\n";
                        return false;
                    }
                    continue;
                }

                int open_flags = 0;
                if (redir.type == Redirection::Type::Input) {
                    open_flags = O_RDONLY;
                } else if (redir.type == Redirection::Type::OutputTrunc) {
                    open_flags = O_WRONLY | O_CREAT | O_TRUNC;
                } else {
                    open_flags = O_WRONLY | O_CREAT | O_APPEND;
                }

                int fd = open(target.c_str(), open_flags, 0644);
                if (fd < 0) {
                    std::cerr << "msh: " << target << ": " << std::strerror(errno) << "\n";
                    return false;
                }
                if (fd != target_fd) {
                    if (dup2(fd, target_fd) < 0) {
                        std::cerr << "msh: dup2: " << std::strerror(errno) << "\n";
                        close(fd);
                        return false;
                    }
                    close(fd);
                }
            }
            return true;
        }

        void reset_child_signals() {
            signal(SIGINT, SIG_DFL);
            signal(SIGQUIT, SIG_DFL);
            signal(SIGTSTP, SIG_DFL);
            signal(SIGTTIN, SIG_DFL);
            signal(SIGTTOU, SIG_DFL);
            signal(SIGCHLD, SIG_DFL);
        }

        [[noreturn]] void exec_external(const std::vector<std::string>& args) {
            std::vector<char*> argv;
            argv.reserve(args.size() + 1);
            for (const auto& arg : args) {
                argv.push_back(const_cast<char*>(arg.c_str()));
            }
            argv.push_back(nullptr);

            execvp(argv[0], argv.data());

            int err = errno;
            if (err == EACCES) {
                struct stat st{};
                if (stat(argv[0], &st) == 0 && S_ISDIR(st.st_mode)) {
                    std::cerr << "msh: " << args[0] << ": Is a directory\n";
                    _exit(126);
                }
            }
            std::cerr << "msh: " << args[0] << ": " << (err == ENOENT ? "command not found" : std::strerror(err)) << "\n";
            _exit(err == ENOENT ? 127 : 126);
        }

        int execute_pipeline(const Pipeline& pipeline, Shell& shell) {
            if (pipeline.commands.empty()) {
                return 0;
            }

            const int last_status = shell.last_status();

            if (pipeline.commands.size() == 1 && !pipeline.background) {
                const SimpleCommand& cmd = pipeline.commands[0];
                std::vector<std::string> args = Expander::expand_words(cmd.words, last_status);

                if (args.empty()) {
                    std::vector<SavedFd> saved;
                    bool ok = apply_redirections(cmd.redirections, last_status, &saved);
                    restore_fds(saved);
                    return ok ? 0 : 1;
                }

                if (builtins::is_builtin(args[0])) {
                    std::vector<SavedFd> saved;
                    if (!apply_redirections(cmd.redirections, last_status, &saved)) {
                        restore_fds(saved);
                        return 1;
                    }
                    int status = builtins::run(args, shell);
                    restore_fds(saved);
                    return status;
                }
            }

            const std::size_t count = pipeline.commands.size();
            std::vector<pid_t> pids;
            pids.reserve(count);

            pid_t pgid = 0;
            int prev_read_fd = -1;

            for (std::size_t i = 0; i < count; ++i) {
                int pipe_fds[2] = {-1, -1};
                if (i + 1 < count) {
                    if (pipe(pipe_fds) < 0) {
                        std::cerr << "msh: pipe: " << std::strerror(errno) << "\n";
                        if (prev_read_fd >= 0) {
                            close(prev_read_fd);
                        }
                        return 1;
                    }
                }

                std::vector<std::string> args = Expander::expand_words(pipeline.commands[i].words, last_status);

                pid_t pid = fork();
                if (pid < 0) {
                    std::cerr << "msh: fork: " << std::strerror(errno) << "\n";
                    if (prev_read_fd >= 0) {
                        close(prev_read_fd);
                    }
                    if (pipe_fds[0] >= 0) {
                        close(pipe_fds[0]);
                    }
                    if (pipe_fds[1] >= 0) {
                        close(pipe_fds[1]);
                    }
                    return 1;
                }

                if (pid == 0) {
                    pid_t self = getpid();
                    if (pgid == 0) {
                        pgid = self;
                    }
                    setpgid(self, pgid);

                    if (shell.interactive()) {
                        reset_child_signals();
                        if (!pipeline.background && shell.terminal_fd() >= 0) {
                            tcsetpgrp(shell.terminal_fd(), pgid);
                        }
                    }

                    if (prev_read_fd >= 0) {
                        if (dup2(prev_read_fd, STDIN_FILENO) < 0) {
                            std::cerr << "msh: dup2: " << std::strerror(errno) << "\n";
                            _exit(1);
                        }
                        close(prev_read_fd);
                    }

                    if (pipe_fds[1] >= 0) {
                        if (dup2(pipe_fds[1], STDOUT_FILENO) < 0) {
                            std::cerr << "msh: dup2: " << std::strerror(errno) << "\n";
                            _exit(1);
                        }
                        close(pipe_fds[1]);
                    }
                    if (pipe_fds[0] >= 0) {
                        close(pipe_fds[0]);
                    }

                    if (!apply_redirections(pipeline.commands[i].redirections, last_status, nullptr)) {
                        _exit(1);
                    }

                    if (args.empty()) {
                        _exit(0);
                    }
                    if (builtins::is_builtin(args[0])) {
                        _exit(builtins::run(args, shell));
                    }
                    exec_external(args);
                }

                if (pgid == 0) {
                    pgid = pid;
                }
                setpgid(pid, pgid);
                pids.push_back(pid);

                if (prev_read_fd >= 0) {
                    close(prev_read_fd);
                }
                if (pipe_fds[1] >= 0) {
                    close(pipe_fds[1]);
                }
                prev_read_fd = pipe_fds[0];
            }

            if (prev_read_fd >= 0) {
                close(prev_read_fd);
            }

            int job_id = shell.jobs().add_job(pgid, std::move(pids), pipeline.display_text, JobState::Running);

            if (pipeline.background) {
                if (shell.interactive()) {
                    std::cerr << "[" << job_id << "] " << pgid << "\n";
                }
                return 0;
            }

            if (shell.interactive() && shell.terminal_fd() >= 0) {
                tcsetpgrp(shell.terminal_fd(), pgid);
            }

            return shell.jobs().wait_for_foreground(job_id, shell.interactive(), shell.pgid(), shell.terminal_fd());
        }
    }

    int Executor::execute(const CommandList& list, Shell& shell) {
        int status = shell.last_status();
        bool should_run = true;

        for (const CommandEntry& entry : list) {
            if (should_run) {
                status = execute_pipeline(entry.pipeline, shell);
                shell.set_last_status(status);
                if (shell.should_exit()) {
                    break;
                }
            }

            switch (entry.next_connector) {
                case Connector::None:
                case Connector::Sequence:
                    should_run = true;
                    break;
                case Connector::And:
                    should_run = (status == 0);
                    break;
                case Connector::Or:
                    should_run = (status != 0);
                    break;
            }
        }
        return status;
    }
}