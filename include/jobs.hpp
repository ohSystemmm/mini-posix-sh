#pragma once

#include <sys/types.h>

#include <string>
#include <vector>


namespace msh {
    enum class JobState {
        Running,
        Stopped,
        Done,
    };

    struct Job {
        int id = 0;
        pid_t pgid = -1;
        std::vector<pid_t> pids;
        std::vector<bool> completed;
        std::vector<bool> stopped;
        std::string command;
        JobState state = JobState::Running;
        int last_exit_status = 0;
    };

    class JobTable {
        public:
            int add_job(pid_t pgid, std::vector<pid_t> pids, std::string command, JobState state);
            Job* find_by_id(int id);
            Job* find_by_pgid(pid_t pgid);
            Job* most_recent();

            bool update_process_status(pid_t pid, int wait_status);
            void reap_background(bool print_notifications);
            int wait_for_foreground(int job_id, bool interactive, pid_t shell_pgid, int terminal_fd);
            void remove_done();

            const std::vector<Job>& list() const { return jobs_; }

        private:
            static bool job_is_stopped(const Job& job);
            static bool job_is_completed(const Job& job);
            void refresh_state(Job& job);

            std::vector<Job> jobs_;
            int next_id_ = 1;
    };
}