#pragma once
#ifndef _Task_Polling_Task_
#define _Task_Polling_Task_

#include <string>
#include <ctime>
#include <vector>
using namespace std;

namespace POLLING
{
    enum class Status 
    {
        PENDING,
        SUBMITTED,
        RUNNING,
        COMPLETED,
        FAILED,
        CANCEL,
        STOP
    };

    inline string Status_To_String(Status status)
    {
        switch(status) 
        {
            case Status::PENDING:   return "PENDING";
            case Status::SUBMITTED: return "SUBMITTED";
            case Status::RUNNING:   return "RUNNING";
            case Status::COMPLETED: return "COMPLETED";
            case Status::FAILED:    return "FAILED";
            case Status::CANCEL:    return "CANCEL";
            default:                return "STOP";
        }
    }

    inline Status String_To_Status(const string& status)
    {
        if (status == "PENDING")        return Status::PENDING;
        else if (status == "SUBMITTED") return Status::SUBMITTED;
        else if (status == "RUNNING")   return Status::RUNNING;
        else if (status == "COMPLETED") return Status::COMPLETED;
        else if (status == "FAILED")    return Status::FAILED;
        else if (status == "CANCEL")    return Status::CANCEL;
        else                            return Status::STOP;
    }

    enum class Convergence 
    {
        Energy_Convergence,
        Energy_UnConvergence,
        Force_Convergence,
        Force_UnConvergence,
        UnChecked,
        None
    };

    inline string Convergence_To_String(Convergence status)
    {
        switch(status) 
        {
            case Convergence::Energy_Convergence:     return "Energy_Convergence";
            case Convergence::Energy_UnConvergence:   return "Energy_UnConvergence";
            case Convergence::Force_Convergence:      return "Force_Convergence";
            case Convergence::Force_UnConvergence:    return "Force_UnConvergence";
            case Convergence::UnChecked:              return "UnChecked";
            default:                                  return "None";
        }
    }

    inline Convergence String_To_Convergence(const string& status)
    {
        if (status == "Energy_Convergence")           return Convergence::Energy_Convergence;
        else if (status == "Energy_UnConvergence")    return Convergence::Energy_UnConvergence;
        else if (status == "Force_Convergence")       return Convergence::Force_Convergence;
        else if (status == "Force_UnConvergence")     return Convergence::Force_UnConvergence;
        else if (status == "UnChecked")               return Convergence::UnChecked;
        else                                          return Convergence::None;
    }

    struct Task 
    {
        string job_name;
        string task_id;
        Status task_status;
        string task_script;
        string task_submit_path;
        string task_created_time;
        string task_updated_time;
        Convergence task_convergence;
        string task_ssh_file;
        string task_user;
        string task_UUID;
        string SDaMD_PATH;
        string SDaMD_NAME;
    };

    class TaskBuilder
    {
        private:
            Task task_;
        public:
            TaskBuilder& setJobName(const string& name)               { task_.job_name = name; return *this; }
            TaskBuilder& setTaskId(const string& id)                  { task_.task_id = id; return *this; }
            TaskBuilder& setStatus(Status status)                     { task_.task_status = status; return *this; }
            TaskBuilder& setScript(const string& script)              { task_.task_script = script; return *this; }
            TaskBuilder& setSubmitPath(const string& path)            { task_.task_submit_path = path; return *this; }
            TaskBuilder& setCreatedTime(const string& time)           { task_.task_created_time = time; return *this; }
            TaskBuilder& setUpdatedTime(const string& time)           { task_.task_updated_time = time; return *this; }
            TaskBuilder& setConvergence(Convergence conv)             { task_.task_convergence = conv; return *this; }
            TaskBuilder& setSshPath(const string& ssh)                { task_.task_ssh_file = ssh; return *this; }
            TaskBuilder& setUser(const string& user)                  { task_.task_user = user; return *this; }
            TaskBuilder& setUUID(const string& uuid)                  { task_.task_UUID = uuid; return *this; }
            TaskBuilder& setSDaMDPATH(const string& SDaMD_PATH)       { task_.SDaMD_PATH = SDaMD_PATH; return *this; }
            TaskBuilder& setSDaMDNAME(const string& SDaMD_NAME)       { task_.SDaMD_NAME = SDaMD_NAME; return *this; }

            Task build() const { return task_; }
    };

    struct Job 
    {
        string job_name;
        string job_id;
        Status job_status;
        int job_total_tasks;
        int job_completed_tasks;
        string job_created_time;
        string job_updated_time;
        string job_script;
        string job_submit_path;
        string job_user;
        string job_folder;
        string job_type;
    };

    class JobBuilder
    {
        private:
            Job job_;
        public:
            JobBuilder& setJobName(const string& name)           { job_.job_name = name; return *this; }
            JobBuilder& setJobId(const string& id)               { job_.job_id = id; return *this; }
            JobBuilder& setStatus(Status status)                 { job_.job_status = status; return *this; }
            JobBuilder& setTotalTasks(int total)                 { job_.job_total_tasks = total; return *this; }
            JobBuilder& setCompletedTasks(int completed)         { job_.job_completed_tasks = completed; return *this; }
            JobBuilder& setCreatedTime(const string& time)       { job_.job_created_time = time; return *this; }
            JobBuilder& setUpdatedTime(const string& time)       { job_.job_updated_time = time; return *this; }
            JobBuilder& setScript(const string& script)          { job_.job_script = script; return *this; }
            JobBuilder& setSubmitPath(const string& path)        { job_.job_submit_path = path; return *this; }
            JobBuilder& setUser(const string& user)              { job_.job_user = user; return *this; }
            JobBuilder& setFolder(const string& folder)          { job_.job_folder = folder; return *this; }
            JobBuilder& setType(const string& type)              { job_.job_type = type; return *this; }

            Job build() const { return job_; }
    };
}

#endif
