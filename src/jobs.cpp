#include "jobs.hpp"

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <iostream>


namespace msh {
    int JobTable::add_job(pid_t pgid, std::vector<pid_t> pids, std::string command, JobState state) {
        Job job;
        job.id = next_id_++;
        job.pgid = pgid;
        job.completed.assign(pids.size(), false);
        job.stopped.assign(pids.size(), state == JobState::Stopped);
        job.pids = std::move(pids);
        job.command = std::move(command);
        job.state = state;
        jobs_.push_back(std::move(job));
        return jobs_.back().id;
    }

    Job* JobTable::find_by_id(int id) {
        for (auto& job : jobs_) {
            if (job.id == id) {
                return &job;
            }
        }
        return nullptr;
    }

    Job* JobTable::find_by_pgid(pid_t pgid) {
        for (auto& job : jobs_) {
            if (job.pgid == pgid) {
                return &job;
            }
        }
        return nullptr;
    }

    Job* JobTable::most_recent() {
        if (jobs_.empty()) {
            return nullptr;
        }
        return &jobs_.back();
    }

    bool JobTable::job_is_stopped(const Job& job) {
        for (std::size_t i = 0; i < job.pids.size(); ++i) {
            if (!job.completed[i] && !job.stopped[i]) {
                return false;
            }
        }
        return !job_is_completed(job);
    }

    bool JobTable::job_is_completed(const Job& job) {
        for (bool done : job.completed) {
            if (!done) {
                return false;
            }
        }
        return true;
    }

    void JobTable::refresh_state(Job& job) {
        if (job_is_completed(job)) {
            job.state = JobState::Done;
        } else if (job_is_stopped(job)) {
            job.state = JobState::Stopped;
        } else {
            job.state = JobState::Running;
        }
    }

    bool JobTable::update_process_status(pid_t pid, int wait_status) {
        if (pid <= 0) {
            return false;
        }
        for (auto& job : jobs_) {
            for (std::size_t i = 0; i < job.pids.size(); ++i) {
                if (job.pids[i] != pid) {
                    continue;
                }
                if (WIFSTOPPED(wait_status)) {
                    job.stopped[i] = true;
                    job.last_exit_status = 128 + WSTOPSIG(wait_status);
                } else if (WIFEXITED(wait_status)) {
                    job.completed[i] = true;
                    job.stopped[i] = false;
                    job.last_exit_status = WEXITSTATUS(wait_status);
                } else if (WIFSIGNALED(wait_status)) {
                    job.completed[i] = true;
                    job.stopped[i] = false;
                    job.last_exit_status = 128 + WTERMSIG(wait_status);
                }
                refresh_state(job);
                return true;
            }
        }
        return false;
    }

    void JobTable::reap_background(bool print_notifications) {
        while (true) {
            int status = 0;
            pid_t pid = waitpid(-1, &status, WNOHANG | WUNTRACED);
            if (pid < 0) {
                if (errno == EINTR) {
                    continue;
                }
                break;
            }
            if (pid == 0) {
                break;
            }
            update_process_status(pid, status);
        }

        if (print_notifications) {
            for (const auto& job : jobs_) {
                if (job.state == JobState::Done) {
                    std::cerr << "[" << job.id << "] Done\t" << job.command << "\n";
                }
            }
        }
        remove_done();
    }

    int JobTable::wait_for_foreground(int job_id, bool interactive, pid_t shell_pgid, int terminal_fd) {
        Job* job = find_by_id(job_id);
        if (!job) {
            return 0;
        }

        const pid_t job_pgid = job->pgid;

        while (true) {
            job = find_by_id(job_id);
            if (!job || job->state != JobState::Running) {
                break;
            }

            int status = 0;
            pid_t pid = waitpid(-job_pgid, &status, WUNTRACED);
            if (pid < 0) {
                if (errno == EINTR) {
                    continue;
                }
                break;
            }
            update_process_status(pid, status);
        }

        if (interactive && terminal_fd >= 0 && shell_pgid > 0) {
            tcsetpgrp(terminal_fd, shell_pgid);
        }

        job = find_by_id(job_id);
        int exit_status = job ? job->last_exit_status : 0;

        if (job && job->state == JobState::Stopped) {
            std::cerr << "\n[" << job->id << "] Stopped\t" << job->command << "\n";
        } else if (job && job->state == JobState::Done) {
            remove_done();
        }
        return exit_status;
    }

    void JobTable::remove_done() {
        jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(), [](const Job& j) { return j.state == JobState::Done; }), jobs_.end());
        if (jobs_.empty()) {
            next_id_ = 1;
        }
    }
}