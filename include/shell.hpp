#pragma once

#include "jobs.hpp"

#include <sys/types.h>

#include <iosfwd>
#include <string>


namespace msh {
    class Shell {
        public:
            void init(bool force_non_interactive = false);

            int run_interactive();
            int run_stream(std::istream& input, const std::string& source_name);
            int run_file(const std::string& path);
            int eval_line(const std::string& line);

            int last_status() const { return last_status_; }
            void set_last_status(int status) { last_status_ = status; }

            bool should_exit() const { return should_exit_; }
            int exit_code() const { return exit_code_; }
            void request_exit(int code);

            bool interactive() const { return interactive_; }
            int terminal_fd() const { return terminal_fd_; }
            pid_t pgid() const { return shell_pgid_; }

            JobTable& jobs() { return jobs_; }
            const JobTable& jobs() const { return jobs_; }

        private:
            std::string build_prompt() const;

            int last_status_ = 0;
            bool should_exit_ = false;
            int exit_code_ = 0;
            bool interactive_ = false;
            int terminal_fd_ = -1;
            pid_t shell_pgid_ = -1;
            JobTable jobs_;
    };
}