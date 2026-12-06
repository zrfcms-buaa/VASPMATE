#pragma once
#ifndef _Task_Polling_Scheduler_
#define _Task_Polling_Scheduler_
#define _POSIX_C_SOURCE 2
#include <string>
#include <vector>
#include <memory>
#include <system_error>
#include <stdexcept>
#include <cstring>
#include <cerrno>
#include <cstdio>
#include <iostream>
#include "../../include/ssh_include/operator.h"
#include "POLLING_tool.h"
#ifdef __CYGWIN__
#include <windows.h>
#include <tlhelp32.h>
#endif
#include <Poco/Process.h>
#include <Poco/Pipe.h>
#include <Poco/PipeStream.h>
#include <Poco/StreamCopier.h>

using namespace std;
namespace POLLING
{
    class Scheduler
    {
        public:
            virtual ~Scheduler() = default;
            
            virtual string submit_Task(const string& script_path) = 0;
            virtual string delete_Task(const string& task_id) = 0;
            virtual string get_Task_Status(const string& task_id) = 0;
            virtual string get_Submit_Script_Path(const string& task_id) = 0;
            virtual int generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_user, const string& command) = 0;
            virtual int generate_Script(const string& job_name, const string& job_submit_path, const string& log_file, const string& command) = 0;
    };

    class Scheduler_slurm : public Scheduler
    {
        public:
            string submit_Task(const string& task_submit_path) override;
            string delete_Task(const string& task_id) override;
            string get_Task_Status(const string& task_id) override;
            string get_Submit_Script_Path(const string& task_id) override;
            int generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_user, const string& command) override;
            int generate_Script(const string& job_name, const string& job_submit_path, const string& log_file, const string& command) override;
    };

    class Scheduler_pbs : public Scheduler 
    {
        public:
            string submit_Task(const string& task_submit_path) override;
            string delete_Task(const string& task_id) override;
            string get_Task_Status(const string& task_id) override;
            string get_Submit_Script_Path(const string& task_id) override;
            int generate_Script_default(const string& job_name, const string& job_folder, const string& job_user, const string& command) override;
            int generate_Script(const string& job_name, const string& job_folder, const string& log_file, const string& command) override;
    };

    class Scheduler_lsf : public Scheduler 
    {
        public:
            string submit_Task(const string& task_submit_path) override;
            string delete_Task(const string& task_id) override;
            string get_Task_Status(const string& task_id) override;
            string get_Submit_Script_Path(const string& task_id) override;
            int generate_Script_default(const string& job_name, const string& job_folder, const string& job_user, const string& command) override;
            int generate_Script(const string& job_name, const string& job_folder, const string& log_file, const string& command) override;
    };

    class Scheduler_vm_poco : public Scheduler 
    {
        public:
            explicit Scheduler_vm_poco(const string& job_path, string VASPMATE_path) 
                : job_path(job_path), VASPMATE_path(VASPMATE_path) {}
            string submit_Task(const string& task_submit_path) override;
            string delete_Task(const string& task_id) override;
            string get_Task_Status(const string& task_id) override;
            string get_Submit_Script_Path(const string& task_id) override;
            int generate_Script_default(const string& job_name, const string& job_folder, const string& job_user, const string& command) override;
            int generate_Script(const string& job_name, const string& job_folder, const string& log_file, const string& command) override;
        private:
            string job_path;
            string VASPMATE_path;
    };

    inline unique_ptr<Scheduler> create_scheduler(const string& scheduler_type, const string& job_path = "", const string& VASPMATE_path = "VASPMATE") 
    {
        if (scheduler_type == "slurm")
            return unique_ptr<Scheduler>(new Scheduler_slurm());
        else if (scheduler_type == "pbs" || scheduler_type == "torque" || scheduler_type == "qpbs")
            return unique_ptr<Scheduler>(new Scheduler_pbs());
        else if (scheduler_type == "lsf")
            return unique_ptr<Scheduler>(new Scheduler_lsf());
        else if (scheduler_type == "Unknown")
            return unique_ptr<Scheduler>(new Scheduler_vm_poco(job_path, VASPMATE_path));
        else
            throw invalid_argument(scheduler_type);
    }

    class Scheduler_ssh
    {
        public:
            virtual ~Scheduler_ssh() = default;
            
            virtual string submit_Task(const string& script_path, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) = 0;
            virtual string delete_Task(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) = 0;
            virtual string get_Task_Status(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) = 0;
            virtual string get_Submit_Script_Path(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) = 0;
            virtual int generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& job_user, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) = 0;
            virtual int generate_Script(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& log_file, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) = 0;
    };

    class Scheduler_ssh_slurm : public Scheduler_ssh
    {
        public:
            Scheduler_ssh_slurm() = default;

            string submit_Task(const string& task_submit_path, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            string delete_Task(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            string get_Task_Status(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            string get_Submit_Script_Path(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            int generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& job_user, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            int generate_Script(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& log_file, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
    };

    class Scheduler_ssh_pbs : public Scheduler_ssh
    {
        public:
            Scheduler_ssh_pbs() = default;

            string submit_Task(const string& task_submit_path, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            string delete_Task(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            string get_Task_Status(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            string get_Submit_Script_Path(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            int generate_Script_default(const string& job_name, const string& job_folder, const string& job_remote_path, const string& job_user, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            int generate_Script(const string& job_name, const string& job_folder, const string& job_remote_path, const string& log_file, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
    };

    class Scheduler_ssh_lsf : public Scheduler_ssh
    {
        public:
            Scheduler_ssh_lsf() = default;

            string submit_Task(const string& task_submit_path, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            string delete_Task(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            string get_Task_Status(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            string get_Submit_Script_Path(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            int generate_Script_default(const string& job_name, const string& job_folder, const string& job_remote_path, const string& job_user, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
            int generate_Script(const string& job_name, const string& job_folder, const string& job_remote_path, const string& log_file, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) override;
    };

    inline string execute_command_pipe(const string& cmd)
    {
#if defined(__CYGWIN__)
    Poco::Pipe outPipe;
    Poco::Pipe errPipe;
    std::vector<std::string> args = {"-NoProfile", "-Command", cmd};
    Poco::ProcessHandle ph = Poco::Process::launch(
        "powershell.exe",
        args,
        nullptr,    // stdin
        &outPipe,   // stdout
        &errPipe    // stderr
    );
    Poco::PipeInputStream istr(outPipe);
    std::string output_id;
    std::getline(istr, output_id); 
    if (!output_id.empty() && output_id.back() == '\r') output_id.pop_back();
    return output_id; 
#elif defined(__unix__) || defined(__APPLE__)
        auto pipe_deleter = [](FILE* fp) { if (fp) pclose(fp); };
        unique_ptr<FILE, decltype(pipe_deleter)> pipe(popen(cmd.c_str(), "r"), pipe_deleter);
        if (!pipe)
        {
            return "-ERR_POPEN_FAILED: " + string(strerror(errno));
        }
        char buffer[256];
        string output;
        while (fgets(buffer, sizeof(buffer), pipe.get()))
        {
            output += buffer;
        }
        if (!output.empty() && output.back() == '\n') output.pop_back();
        if (!output.empty() && output.back() == '\r') output.pop_back();
        return output;
#else
        return "-ERR_FUNCTION_DISABLED_FOR_WINDOWS";
#endif
    }
    
    inline string execute_command_ssh(const string& cmd, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
    {
        if (!ssh_ops)
            return "-ERR_SSH_NOT_INITIALIZED";
        try {
            return ssh_ops->execute_command(cmd, false);
        } catch (const exception& e) {
            return "-ERR_SSH_EXECUTION_FAILED: " + string(e.what());
        }
    }

    inline unique_ptr<Scheduler_ssh> create_scheduler_ssh(const string& scheduler_type) 
    {
        if (scheduler_type == "slurm")
            return unique_ptr<Scheduler_ssh>(new Scheduler_ssh_slurm());
        else if (scheduler_type == "pbs" || scheduler_type == "torque" || scheduler_type == "qpbs")
            return unique_ptr<Scheduler_ssh>(new Scheduler_ssh_pbs());
        else if (scheduler_type == "lsf")
            return unique_ptr<Scheduler_ssh>(new Scheduler_ssh_lsf());
        else
            throw invalid_argument(scheduler_type);
    }
};


#endif