#pragma once
#ifndef _Task_Polling_Monitor_
#define _Task_Polling_Monitor_
#include "Task_Manager.h"
#include "post_processing.h"
#include "POLLING_tool.h"
#include "../../include/Error_Recovery_include/RecoveryPollingBridge.h"
#include <unordered_map>
#include <atomic>
#include <thread>
#include <mutex>
#include <chrono>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <iomanip>
#include <iostream>

namespace POLLING
{
    template <typename T>
    struct JobProcessor
    {
        static void process(T& manager, Job& job) = delete;
    };

    template <>
    struct JobProcessor<Task_Manager_ssh>
    {
        static void process(Task_Manager_ssh& manager, Job& job)
        {
            if (job.job_type == "hull") {
                Task_Post_ssh post(manager, job, manager.get_VASPMATE_());
                vector<double> ref_en; ref_en.resize(0);
                post.calculate_hull(ref_en);
            } else if (job.job_type == "elae") {
                Task_Post_ssh post(manager, job, manager.get_VASPMATE_());
                post.calculate_elae();
            } else if (job.job_type == "elas") {
                Task_Post_ssh post(manager, job, manager.get_VASPMATE_());
                post.calculate_elas();
            }
        }
    };

    template <>
    struct JobProcessor<Task_Manager>
    {
        static void process(Task_Manager& manager, Job& job)
        {
            if (job.job_type == "hull") {
                Task_Post post(manager, job, manager.get_VASPMATE_());
                vector<double> ref_en; ref_en.resize(0);
                post.calculate_hull(ref_en);
            } else if (job.job_type == "elae") {
                Task_Post post(manager, job, manager.get_VASPMATE_());
                post.calculate_elae();
            } else if (job.job_type == "elas") {
                Task_Post post(manager, job, manager.get_VASPMATE_());
                post.calculate_elas();
            }
        }
    };
};

namespace POLLING
{
    template<typename ManagerType>
    class Task_Monitor 
    {
    public:
        /*
        Task_Monitor(ManagerType& manager, Job& job) 
            : manager(manager), job(job), active(false)
        {
            string base_dir = extract_directory_path(job.job_folder);
            pid_file_path = base_dir + job.job_name + "_VASPMATE.pid";
            log_file_path = base_dir + job.job_name + "_VASPMATE.log";
        }
        */
        Task_Monitor(ManagerType& manager, Job& job, bool recovery_enabled = false)
            : manager(manager), active(false), job(job), recovery_enabled(recovery_enabled)
        {
            string base_dir = extract_directory_path(job.job_folder);
            pid_file_path = base_dir + job.job_name + "_VASPMATE.pid";
            log_file_path = base_dir + job.job_name + "_VASPMATE.log";
        }
        
        ~Task_Monitor() { stop_polling(); }
        
        int start_polling(int interval_sec, int wait_count);
        int stop_polling();
        
        int create_polling(const string& script_file, const string& command);
        int re_create_polling();
        int stop_job();
        
        void wait();
        
    private:
        void run_polling(int wait_count);
        void interruptible_sleep(int seconds);
        void log(const string& message);

        void write_pidfile();
        void remove_pidfile();
        
        ManagerType& manager;
        thread polling_thread;
        atomic<bool> active;
        mutex job_mutex;
        mutex log_mutex;
        Job job;
        int polling_interval = 60;
        bool recovery_enabled = false;

        string pid_file_path;
        string log_file_path;
    };

    template<typename ManagerType>
    void Task_Monitor<ManagerType>::interruptible_sleep(int seconds) 
    {
        const int CHECK_INTERVAL = 5;
        int remaining = seconds;
        while (active.load() && remaining > 0) 
        {
            int sleep_time = min(CHECK_INTERVAL, remaining);
            this_thread::sleep_for(chrono::seconds(sleep_time));
            remaining -= sleep_time;
        }
    }

    template<typename ManagerType>
    void Task_Monitor<ManagerType>::log(const string& message)
    {
        try {
            lock_guard<mutex> lock(log_mutex);
            string current_log_path = log_file_path;
            static mutex cout_mutex;
            {
                lock_guard<mutex> cout_lock(cout_mutex);
                cout << "[" << job.job_name << "] Logging to: " << current_log_path << endl;
            }
            if (current_log_path.empty())
            {
                cerr << "Log path not initialized!" << endl;
                return;
            }
            ofstream logfile(current_log_path, ios::app);
            if (!logfile.is_open())
            {
                cerr << "Failed to open log file: " << current_log_path << endl;
                return;
            }
            time_t now = time(nullptr);
            string time_str = to_Local_String(now);
            if (!time_str.empty() && time_str.back() == '\n')
                time_str.pop_back();
            logfile << "[" << time_str << "] " << message << endl;
        }
        catch (const exception& e) {
            cerr << "Log error: " << e.what() << endl;
        }
    }

    template<typename ManagerType>
    void Task_Monitor<ManagerType>::write_pidfile()
    {
        ofstream pidfile(pid_file_path);
        if (!pidfile.is_open())
        {
            log("Failed to create PID file: " + pid_file_path);
            return;
        }
        pidfile << "# VASPMATE Job Monitor PID File\n";
        pidfile << "job_name: " << job.job_name << "\n";
        pidfile << "job_id: " << job.job_id << "\n";
        pidfile << "job_folder: " << job.job_folder << "\n";
        pidfile << "status: " << (active ? "running" : "stopped") << "\n";
        pidfile << "polling_interval: " << polling_interval << "\n";
        pidfile << "log_path: " << log_file_path << "\n";
        pidfile << "created: " << to_Local_String(time(nullptr)) << "\n";
        log("PID file created: " + pid_file_path);
    }

    template<typename ManagerType>
    void Task_Monitor<ManagerType>::remove_pidfile()
    {
        if (VM_fileexist(pid_file_path.c_str()))
        {
            if (remove(pid_file_path.c_str()) == 0)
                log("PID file removed: " + pid_file_path);
            else
                log("Failed to remove PID file: " + pid_file_path);
        }
    }

    template<typename ManagerType>
    int Task_Monitor<ManagerType>::start_polling(int interval_sec, int wait_count)
    {
        if (active.load())
            return -1;
        lock_guard<mutex> lock(job_mutex);
        polling_interval = interval_sec;
        remove_pidfile();
        active.store(true);
        log("Starting polling daemon for job: " + job.job_name);
        log("Polling interval: " + to_string(interval_sec) + " seconds");
        log(string("Automatic recovery: ") + (recovery_enabled ? "enabled" : "disabled"));
        polling_thread = thread([this, wait_count]() { 
            this->write_pidfile();
            this->run_polling(wait_count);
            this->remove_pidfile();
        });
        return 0;
    }

    template<typename ManagerType>
    int Task_Monitor<ManagerType>::stop_polling() 
    {
        if (!active.load()) return 0;
        active.store(false);
        if (polling_thread.joinable())
            polling_thread.join();
        return 0;
    }

    template<typename ManagerType>
    int Task_Monitor<ManagerType>::create_polling(const string& script_file, const string& command) 
    {
        int result = manager.submit_Job(job.job_name, script_file, command);
        if (result != 0)
            return result;
        return 0;
    }

    template<typename ManagerType>
    int Task_Monitor<ManagerType>::re_create_polling()
    {
        stop_job();
        int result = manager.re_submit_Job(job.job_name);
        if (result != 0) return result;
        return 0;
    }

    template<typename ManagerType>
    int Task_Monitor<ManagerType>::stop_job()
    {
        //if (job.job_status == Status::PENDING || job.job_status == Status::RUNNING)
        //  manager.delete_Job(job.job_id);
        if (!job.job_id.empty() &&
    (job.job_status == Status::PENDING ||
     job.job_status == Status::RUNNING ||
     job.job_status == Status::SUBMITTED))
{
    string delete_result = manager.delete_Job(job.job_id);

if (delete_result != "SUCCESS")
{
    cerr << "[ERROR] Failed to cancel scheduler job "
         << job.job_id
         << ": "
         << delete_result
         << endl;

    return -1;
}

}
        job.job_status = Status::CANCEL;
        job.job_id = "";
        time_t updated_time = time(nullptr);
        job.job_updated_time = to_Local_String(updated_time);
        if (active.load())
            stop_polling();
        return manager.update_Job(job);
    }

    template<typename ManagerType>
    void Task_Monitor<ManagerType>::run_polling(int wait_count) 
    {
        log("Polling started for job: " + job.job_name);

        // ============================================================
        // Fig. 7(a) benchmark switch.
        // Benchmarking is enabled only when BOTH environment variables
        // VASPMATE_BENCH_N and VASPMATE_BENCH_LOG are defined.
        // Normal daemon behavior is unchanged when they are absent.
        // ============================================================
        const char* bench_n_env = std::getenv("VASPMATE_BENCH_N");
        const char* bench_log_env = std::getenv("VASPMATE_BENCH_LOG");

        size_t bench_expected_n = 0;
        if (bench_n_env != nullptr)
            bench_expected_n = static_cast<size_t>(
                std::strtoull(bench_n_env, nullptr, 10));

        const bool bench_enabled =
            (bench_expected_n > 0 &&
             bench_log_env != nullptr &&
             bench_log_env[0] != '\0');

        unsigned long long bench_cycle = 0;

        int idle_count = 0;
        while (active.load())
        {
            if (!VM_fileexist(pid_file_path.c_str()))
            {
                log("PID file removed, terminating polling");
                active.store(false);
                break;
            }
            // Start timing the ACTIVE polling pass.
            // The configured sleep interval is intentionally excluded.
            auto bench_cycle_start = std::chrono::steady_clock::now();

            vector<Task> tasks;
            {
                lock_guard<mutex> lock(job_mutex);
                tasks = manager.get_Tasks_By_Job(job.job_name);
            }
            if (tasks.empty())
            {
                idle_count++;
                if (idle_count >= wait_count)
                {
                    log("No tasks for " + to_string(wait_count) + " consecutive polls, terminating polling");
                    active.store(false);
                    break;
                }
                if (idle_count % 5 == 0) 
                {
                    log("Waiting for tasks... (job: " + job.job_name + ")");
                }
                interruptible_sleep(polling_interval);
                continue;
            }
            // The original polling/status/submission code below is retained unchanged.
            if (recovery_enabled)
            {
                for (auto& task : tasks)
                {
                    if (task.task_status != Status::FAILED)
                        continue;
                    try
                    {
                        ERROR_RECOVERY::PollingRecoveryResult recovery_result =
                            ERROR_RECOVERY::recoverFailedTask(manager, task);
                        if (recovery_result.shouldLog)
                        {
                            log("Recovery result for internal task " + task.task_UUID +
                                " (scheduler task " + recovery_result.oldTaskId + "): " +
                                ERROR_RECOVERY::toString(recovery_result.status) + " / " +
                                ERROR_RECOVERY::toString(recovery_result.errorCode) + " / " +
                                recovery_result.message);
                            if (!recovery_result.artifacts.originalRunDirectory.empty())
                                log("Recovery original failed run: " + recovery_result.artifacts.originalRunDirectory);
                            if (!recovery_result.newTaskId.empty())
                                log("Recovery resubmission: " + recovery_result.oldTaskId + " -> " + recovery_result.newTaskId);
                        }
                    }
                    catch (const exception& e)
                    {
                        log("Recovery exception for task " + task.task_UUID + ": " + e.what());
                    }
                    catch (...)
                    {
                        log("Unknown recovery exception for task " + task.task_UUID);
                    }
                }
            }

            int total_tasks = tasks.size();
            int completed_tasks = 0;
            for (auto& task : tasks)
            {
                if (task.task_status == Status::COMPLETED || task.task_status == Status::FAILED || task.task_status == Status::STOP)
                    completed_tasks++;
                if (recovery_enabled && task.task_status == Status::COMPLETED)
                {
                    try
                    {
                        ERROR_RECOVERY::PollingRecoveryResult completion_result =
                            ERROR_RECOVERY::finalizeCompletedTask(manager, task);
                        if (completion_result.shouldLog)
                        {
                            log("Recovery completed for scheduler task " + task.task_id +
                                ": " + completion_result.message);
                            if (!completion_result.artifacts.recoveredRunDirectory.empty())
                                log("Recovery recovered run: " + completion_result.artifacts.recoveredRunDirectory);
                        }
                    }
                    catch (const exception& e)
                    {
                        log("Recovery finalization exception for task " + task.task_UUID + ": " + e.what());
                    }
                }
                if (task.task_status == Status::COMPLETED && task.task_convergence == Convergence::UnChecked)
                    manager.update_Task_Convergence(task);
            }
            if (completed_tasks == total_tasks)
            {
                idle_count++;
                if (idle_count >= wait_count)
                {
                    JobProcessor<ManagerType>::process(manager, job);
                    log("All tasks completed for " + to_string(wait_count) + " consecutive polls, terminating polling");
                    active.store(false);
                    break;
                }
                log("All tasks completed (" + to_string(completed_tasks) + "/" + to_string(total_tasks) + "), continuing polling");
                interruptible_sleep(polling_interval);
                continue;
            }
            idle_count = 0;
            bool updated = false;
            for (auto& task : tasks) 
            { 
                if(task.task_status == Status::SUBMITTED)
                {
                    manager.submit_Task(task.job_name, task.task_UUID);
                    manager.update_Task_Status(task);
                    updated = true;
                    log("Submitted task: " + task.task_UUID);
                }
                else if(task.task_status == Status::PENDING || task.task_status == Status::RUNNING)
                {
                    auto previous_status = task.task_status;
                    manager.update_Task_Status(task);
                    if (previous_status != task.task_status)
                        log("Task status updated: " + task.task_UUID + " -> " + Status_To_String(task.task_status));
                }
            }

            // ============================================================
            // Fig. 7(a): record one complete ACTIVE polling pass.
            //
            // Only write a data point after ALL expected tasks have been
            // registered. This avoids recording partial-registration passes.
            //
            // The measured interval includes:
            //   1) reading registered tasks from SQLite,
            //   2) looping over all tasks,
            //   3) scheduler state query for PENDING/RUNNING tasks,
            //   4) state conversion and SQLite task update.
            //
            // It excludes interruptible_sleep(polling_interval).
            // ============================================================
            if (bench_enabled && tasks.size() == bench_expected_n)
            {
                auto bench_cycle_end = std::chrono::steady_clock::now();
                double bench_seconds =
                    std::chrono::duration<double>(
                        bench_cycle_end - bench_cycle_start).count();

                ++bench_cycle;

                std::ofstream bench_file(bench_log_env, std::ios::app);
                if (bench_file.is_open())
                {
                    bench_file << bench_cycle << ","
                               << tasks.size() << ","
                               << std::fixed << std::setprecision(9)
                               << bench_seconds << ","
                               << (static_cast<double>(tasks.size()) /
                                   bench_seconds)
                               << "\n";
                }
            }

            interruptible_sleep(polling_interval);
            time_t updated_time = time(nullptr);
            job.job_updated_time = to_Local_String(updated_time);
            job.job_completed_tasks = completed_tasks;
            manager.update_Job(job);
        }
        if (!active.load())
            log("Polling terminated by request");
        else
            log("Polling stopped unexpectedly");
    }

    template<typename ManagerType>
    void Task_Monitor<ManagerType>::wait() 
    {
        if (polling_thread.joinable())
            polling_thread.join();
    }
};

#endif