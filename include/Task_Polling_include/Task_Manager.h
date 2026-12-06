#pragma once
#ifndef _Task_Polling_Manager_
#define _Task_Polling_Manager_
#include <fstream>
#include "Database.h"
#include "Scheduler.h"
#include "UUID.h"
#include "Task.h"
#include "POLLING_tool.h"
#include "../../include/ssh_include/session.h"
#include "../../include/ssh_include/operator.h"
using namespace std;

namespace POLLING
{
    class Task_Manager
    {
        public:
            Task_Manager(Database& db, unique_ptr<Scheduler> scheduler, string VASPMATE_):db(db), scheduler(move(scheduler)), VASPMATE_(VASPMATE_)
            {
                if (!this->scheduler)
                    throw runtime_error("Invalid scheduler pointer");
            }
            int create_Job(const string& job_name, const string& job_user, const string& job_type, const string& job_folder);
            int create_Task_To_Job(const string& job_name, const string& task_user, const string& task_id, const string& task_submit_path, const string& task_ssh_file);
            int remove_Task(const string& job_name, const string& task_id) const { return db.remove_Task(job_name, task_id); }
            int submit_Task(const string& job_name, const string& UUID);
            int re_submit_Task(const string& job_name, const string& UUID);
            int submit_Job(const string& job_name, const string& log_file, const string& VASPMATE_path);
            int re_submit_Job(const string& job_name);
            int update_Job(Job job);
            Job get_Job(const string& job_name) const { return db.get_Job(job_name); }
            vector<Task> get_Tasks_Status(const string& job_name, Status status);
            string get_Submit_Script_Path(const string& task_id) const { return scheduler->get_Submit_Script_Path(task_id); }
            string delete_Task(const string& task_id) const { return scheduler->delete_Task(task_id); }
            string delete_Job(const string& job_id) const { return scheduler->delete_Task(job_id); }
            vector<Task> get_Tasks_By_Job(const string& job_name) const { return db.get_Tasks_By_Job(job_name); }
            Task get_Task_By_id(const string& job_name, const string& task_id) const { return db.get_Task_By_id(job_name, task_id); }
            string get_VASPMATE_() const { return this->VASPMATE_; }
            int write_task(vector<Task> tasks);
            int update_Task_Status(Task& Task);
            int update_Task_Convergence(Task& Task);
            int write_job(string& job_name);
            int write_sdui(string& db_file, string& job_name);
        private:
            Database& db;
            unique_ptr<Scheduler> scheduler;
            string VASPMATE_;
    };
    class Task_Manager_ssh
    {
        public:
            Task_Manager_ssh(Database& db, unique_ptr<Scheduler> sched_local, unique_ptr<Scheduler_ssh> sched_remote, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops, string VASPMATE_)
                : db(db), sched_local(move(sched_local)), sched_remote(move(sched_remote)), ssh_ops(move(ssh_ops)), VASPMATE_(VASPMATE_)
            {
                if (!this->sched_remote || !this->ssh_ops)
                    throw runtime_error("Invalid scheduler pointer");
            }
            int create_Job(const string& job_name, const string& job_user, const string& job_type, const string& job_folder);
            int create_Task_To_Job(const string& job_name, const string& task_user, const string& task_id, const string& task_submit_path, const string& task_ssh_file);
            int remove_Task(const string& job_name, const string& task_id) const { return db.remove_Task(job_name, task_id); }
            int submit_Task(const string& job_name, const string& UUID);
            int re_submit_Task(const string& job_name, const string& UUID);
            int submit_Job(const string& job_name, const string& log_file, const string& VASPMATE_path);
            int re_submit_Job(const string& job_name);
            int update_Job(Job job);
            Job get_Job(const string& job_name) const { return db.get_Job(job_name); }
            vector<Task> get_Tasks_Status(const string& job_name, Status status);
            string get_Submit_Script_Path(const string& task_id) const { return sched_remote->get_Submit_Script_Path(task_id, ssh_ops); }
            string delete_Task(const string& task_id) const { return sched_remote->delete_Task(task_id, ssh_ops); }
            string delete_Job(const string& job_id) const { return sched_local->delete_Task(job_id); }
            vector<Task> get_Tasks_By_Job(const string& job_name) const { return db.get_Tasks_By_Job(job_name); }
            Task get_Task_By_id(const string& job_name, const string& task_id) const { return db.get_Task_By_id(job_name, task_id); }
            string get_VASPMATE_() const { return this->VASPMATE_; }
            shared_ptr<VASPMATE_SSH::SSH_operator> get_ssh_ops() const { return ssh_ops; }
            int write_task(vector<Task> tasks);
            int update_Task_Status(Task& Task);
            int update_Task_Convergence(Task& Task);
            int write_job(string& job_name);
            int write_sdui(string& db_file, string& job_name);
        private:
            Database& db;
            unique_ptr<Scheduler> sched_local;
            unique_ptr<Scheduler_ssh> sched_remote;
            shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops;
            string VASPMATE_;
    };
};

#endif