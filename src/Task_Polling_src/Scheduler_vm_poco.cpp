#if defined(_WIN32) || defined(_WIN64)
    #define popen  _popen
    #define pclose _pclose
#endif

#include "../../include/Task_Polling_include/Scheduler.h"
#include "../../include/poco_include/poco_main.h"
#include "../../include/poco_include/MyServerApp.h"

string POLLING::Scheduler_vm_poco::submit_Task(const string& task_submit_path) 
{
    string base_path = extract_directory_path(task_submit_path);
    string file_name = task_submit_path;
    size_t last_slash = task_submit_path.find_last_of("/\\");
    if (last_slash != string::npos)
        file_name = task_submit_path.substr(last_slash + 1);
    string cmd;
#if defined(__CYGWIN__)
    cmd = "cd '" + base_path + "'; & '" + VASPMATE_path + "' --poco -script '" + file_name + "'";
#else
    cmd = "cd '" + base_path + "' && '" + VASPMATE_path + "' --poco -script '" + file_name + "'";
#endif
    string raw_output = execute_command_pipe(cmd);
    while (!raw_output.empty() && (raw_output.back() == '\n' || raw_output.back() == '\r'))
        raw_output.pop_back();
    if (raw_output.empty())
        return "-ERR_EMPTY_ID";
    for (char c : raw_output)
    {
        if (!isdigit(c))
            return "-ERR_INVALID_ID";
    }
    return raw_output;
}

string POLLING::Scheduler_vm_poco::delete_Task(const string& task_id)
{
    if (task_id.empty())
        return "-ERR_EMPTY_ID";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "-ERR_INVALID_ID_FORMAT";
    string base_path = extract_directory_path(job_path);
    string cmd;
#if defined(__CYGWIN__)
    cmd = "cd '" + base_path + "'; & '" + VASPMATE_path + "' --poco -stop " + task_id;
#else
    cmd = "cd '" + base_path + "' && '" + VASPMATE_path + "' --poco -stop " + task_id;
#endif
    string output = execute_command_pipe(cmd);
    while (!output.empty() && (output.back() == '\n' || output.back() == '\r'))
        output.pop_back();
    if (output.find("Invalid PID") != string::npos)
        return "-ERR_INVALID_ID";
    else if (output.find("No such process") != string::npos)
        return "-ERR_JOB_NOT_FOUND";
    else if (output.find("Sent SIGTERM") != string::npos)
        return "SUCCESS";
    return "-ERR_STOP_FAILED: " + output;
}

string POLLING::Scheduler_vm_poco::get_Task_Status(const string& task_id) 
{
    if (task_id.empty())
        return "UNKNOWN";
    if (!all_of(task_id.begin(), task_id.end(), ::isdigit))
        return "UNKNOWN";
    string base_path = extract_directory_path(job_path);
    if (chdir(base_path.c_str()) != 0)
        return "-ERR_CHDIR_FAILED";
    string pid_file = task_id + ".pid";
    struct stat buffer;
    if (stat(pid_file.c_str(), &buffer) == 0)
        return "RUNNING";
    else
        return "COMPLETED";
}
string POLLING::Scheduler_vm_poco::get_Submit_Script_Path(const string& task_id)
{
    return "-ERR_EMPTY_ID";
}

int POLLING::Scheduler_vm_poco::generate_Script_default(const string& job_name, const string& job_submit_path, const string& job_user, const string& command)
{
    FILE* fp = fopen(job_submit_path.c_str(), "w");
    if (!fp) return false;
    size_t dot_pos = job_submit_path.find_last_of(".");
    if (dot_pos != string::npos && job_submit_path.substr(dot_pos) == ".ps1")
    {
        fprintf(fp, "# PowerShell script generated for job: %s\n", job_name.c_str());
        fprintf(fp, "\n# Main execution command\n");
        fprintf(fp, "%s\n", command.c_str());
        fprintf(fp, "\n# Exit with the exit code of the last command\n");
        fprintf(fp, "exit $LASTEXITCODE\n");
    }
    else
    {
        fprintf(fp, "#!/bin/bash\n");
        fprintf(fp, "\n# Main execution command\n");
        fprintf(fp, "%s\n", command.c_str());
        fprintf(fp, "\nexit 0\n");
    }
    fclose(fp);
    return true;
}

int POLLING::Scheduler_vm_poco::generate_Script(const string& job_name, const string& job_submit_path, const string& log_file, const string& command)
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
    size_t dot_pos = job_submit_path.find_last_of(".");
    bool is_powershell = (dot_pos != string::npos && job_submit_path.substr(dot_pos) == ".ps1");
    char buffer[4096];
    size_t bytes_read;
    if (is_powershell)
    {
        fprintf(dst, "# PowerShell script generated for job: %s\n", job_name.c_str());
        fprintf(dst, "# Includes content from: %s\n", log_file.c_str());
    }
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), src)) > 0)
        fwrite(buffer, 1, bytes_read, dst);
    if (is_powershell)
    {
        fprintf(dst, "\n# Main execution command\n");
        fprintf(dst, "%s\n", command.c_str());
        fprintf(dst, "\n# Exit with the exit code of the last command\n");
        fprintf(dst, "exit $LASTEXITCODE\n");
    }
    else
    {
        fprintf(dst, "\n# Main execution command\n");
        fprintf(dst, "%s\n", command.c_str());
        fprintf(dst, "\nexit 0\n");
    }
    fclose(src);
    fclose(dst);
    return true;
}