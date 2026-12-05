#if defined(_WIN32) || defined(_WIN64)
    #define popen  _popen
    #define pclose _pclose
#endif

#include "../../include/Task_Polling_include/Scheduler.h"

#include <cctype>
using namespace std;

string POLLING::Scheduler_lsf::submit_Task(const string& task_submit_path) 
{
    string base_path = extract_directory_path(task_submit_path);
    const string cmd = "cd '" + base_path + "' && bsub < '" + task_submit_path + "'";
    string raw_output = execute_command_pipe(cmd);
    if (!raw_output.empty() && raw_output.back() == '\n')
        raw_output.pop_back();
    if (!raw_output.empty() && raw_output.back() == '\r')
        raw_output.pop_back();
    string task_id;
    for (char c : raw_output) 
    {
        if (isdigit(c)) 
            task_id += c;
        else if (!task_id.empty()) 
            break;
    }
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    
    return task_id;
}

string POLLING::Scheduler_lsf::delete_Task(const string& task_id)
{
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "bkill " + task_id + " 2>&1";
    string output = execute_command_pipe(cmd);
    if (!output.empty() && output.back() == '\n')
        output.pop_back();
    if (!output.empty() && output.back() == '\r')
        output.pop_back();
    if (output.find("Job not found") != string::npos)
        return "-ERR_JOB_NOT_FOUND";
    else if (output.find("Permission denied") != string::npos)
        return "-ERR_PERMISSION_DENIED";
    else if (!output.empty())
        return "-ERR_BKILL_FAILED: " + output;
    return "SUCCESS";
}

string POLLING::Scheduler_lsf::get_Task_Status(const string& task_id) 
{
    if (task_id.empty()) return "SUBMITTED";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "SUBMITTED";
    const string cmd = "bjobs -noheader -o 'STAT' " + task_id + " 2>&1";
    try {
        string status = execute_command_pipe(cmd);
        
        if (!status.empty() && status.back() == '\n')
            status.pop_back();
        if (!status.empty() && status.back() == '\r')
            status.pop_back();
        
        if (status == "PEND" || status == "PSUSP")
            return "PENDING";
        else if (status == "RUN" || status == "USUSP" || status == "SSUSP")
            return "RUNNING";
        else if (status == "DONE")
            return "COMPLETED";
        else if (status == "EXIT" || status == "ZOMBI" || status == "UNKWN" || 
                 status == "POST_DONE" || status == "POST_ERR")
            return "FAILED";
        
        return "UNKNOWN";
    }
    catch (const runtime_error& e) {
        return "SUBMITTED";
    }
}

string POLLING::Scheduler_lsf::get_Submit_Script_Path(const string& task_id)
{
    if (task_id.empty()) return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), [](char c) { 
        return isdigit(c) || c == '[' || c == ']' || c == '.'; 
    }))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "bjobs -l " + task_id + " 2>&1 | awk -F'Job File: ' '/Job File/{print $2}'";
    try {
        string script_path = execute_command_pipe(cmd);
        size_t endpos = script_path.find_last_not_of(" \t\n\r");
        if (endpos != string::npos)
            script_path = script_path.substr(0, endpos + 1);
        else
            script_path.clear();
        size_t newline_pos = script_path.find("\\n");
        if (newline_pos != string::npos)
            script_path = script_path.substr(0, newline_pos);
        
        return script_path.empty() ? "-ERR_NO_PATH_FOUND" : script_path;
    }
    catch (const runtime_error& e) {
        return "-ERR_SYSTEM: " + string(e.what());
    }
}

int POLLING::Scheduler_lsf::generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_user, const string& command)
{
    FILE* fp = fopen(job_submit_path.c_str(), "w");
    if (!fp) return false; 
    fprintf(fp, "#!/bin/bash\n");
    fprintf(fp, "# @ job_name = %s\n", job_name.c_str());
    fprintf(fp, "# @ node = 1\n");
    fprintf(fp, "# @ total_tasks = 8\n");
    fprintf(fp, "# @ wall_clock_limit = 48:00:00\n");
    fprintf(fp, "# @ queue\n");
    fprintf(fp, "# @ exclusive\n");
    fprintf(fp, "\n# Load required environment modules\n");
    fprintf(fp, "#module load your_required_module\n");
    fprintf(fp, "\n# Set working directory\n");
    fprintf(fp, "cd $RLF_WORKDIR\n");
    fprintf(fp, "# @ notification = never\n");
    fprintf(fp, "\n# Main execution command\n");
    fprintf(fp, "%s\n", command.c_str());
    fprintf(fp, "\nexit 0\n");
    fclose(fp);
    return true;
}

int POLLING::Scheduler_lsf::generate_Script(const string& job_name, const string& job_submit_path, const string& log_file, const string& command)
{
    FILE* src = fopen(log_file.c_str(), "r");
    if (!src)
    {
        fprintf(stderr, "Error: Could not open source file %s\n", log_file.c_str());
        return false;
    }
    FILE* dst = fopen(job_submit_path.c_str(), "w");
    if (!dst)
    {
        fprintf(stderr, "Error: Could not create destination file %s\n", job_submit_path.c_str());
        fclose(src);
        return false;
    }
    char buffer[4096];
    size_t bytes_read;
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), src)) > 0)
            fwrite(buffer, 1, bytes_read, dst);
    fprintf(dst, "\n# Main execution command\n");
    fprintf(dst, "%s\n", command.c_str());
    fprintf(dst, "\nexit 0\n");
    fclose(src);
    fclose(dst);
    return true;
}

//ssh

string POLLING::Scheduler_ssh_lsf::submit_Task(const string& task_submit_path, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) 
{
    string base_path = extract_directory_path(task_submit_path);
    const string cmd = "cd '" + base_path + "' && bsub < '" + task_submit_path + "'";
    string raw_output = execute_command_ssh(cmd, ssh_ops);
    if (!raw_output.empty() && raw_output.back() == '\n')
        raw_output.pop_back();
    if (!raw_output.empty() && raw_output.back() == '\r')
        raw_output.pop_back();
    string task_id;
    for (char c : raw_output) 
    {
        if (isdigit(c)) 
            task_id += c;
        else if (!task_id.empty()) 
            break;
    }
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    
    return task_id;
}

string POLLING::Scheduler_ssh_lsf::delete_Task(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "bkill " + task_id + " 2>&1";
    string output = execute_command_ssh(cmd, ssh_ops);
    if (!output.empty() && output.back() == '\n')
        output.pop_back();
    if (!output.empty() && output.back() == '\r')
        output.pop_back();
    if (output.find("Job not found") != string::npos)
        return "-ERR_JOB_NOT_FOUND";
    else if (output.find("Permission denied") != string::npos)
        return "-ERR_PERMISSION_DENIED";
    else if (!output.empty())
        return "-ERR_BKILL_FAILED: " + output;
    return "SUCCESS";
}

string POLLING::Scheduler_ssh_lsf::get_Task_Status(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) 
{
    if (task_id.empty()) return "SUBMITTED";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "SUBMITTED";
    const string cmd = "bjobs -noheader -o 'STAT' " + task_id + " 2>&1";
    try {
        string status = execute_command_ssh(cmd, ssh_ops);
        
        if (!status.empty() && status.back() == '\n')
            status.pop_back();
        if (!status.empty() && status.back() == '\r')
            status.pop_back();
        
        if (status == "PEND" || status == "PSUSP")
            return "PENDING";
        else if (status == "RUN" || status == "USUSP" || status == "SSUSP")
            return "RUNNING";
        else if (status == "DONE")
            return "COMPLETED";
        else if (status == "EXIT" || status == "ZOMBI" || status == "UNKWN" || 
                 status == "POST_DONE" || status == "POST_ERR")
            return "FAILED";
        
        return "UNKNOWN";
    }
    catch (const runtime_error& e) {
        return "SUBMITTED";
    }
}

string POLLING::Scheduler_ssh_lsf::get_Submit_Script_Path(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    if (task_id.empty()) return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), [](char c) { 
        return isdigit(c) || c == '[' || c == ']' || c == '.'; 
    }))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "bjobs -l " + task_id + " 2>&1 | awk -F'Job File: ' '/Job File/{print $2}'";
    try {
        string script_path = execute_command_ssh(cmd, ssh_ops);
        size_t endpos = script_path.find_last_not_of(" \t\n\r");
        if (endpos != string::npos)
            script_path = script_path.substr(0, endpos + 1);
        else
            script_path.clear();
        size_t newline_pos = script_path.find("\\n");
        if (newline_pos != string::npos)
            script_path = script_path.substr(0, newline_pos);
        
        return script_path.empty() ? "-ERR_NO_PATH_FOUND" : script_path;
    }
    catch (const runtime_error& e) {
        return "-ERR_SYSTEM: " + string(e.what());
    }
}

int POLLING::Scheduler_ssh_lsf::generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& job_user, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    FILE* fp = fopen(job_submit_path.c_str(), "w");
    if (!fp) return false; 
    fprintf(fp, "#!/bin/bash\n");
    fprintf(fp, "# @ job_name = %s\n", job_name.c_str());
    fprintf(fp, "# @ node = 1\n");
    fprintf(fp, "# @ total_tasks = 8\n");
    fprintf(fp, "# @ wall_clock_limit = 48:00:00\n");
    fprintf(fp, "# @ queue\n");
    fprintf(fp, "# @ exclusive\n");
    fprintf(fp, "\n# Load required environment modules\n");
    fprintf(fp, "#module load your_required_module\n");
    fprintf(fp, "\n# Set working directory\n");
    fprintf(fp, "cd $RLF_WORKDIR\n");
    fprintf(fp, "# @ notification = never\n");
    fprintf(fp, "\n# Main execution command\n");
    fprintf(fp, "%s\n", command.c_str());
    fprintf(fp, "\nexit 0\n");
    fclose(fp);
    ssh_ops->upload_file(job_submit_path, job_remote_path);
    return true;
}

int POLLING::Scheduler_ssh_lsf::generate_Script(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& log_file, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    FILE* src = fopen(log_file.c_str(), "r");
    if (!src)
    {
        fprintf(stderr, "Error: Could not open source file %s\n", log_file.c_str());
        return false;
    }
    FILE* dst = fopen(job_submit_path.c_str(), "w");
    if (!dst)
    {
        fprintf(stderr, "Error: Could not create destination file %s\n", job_submit_path.c_str());
        fclose(src);
        return false;
    }
    char buffer[4096];
    size_t bytes_read;
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), src)) > 0)
            fwrite(buffer, 1, bytes_read, dst);
    fprintf(dst, "\n# Main execution command\n");
    fprintf(dst, "%s\n", command.c_str());
    fprintf(dst, "\nexit 0\n");
    fclose(src);
    fclose(dst);
    ssh_ops->upload_file(job_submit_path, job_remote_path);
    return true;
}