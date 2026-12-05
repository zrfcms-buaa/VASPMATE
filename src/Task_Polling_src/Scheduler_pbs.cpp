#if defined(_WIN32) || defined(_WIN64)
    #define popen  _popen
    #define pclose _pclose
#endif

#include "../../include/Task_Polling_include/Scheduler.h"

namespace
{
bool pbs_parse_exit_status(const string& output, int& exit_code)
{
    const string keys[] = {"exit_status", "Exit_status"};

    for (const auto& key : keys)
    {
        size_t pos = output.find(key);
        if (pos == string::npos)
            continue;

        size_t eq = output.find('=', pos);
        if (eq == string::npos)
            continue;

        size_t begin = eq + 1;
        while (begin < output.size() &&
               isspace(static_cast<unsigned char>(output[begin])))
            ++begin;

        size_t end = begin;

        if (end < output.size() &&
            (output[end] == '+' || output[end] == '-'))
            ++end;

        size_t digit_begin = end;

        while (end < output.size() &&
               isdigit(static_cast<unsigned char>(output[end])))
            ++end;

        if (end == digit_begin)
            continue;

        try
        {
            exit_code = stoi(output.substr(begin, end - begin));
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    return false;
}
}

string POLLING::Scheduler_pbs::submit_Task(const string& task_submit_path)
{
    string base_path = extract_directory_path(task_submit_path);
    string file_name = task_submit_path;
    size_t last_slash = task_submit_path.find_last_of("/\\");
    if (last_slash != string::npos)
        file_name = task_submit_path.substr(last_slash + 1);
    const string cmd = "cd '" + base_path + "' && qsub '" + file_name + "'";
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

string POLLING::Scheduler_pbs::delete_Task(const string& task_id)
{
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), [](char c) { return isdigit(c) || c == '.'; }))
        return "-ERR_INVALID_ID_FORMAT";
    
    const string cmd = "qdel " + task_id + " 2>&1";
    string output = execute_command_pipe(cmd);
    if (!output.empty() && output.back() == '\n')
        output.pop_back();
    if (!output.empty() && output.back() == '\r')
        output.pop_back();
    if (output.find("qdel: Unknown Job Id") != string::npos)
        return "-ERR_JOB_NOT_FOUND";
    else if (output.find("qdel: Unauthorized Request") != string::npos)
        return "-ERR_PERMISSION_DENIED";
    else if (!output.empty())
        return "-ERR_QDEL_FAILED: " + output;
    return "SUCCESS";
}

string POLLING::Scheduler_pbs::get_Task_Status(const string& task_id) 
{
    if (task_id.empty()) return "SUBMITTED";
    if (!all_of(task_id.begin(), task_id.end(), [](char c) { return isdigit(c) || c == '.'; }))
        return "SUBMITTED";
    const string cmd = "qstat -f " + task_id + " 2>&1";
    try {
        string output = execute_command_pipe(cmd);
        if (output.find("Unknown Job Id") != string::npos)
            return "COMPLETED";
        string status;
        size_t pos = output.find("job_state = ");
        if (pos != string::npos) 
        {
            pos += 12;
            if (pos < output.length())
                status = string(1, output[pos]);
        }
        if (status == "Q" || status == "H")
            return "PENDING";
        else if (status == "R" || status == "E")
            return "RUNNING";
        //else if (status == "C")
        //    return "COMPLETED";
        else if (status == "C")
        {
            int exit_code = 0;

            if (pbs_parse_exit_status(output, exit_code) && exit_code != 0)
                return "FAILED";

            return "COMPLETED";
        }
        else if (status == "S" || status == "W")
            return "UNKNOWN";
        return "UNKNOWN";
    }
    catch (const runtime_error& e) {
        return "SUBMITTED";
    }
}

string POLLING::Scheduler_pbs::get_Submit_Script_Path(const string& task_id)
{
    if (task_id.empty()) 
        return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), [](char c) { 
        return isdigit(c) || c == '.' || isalpha(c) || c == '-'; 
    }))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "qstat -f -1 " + task_id + " 2>&1 | "
                       "awk -v RS='' '{"
                       "    workdir = \"\"; script = \"\"; "
                       "    if (match($0, /PBS_O_WORKDIR=[^ \\t\\n,]*\\/[^ \\t\\n,]*/)) "
                       "        workdir = substr($0, RSTART+14, RLENGTH-14); "
                       "    if (match($0, /submit_args[ \\t]*=[ \\t]*[^ \\t\\n]+/)) "
                       "        script = substr($0, RSTART+13, RLENGTH-13); "
                       "    gsub(/^[ \\t]+|[ \\t]+$/, \"\", script); "
                       "    if (workdir != \"\" && script != \"\") "
                       "        print workdir \"/\" script; "
                       "}'";
    try {
        string script_path = execute_command_pipe(cmd);
        size_t endpos = script_path.find_last_not_of(" \t\n\r");
        if (endpos != string::npos)
            script_path = script_path.substr(0, endpos + 1);
        else
            script_path.clear();
        
        return script_path.empty() ? "-ERR_NO_PATH_FOUND" : script_path;
    }
    catch (const runtime_error& e) {
        return "-ERR_SYSTEM: " + string(e.what());
    }
}

int POLLING::Scheduler_pbs::generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_user, const string& command)
{
    FILE* fp = fopen(job_submit_path.c_str(), "w");
    if (!fp) return false;
    fprintf(fp, "#!/bin/bash\n");
    fprintf(fp, "#PBS -N %s\n", job_name.c_str());
    fprintf(fp, "#PBS -l nodes=1:ppn=8\n");
    fprintf(fp, "#PBS -l walltime=48:00:00\n");
    fprintf(fp, "#PBS -q normal\n");
    fprintf(fp, "#PBS -r n\n");
    fprintf(fp, "\n# Load required environment modules\n");
    fprintf(fp, "#module load your_required_module\n");
    fprintf(fp, "\n# Set working directory\n");
    fprintf(fp, "cd $PBS_O_WORKDIR\n");
    fprintf(fp, "\n# Main execution command\n");
    fprintf(fp, "%s\n", command.c_str());
    fprintf(fp, "\nexit 0\n");
    fclose(fp);
    return true;
}

int POLLING::Scheduler_pbs::generate_Script(const string& job_name, const string& job_submit_path, const string& log_file, const string& command)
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

string POLLING::Scheduler_ssh_pbs::submit_Task(const string& task_submit_path, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) 
{
    string base_path = extract_directory_path(task_submit_path);
    string file_name = task_submit_path;
    size_t last_slash = task_submit_path.find_last_of("/\\");
    if (last_slash != string::npos)
        file_name = task_submit_path.substr(last_slash + 1);
    const string cmd = "cd '" + base_path + "' && qsub '" + file_name + "'";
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

string POLLING::Scheduler_ssh_pbs::delete_Task(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), [](char c) { return isdigit(c) || c == '.'; }))
        return "-ERR_INVALID_ID_FORMAT";
    
    const string cmd = "qdel " + task_id + " 2>&1";
    string output = execute_command_ssh(cmd, ssh_ops);
    if (!output.empty() && output.back() == '\n')
        output.pop_back();
    if (!output.empty() && output.back() == '\r')
        output.pop_back();
    if (output.find("qdel: Unknown Job Id") != string::npos)
        return "-ERR_JOB_NOT_FOUND";
    else if (output.find("qdel: Unauthorized Request") != string::npos)
        return "-ERR_PERMISSION_DENIED";
    else if (!output.empty())
        return "-ERR_QDEL_FAILED: " + output;
    return "SUCCESS";
}

string POLLING::Scheduler_ssh_pbs::get_Task_Status(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops) 
{
    if (task_id.empty()) return "SUBMITTED";
    if (!all_of(task_id.begin(), task_id.end(), [](char c) { return isdigit(c) || c == '.'; }))
        return "SUBMITTED";
    const string cmd = "qstat -f " + task_id + " 2>&1";
    try {
        string output = execute_command_ssh(cmd, ssh_ops);
        if (output.find("Unknown Job Id") != string::npos)
            return "COMPLETED";
        string status;
        size_t pos = output.find("job_state = ");
        if (pos != string::npos) 
        {
            pos += 12;
            if (pos < output.length())
                status = string(1, output[pos]);
        }
        if (status == "Q" || status == "H")
            return "PENDING";
        else if (status == "R" || status == "E")
            return "RUNNING";
        //else if (status == "C")
        //    return "COMPLETED";
        else if (status == "C")
        {
            int exit_code = 0;

            if (pbs_parse_exit_status(output, exit_code) && exit_code != 0)
                return "FAILED";

            return "COMPLETED";
        }
        else if (status == "S" || status == "W")
            return "UNKNOWN";
        return "UNKNOWN";
    }
    catch (const runtime_error& e) {
        return "SUBMITTED";
    }
}

string POLLING::Scheduler_ssh_pbs::get_Submit_Script_Path(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    if (task_id.empty()) 
        return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), [](char c) { 
        return isdigit(c) || c == '.' || isalpha(c) || c == '-'; 
    }))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "qstat -f " + task_id + " 2>&1 | "
                       "awk -v RS='' '{"
                       "    workdir = \"\"; script = \"\"; "
                       "    if (match($0, /PBS_O_WORKDIR=[^ \\t\\n,]*\\/[^ \\t\\n,]*/)) "
                       "        workdir = substr($0, RSTART+14, RLENGTH-14); "
                       "    if (match($0, /submit_args[ \\t]*=[ \\t]*[^ \\t\\n]+/)) "
                       "        script = substr($0, RSTART+13, RLENGTH-13); "
                       "    gsub(/^[ \\t]+|[ \\t]+$/, \"\", script); "
                       "    if (workdir != \"\" && script != \"\") "
                       "        print workdir \"/\" script; "
                       "}'";
    try {
        string script_path = execute_command_ssh(cmd, ssh_ops);
        size_t endpos = script_path.find_last_not_of(" \t\n\r");
        if (endpos != string::npos)
            script_path = script_path.substr(0, endpos + 1);
        else
            script_path.clear();
        
        return script_path.empty() ? "-ERR_NO_PATH_FOUND" : script_path;
    }
    catch (const runtime_error& e) {
        return "-ERR_SYSTEM: " + string(e.what());
    }
}

int POLLING::Scheduler_ssh_pbs::generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& job_user, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    FILE* fp = fopen(job_submit_path.c_str(), "w");
    if (!fp) return false;
    fprintf(fp, "#!/bin/bash\n");
    fprintf(fp, "#PBS -N %s\n", job_name.c_str());
    fprintf(fp, "#PBS -l nodes=1:ppn=8\n");
    fprintf(fp, "#PBS -l walltime=48:00:00\n");
    fprintf(fp, "#PBS -q normal\n");
    fprintf(fp, "#PBS -r n\n");
    fprintf(fp, "\n# Load required environment modules\n");
    fprintf(fp, "#module load your_required_module\n");
    fprintf(fp, "\n# Set working directory\n");
    fprintf(fp, "cd $PBS_O_WORKDIR\n");
    fprintf(fp, "\n# Main execution command\n");
    fprintf(fp, "%s\n", command.c_str());
    fprintf(fp, "\nexit 0\n");
    fclose(fp);
    ssh_ops->upload_file(job_submit_path, job_remote_path);
    return true;
}

int POLLING::Scheduler_ssh_pbs::generate_Script(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& log_file, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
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