#if defined(_WIN32) || defined(_WIN64)
    #define popen  _popen
    #define pclose _pclose
#endif

#include "../../include/Task_Polling_include/Scheduler.h"

string POLLING::Scheduler_slurm::submit_Task(const string& task_submit_path)
{
    string base_path = extract_directory_path(task_submit_path);
    string file_name = task_submit_path;
    size_t last_slash = task_submit_path.find_last_of("/\\");
    if (last_slash != string::npos)
        file_name = task_submit_path.substr(last_slash + 1);
    const string cmd = "cd '" + base_path + "' && sbatch '" + file_name + "' | awk '{print $4}'";
    string task_id = execute_command_pipe(cmd);
    if (!task_id.empty() && task_id.back() == '\n')
        task_id.pop_back();
    if (!task_id.empty() && task_id.back() == '\r')
        task_id.pop_back();
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    for (char c : task_id)
    {
        if (c < '0' || c > '9')
            return "-ERR_INVALID_ID";
    }
    return task_id;
}

string POLLING::Scheduler_slurm::delete_Task(const string& task_id)
{
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "scancel " + task_id + " 2>&1";
    string output = execute_command_pipe(cmd);
    if (output.find("error") != string::npos || output.find("ERROR") != string::npos)
    {
        return output.empty() ? 
            "-ERR_SCANCEL_FAILED" :
            "-ERR_SCANCEL_FAILED: " + output;
    }
    return "SUCCESS";
}

string POLLING::Scheduler_slurm::get_Task_Status(const string& task_id)
{
    if (task_id.empty()) return "SUBMITTED";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "SUBMITTED";
    const string cmd = "sacct -j " + task_id + " --parsable --noheader --format=state | head -n1 | cut -d'|' -f1";
    try {
        string status_code = execute_command_pipe(cmd);
        size_t endpos = status_code.find_last_not_of(" \t\n\r");
        if (endpos != string::npos)
        status_code.erase(endpos + 1);
        if (status_code.empty())
    return "SUBMITTED";



        if (status_code == "PD" || status_code == "PENDING") 
            return "PENDING";
        else if (status_code == "R"  || status_code == "RUNNING"     ||
                 status_code == "CF" || status_code == "CONFIGURING" ||
                 status_code == "ST" || status_code == "STARTING"    ||
                 status_code == "CG" || status_code == "COMPLETING")
            return "RUNNING";
        else if (status_code == "CD" || status_code == "COMPLETED")
            return "COMPLETED";
        else if (status_code == "fp" || status_code == "FAILED"    ||
                 status_code == "CA" || status_code == "CANCELLED" ||
                 status_code == "TO" || status_code == "TIMEOUT"   ||
                 status_code == "NF" || status_code == "NODE_FAIL" ||
                 status_code == "OOM")
            return "FAILED";
        return "UNKNOWN";
    }
    catch (const runtime_error& e) {
        return "SUBMITTED";
    }
}

string POLLING::Scheduler_slurm::get_Submit_Script_Path(const string& task_id)
{
    if (task_id.empty()) return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "scontrol show job " + task_id + " | awk -F= '/Command=/{print $2}'";
    string script_path = execute_command_pipe(cmd);
    if (script_path.empty()) 
        return "-ERR_NO_PATH_FOUND";
    size_t endpos = script_path.find_last_not_of(" \t\n\r");
    if (string::npos != endpos)
        script_path = script_path.substr(0, endpos+1);
    size_t bracket_pos = script_path.find('[');
    if (bracket_pos != string::npos)
        script_path = script_path.substr(0, bracket_pos);
    return script_path;
}

int POLLING::Scheduler_slurm::generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_user, const string& command)
{
    FILE* fp = fopen(job_submit_path.c_str(), "w");
    if (!fp)
        return false;
    fprintf(fp, "#!/bin/bash\n");
    fprintf(fp, "#SBATCH -J %s\n", job_name.c_str());
    fprintf(fp, "#SBATCH -N 1\n");
    fprintf(fp, "#SBATCH --partition=normal\n");
    fprintf(fp, "#SBATCH -t 48:00:00\n");
    fprintf(fp, "#SBATCH --exclusive\n");
    fprintf(fp, "#SBATCH --no-requeue\n");
    fprintf(fp, "#SBATCH --ntasks-per-node=8\n");
    fprintf(fp, "\n# Load required environment modules\n");
    fprintf(fp, "#module load your_required_module\n");
    fprintf(fp, "\n# Set working directory\n");
    fprintf(fp, "cd $SLURM_SUBMIT_DIR\n");
    fprintf(fp, "\n# Main execution command\n");
    fprintf(fp, "%s\n", command.c_str());
    fprintf(fp, "\nexit 0\n");
    fclose(fp);
    return true;
}

int POLLING::Scheduler_slurm::generate_Script(const string& job_name, const string& job_submit_path, const string& log_file, const string& command)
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
    {
        fwrite(buffer, 1, bytes_read, dst);
    }
    fprintf(dst, "\n# Main execution command\n");
    fprintf(dst, "%s\n", command.c_str());
    fprintf(dst, "\nexit 0\n");
    fclose(src);
    fclose(dst);
    return true;
}


//ssh

string POLLING::Scheduler_ssh_slurm::submit_Task(const string& task_submit_path, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    string base_path = extract_directory_path(task_submit_path);
    string file_name = task_submit_path;
    size_t last_slash = task_submit_path.find_last_of("/\\");
    if (last_slash != string::npos)
        file_name = task_submit_path.substr(last_slash + 1);
    const string cmd = "cd '" + base_path + "' && sbatch '" + file_name + "' | awk '{print $4}'";
    string task_id = execute_command_ssh(cmd, ssh_ops);
    if (!task_id.empty() && task_id.back() == '\n')
        task_id.pop_back();
    if (!task_id.empty() && task_id.back() == '\r')
        task_id.pop_back();
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    for (char c : task_id)
    {
        if (c < '0' || c > '9')
            return "-ERR_INVALID_ID";
    }
    return task_id;
}

string POLLING::Scheduler_ssh_slurm::delete_Task(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "scancel " + task_id + " 2>&1";
    string output = execute_command_ssh(cmd, ssh_ops);
    if (output.find("error") != string::npos || output.find("ERROR") != string::npos)
    {
        return output.empty() ? 
            "-ERR_SCANCEL_FAILED" :
            "-ERR_SCANCEL_FAILED: " + output;
    }
    return "SUCCESS";
}

string POLLING::Scheduler_ssh_slurm::get_Task_Status(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    if (task_id.empty()) return "SUBMITTED";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "SUBMITTED";
    const string cmd = "sacct -j " + task_id + " --parsable --noheader --format=state | head -n1 | cut -d'|' -f1";
    try {
        string status_code = execute_command_ssh(cmd, ssh_ops);
        size_t endpos = status_code.find_last_not_of(" \t\n\r");
        if (endpos != string::npos)
        status_code.erase(endpos + 1);
        if (status_code.empty())
    return "SUBMITTED";
        if (status_code == "PD" || status_code == "PENDING") 
            return "PENDING";
        else if (status_code == "R"  || status_code == "RUNNING"     ||
                 status_code == "CF" || status_code == "CONFIGURING" ||
                 status_code == "ST" || status_code == "STARTING"    ||
                 status_code == "CG" || status_code == "COMPLETING")
            return "RUNNING";
        else if (status_code == "CD" || status_code == "COMPLETED")
            return "COMPLETED";
        else if (status_code == "fp" || status_code == "FAILED"    ||
                 status_code == "CA" || status_code == "CANCELLED" ||
                 status_code == "TO" || status_code == "TIMEOUT"   ||
                 status_code == "NF" || status_code == "NODE_FAIL" ||
                 status_code == "OOM")
            return "FAILED";
        return "UNKNOWN";
    }
    catch (const runtime_error& e) {
        return "SUBMITTED";
    }
}

string POLLING::Scheduler_ssh_slurm::get_Submit_Script_Path(const string& task_id, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    if (task_id.empty()) return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "-ERR_INVALID_ID_FORMAT";
    const string cmd = "scontrol show job " + task_id + " | awk -F= '/Command=/{print $2}'";
    string script_path = execute_command_ssh(cmd, ssh_ops);
    if (script_path.empty()) 
        return "-ERR_NO_PATH_FOUND";
    size_t endpos = script_path.find_last_not_of(" \t\n\r");
    if (string::npos != endpos)
        script_path = script_path.substr(0, endpos+1);
    size_t bracket_pos = script_path.find('[');
    if (bracket_pos != string::npos)
        script_path = script_path.substr(0, bracket_pos);
    return script_path;
}

int POLLING::Scheduler_ssh_slurm::generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& job_user, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    FILE* fp = fopen(job_submit_path.c_str(), "w");
    if (!fp)
        return false;
    fprintf(fp, "#!/bin/bash\n");
    fprintf(fp, "#SBATCH -J %s\n", job_name.c_str());
    fprintf(fp, "#SBATCH -N 1\n");
    fprintf(fp, "#SBATCH --partition=normal\n");
    fprintf(fp, "#SBATCH -t 48:00:00\n");
    fprintf(fp, "#SBATCH --exclusive\n");
    fprintf(fp, "#SBATCH --no-requeue\n");
    fprintf(fp, "#SBATCH --ntasks-per-node=8\n");
    fprintf(fp, "\n# Load required environment modules\n");
    fprintf(fp, "#module load your_required_module\n");
    fprintf(fp, "\n# Set working directory\n");
    fprintf(fp, "cd $SLURM_SUBMIT_DIR\n");
    fprintf(fp, "\n# Main execution command\n");
    fprintf(fp, "%s\n", command.c_str());
    fprintf(fp, "\nexit 0\n");
    fclose(fp);
    ssh_ops->upload_file(job_submit_path, job_remote_path);
    return true;
}

int POLLING::Scheduler_ssh_slurm::generate_Script(const string& job_name, const string& job_submit_path, const string& job_remote_path, const string& log_file, const string& command, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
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
    {
        fwrite(buffer, 1, bytes_read, dst);
    }
    fprintf(dst, "\n# Main execution command\n");
    fprintf(dst, "%s\n", command.c_str());
    fprintf(dst, "\nexit 0\n");
    fclose(src);
    fclose(dst);
    ssh_ops->upload_file(job_submit_path, job_remote_path);
    return true;
}