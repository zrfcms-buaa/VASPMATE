#include"../../include/VASPMATE_include/jobquery.h"

int _jobquery::JobQuery::operator_job_query(int argc, char* argv[])
{
    int p_sched; int p_id; int p_all;
    int check_sched = check_para(argc, argv, "-sched", 1 , &p_sched);
    int check_id = check_para(argc, argv, "-id", 1 , &p_id);
    int check_all = check_para(argc, argv, "-all", 0 , &p_all);

    if (check_all == 1 && check_id == 1)
        cerr << "Warning: -all parameter takes precedence, -id will be ignored." << endl;

    string scheduler_str = (check_sched == 1) ? string(argv[p_sched + 1]) : detect_scheduler();
    if (check_all == 1)
    {
        vector<JobInfo> jobs;
        if (scheduler_str == "slurm" || scheduler_str == "s")
            jobs = query_all_jobs("slurm");
        else if (scheduler_str == "qpbs" || scheduler_str == "q")
            jobs = query_all_jobs("qpbs");
        else if (scheduler_str == "lsf" || scheduler_str == "l")
            jobs = query_all_jobs("lsf");
        else
        {
            cerr << "Unsupported scheduler: " << scheduler_str << endl;
            return 0;
        }
        return _jobquery::JobQuery::write_all_jobs(jobs, "JOB_LIST.dat");
    }

    string id_str = (check_id == 1) ? string(argv[p_id + 1]) : detect_jobid();
    if (!validate_jobid(id_str))
    {
        cerr << "Invalid job ID: " << id_str << endl;
        return 0;
    }
    JobInfo job;
    if (scheduler_str == "slurm" || scheduler_str == "s")
        job = JobQuery::query_slurm(id_str);
    else if (scheduler_str == "qpbs" || scheduler_str == "q")
        job = JobQuery::query_qpbs(id_str);
    else if (scheduler_str == "lsf" || scheduler_str == "l")
        job = JobQuery::query_lsf(id_str); 
    else
    {
        cerr << "Unsupported scheduler: " << scheduler_str << endl;
        return 0;
    }
    return _jobquery::JobQuery::write_job_query(job, "JOB_INFO.dat");
}

bool _jobquery::JobQuery::validate_jobid(const string& id)
{
    return !id.empty() && all_of(id.begin(), id.end(), 
        [](char c) { return isalnum(c) || c == '.' || c == '_'; });
}

pair<string, int> _jobquery::JobQuery::execute_command(const vector<string>& args) 
{
#if defined(__MINGW32__) || defined(_WIN32)
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = NULL;
    HANDLE hChildStdoutRd, hChildStdoutWr;
    if (!CreatePipe(&hChildStdoutRd, &hChildStdoutWr, &sa, 0))
        throw runtime_error("Failed to create pipe: " + to_string(GetLastError()));
    if (!SetHandleInformation(hChildStdoutRd, HANDLE_FLAG_INHERIT, 0))
    {
        CloseHandle(hChildStdoutRd);
        CloseHandle(hChildStdoutWr);
        throw runtime_error("Failed to set pipe handle information: " + to_string(GetLastError()));
    }
    string cmd_line;
    for (const auto& arg : args)
    {
        if (arg.find(' ') != string::npos || arg.find('\"') != string::npos)
            cmd_line += '\"' + arg + "\" ";
        else
            cmd_line += arg + " ";
    }
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.hStdError = hChildStdoutWr;
    si.hStdOutput = hChildStdoutWr;
    si.dwFlags |= STARTF_USESTDHANDLES;
    ZeroMemory(&pi, sizeof(pi));
    char* cmd_line_ptr = new char[cmd_line.size() + 1];
    strcpy_s(cmd_line_ptr, cmd_line.size() + 1, cmd_line.c_str());
    
    BOOL success = CreateProcessA(
        NULL, 
        cmd_line_ptr,
        NULL,
        NULL, 
        TRUE,
        0,
        NULL,
        NULL,
        &si,
        &pi
    );
    delete[] cmd_line_ptr;
    CloseHandle(hChildStdoutWr);
    if (!success)
    {
        DWORD err = GetLastError();
        CloseHandle(hChildStdoutRd);
        throw runtime_error("Failed to create process: " + to_string(err));
    }
    string output;
    DWORD bytes_read;
    CHAR buffer[4096];
    while (true)
    {
        if (!ReadFile(hChildStdoutRd, buffer, sizeof(buffer), &bytes_read, NULL) || bytes_read == 0)
        {
            break;
        }
        output.append(buffer, bytes_read);
    }
    CloseHandle(hChildStdoutRd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code_win;
    GetExitCodeProcess(pi.hProcess, &exit_code_win);
    int exit_code = static_cast<int>(exit_code_win);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return {output, exit_code};

#else
    int pipefd[2]; // Create pipe for capturing output
    if (pipe(pipefd) == -1)
        throw runtime_error("Failed to create pipe: " + string(strerror(errno)));
    pid_t pid = fork();  // Create child process
    if (pid == -1) 
    {
        close(pipefd[0]);
        close(pipefd[1]);
        throw runtime_error("Failed to create child process: " + string(strerror(errno)));
    }
    if (pid == 0) // Child process
    {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        vector<char*> argv;
        for (const auto& arg : args)
            argv.push_back(const_cast<char*>(arg.c_str()));
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        string error_msg = "Command execution failed: " + string(strerror(errno));
        write(STDERR_FILENO, error_msg.c_str(), error_msg.size());
        exit(EXIT_FAILURE);
    }
    else // Parent process
    {
        close(pipefd[1]);
        string output;
        char buffer[256];
        ssize_t bytes_read;
        while ((bytes_read = read(pipefd[0], buffer, sizeof(buffer)-1)) > 0) 
        {
            buffer[bytes_read] = '\0';
            output += buffer;
        }
        close(pipefd[0]);
        int status;
        waitpid(pid, &status, 0);
        int exit_code = 0;
        if (WIFEXITED(status))
            exit_code = WEXITSTATUS(status);
        else if (WIFSIGNALED(status))
            exit_code = 128 + WTERMSIG(status);
        else
            exit_code = -1;
        return {output, exit_code};
    }
#endif
}

vector<string> _jobquery::JobQuery::split(const string& s, char delim) 
{
    vector<string> tokens;
    size_t start = 0, end;
    while ((end = s.find(delim, start)) != string::npos) 
    {
        tokens.emplace_back(s.substr(start, end - start));
        start = end + 1;
    }
    tokens.emplace_back(s.substr(start));
    return tokens;
}

string _jobquery::JobQuery::trim(const string &s)
{
    const char* whitespace = " \t\n\r";
    auto start = s.find_first_not_of(whitespace);
    if (start == string::npos) return "";
    auto end = s.find_last_not_of(whitespace);
    return s.substr(start, end - start + 1);
}

string _jobquery::JobQuery::detect_scheduler() 
{
    // Phase 1: Quick check through environment variables
    const auto env_contains = [](const char* name) {
        return getenv(name) != nullptr;
    };
    if (env_contains("SLURM_JOB_ID")) return "slurm";
    if (env_contains("PBS_JOBID")) return "qpbs";
    if (env_contains("LSB_JOBID")) return "lsf";

    // Phase 2: Detect through characteristic commands
    const auto probe_command = [](const vector<string>& cmd, const vector<string>& keywords) 
    {
        try {
            auto cmd_result = JobQuery::execute_command(cmd);
            string output = cmd_result.first;
            int code = cmd_result.second;
            if (code != 0) return false;
            return any_of(keywords.begin(), keywords.end(),
                [&](const string& k) { return output.find(k) != string::npos; });
        } catch (...) {
            return false;
        }
    };
    if (probe_command({"scontrol", "--version"}, {"slurm"})) 
        return "slurm";
    if (probe_command({"qstat", "--version"}, {"pbs","PBS"}))
        return "qpbs";
    if (probe_command({"qstat", "-Q"}, {"Queue","Server"}))
        return "qpbs";
    if (probe_command({"lsid"}, {"LSF", "Platform"}))
        return "lsf";
    if (probe_command({"bjobs", "-V"}, {"IBM Spectrum LSF"}))
        return "lsf";

    //Phase 3: Detect through daemon processes (requires root privileges)
    try {
        auto ps_result = execute_command({"ps", "-e"});
        string ps_out = ps_result.first;
        int ps_code = ps_result.second;
        if (ps_code == 0) {
            if (ps_out.find("slurmctld") != string::npos) return "slurm";
            if (ps_out.find("pbs_server") != string::npos) return "qpbs";
            if (ps_out.find("mbatchd") != string::npos || ps_out.find("lim") != string::npos) return "lsf";
        }
    } catch (...) {}

    return "Unknown";
}

string _jobquery::JobQuery::detect_scheduler(shared_ptr<VASPMATE_SSH::SSH_operator> ssh_op)
{
    // Phase 1: Quick check through environment variables via SSH
    const auto remote_env_contains = [&ssh_op](const char* name) {
        string command = "echo $" + string(name);
        string result = ssh_op->execute_command(command, false);
        return !result.empty() && result != "\n";
    };
    if (remote_env_contains("SLURM_JOB_ID")) return "slurm";
    if (remote_env_contains("PBS_JOBID")) return "qpbs";
    if (remote_env_contains("LSB_JOBID")) return "lsf";

    // Phase 2: Detect through characteristic commands via SSH
    const auto remote_probe_command = [&ssh_op](const vector<string>& cmd, const vector<string>& keywords) 
    {
        try {
            string full_cmd;
            for (const auto& part : cmd) {
                full_cmd += part + " ";
            }
            full_cmd += "2>&1"; // Redirect stderr to stdout to capture all output
            
            string output = ssh_op->execute_command(full_cmd, false);
            return any_of(keywords.begin(), keywords.end(),
                [&](const string& k) { return output.find(k) != string::npos; });
        } catch (...) {
            return false;
        }
    };
    if (remote_probe_command({"scontrol", "--version"}, {"slurm"})) 
        return "slurm";
    if (remote_probe_command({"qstat", "--version"}, {"pbs","PBS"}))
        return "qpbs";
    if (remote_probe_command({"qstat", "-Q"}, {"Queue","Server"}))
        return "qpbs";
    if (remote_probe_command({"lsid"}, {"LSF", "Platform"}))
        return "lsf";
    if (remote_probe_command({"bjobs", "-V"}, {"IBM Spectrum LSF"}))
        return "lsf";

    // Phase 3: Detect through daemon processes via SSH
    try {
        string ps_out = ssh_op->execute_command("ps -e 2>&1", false);
        if (ps_out.find("slurmctld") != string::npos) return "slurm";
        if (ps_out.find("pbs_server") != string::npos) return "qpbs";
        if (ps_out.find("mbatchd") != string::npos || ps_out.find("lim") != string::npos) return "lsf";
    } catch (...) {}

    return "Unknown";
}

string _jobquery::JobQuery::detect_jobid() 
{
    //slurm-<jobid>.out or <any>.o<jobid>
    vector<string> job_ids;
    DIR *dir = opendir(".");
    if (!dir) {
        cerr << "Error opening current directory!" << endl;
        return "";
    }
    struct dirent *ent;
    regex slurm_regex("^slurm-([0-9]+)(\\..*)?$");
    regex qpbs_regex("^.*\\.o([0-9]+)$");
    regex lsf_regex(R"(^(?:.*\.(?:e|o)|LSB_JOB_)(\d+)(?:\..*)?$)");
    smatch match;
    while ((ent = readdir(dir)) != nullptr) 
    {
        string filename = ent->d_name;
        //slurm-12345.out
        if (regex_match(filename, match, slurm_regex) && match.size() > 1) {
            job_ids.push_back(match[1].str());
        }
        //job.o12345
        else if (regex_match(filename, match, qpbs_regex) && match.size() > 1) {
            job_ids.push_back(match[1].str());
        }
        else if (regex_match(filename, match, lsf_regex) && match.size() > 1) {
            job_ids.push_back(match[1].str());
        }
    }
    closedir(dir);
    if (!job_ids.empty()) 
    {
        sort(job_ids.begin(), job_ids.end(), [](const string& a, const string& b) {
            return stol(a) > stol(b);
        });
        job_ids.erase(unique(job_ids.begin(), job_ids.end()), job_ids.end());
        return job_ids.front();
    }
    return "";
}

_jobquery::JobInfo _jobquery::JobQuery::query_slurm(const string& jobid) 
{
    JobInfo job;
    job.scheduler = SLURM;
    job.Error = "None";
    job.ID = jobid;
    try {
        auto result = execute_command({"scontrol", "show", "job", jobid});
        string output = result.first;
        int exit_code = result.second;
        if (exit_code != 0) 
        {
            if (output.find("slurm_load_job error: Invalid job id") != string::npos)
                job.Error = "Invalid job ID";
            else
                job.Error = output.empty() ? "Unknown error" : output;
            return job;
        }
        auto lines = _jobquery::JobQuery::split(output, '\n');
        for (const auto& line : lines) 
        {
            auto pairs = _jobquery::JobQuery::split(line, ' ');
            for (const auto& pair : pairs) 
            {
                size_t separator_pos = pair.find('=');
                if (separator_pos == string::npos) continue;              
                string key = JobQuery::trim(pair.substr(0, separator_pos));
                string value = JobQuery::trim(pair.substr(separator_pos + 1));
                if (key == "JobName")
                    job.Name = value;
                else if (key == "JobState") 
                {
                    static const map<string, string> state_map = 
                    {
                        {"RUNNING", "RUNNING"}, {"PENDING", "PENDING"},
                        {"COMPLETED", "COMPLETED"}, {"FAILED", "FAILED"},
                        {"CANCELLED", "CANCELLED"}, {"CONFIGURING", "STARTING"},
                        {"COMPLETING", "COMPLETING"}, {"SUSPENDED", "SUSPENDED"}
                    };
                    job.Status = state_map.count(value) ? state_map.at(value) : value;
                } 
                else if (key == "StartTime")
                    job.Start_Time = value;
                else if (key == "UserId") 
                {
                    size_t paren = value.find('(');
                    job.User = (paren != string::npos) ? value.substr(0, paren) : value;
                }
                else if (key == "WorkDir")
                    job.Path = value;
            }
        }
    } catch (const runtime_error& e) {
        cerr << e.what() << endl;
        job.Error = e.what();
    }
    return job;
}

_jobquery::JobInfo _jobquery::JobQuery::query_qpbs(const string& jobid) 
{
    JobInfo job;
    job.scheduler = QPBS;
    job.Error = "None";
    job.ID = jobid;
    try {
        auto result = execute_command({"qstat", "-f", jobid});
        string output = result.first;
        int exit_code = result.second;
        if (exit_code != 0) 
        {
            cerr << "Command execution failed (code " << exit_code << ")\n";
            cerr << "Error message: " << output << endl;
            job.Error = output;
        }
        else
        {
            auto lines = _jobquery::JobQuery::split(output, '\n');
            for (const auto& line : lines) 
            {
                size_t separator_pos = line.find_first_of("=:");
                if (separator_pos == string::npos) continue;
                string key = JobQuery::trim(line.substr(0, separator_pos));
                string value = JobQuery::trim(line.substr(separator_pos + 1));
                if (key == "Job_Name")
                    job.Name = value;
                else if (key == "job_state")
                {
                    static const map<string, string> state_map = 
                    {
                        {"R", "RUNNING"}, {"Q", "PENDING"}, {"C", "COMPLETED"},
                        {"E", "EXITING"}, {"H", "HELD"}, {"S", "SUSPENDED"}
                    };
                    job.Status = state_map.count(value) ? state_map.at(value) : value;
                }
                else if (key == "start_time")
                    job.Start_Time = value;
                else if (key == "Job_Owner")
                    job.User = value;
                else if (key == "Output_Path")
                    job.Path = value;
            }
        }
    } catch (const runtime_error& e) {
        cerr << e.what() << endl;
        job.Error = e.what();
    }
    return job;
}

_jobquery::JobInfo _jobquery::JobQuery::query_lsf(const string& jobid) 
{
    JobInfo job;
    job.scheduler = LSF;
    job.Error = "None";
    job.ID = jobid;
    try {
        auto result = execute_command({"bjobs", "-l", jobid});
        string output = result.first;
        int exit_code = result.second;
        if (exit_code != 0) 
        {
            if (output.find("Job <" + jobid + "> is not found") != string::npos || output.find("No such job") != string::npos) 
                job.Error = "Invalid job ID";
            else 
                job.Error = output.empty() ? "Unknown error" : output;
            return job;
        }
        auto lines = _jobquery::JobQuery::split(output, '\n');
        for (const auto& line : lines) 
        {
            if (line.find("Job Name") != string::npos) 
            {
                size_t start = line.find('<') + 1;
                size_t end = line.find('>', start);
                if (end != string::npos) 
                    job.Name = line.substr(start, end - start);
            }
            else if (line.find("Status <") != string::npos) 
            {
                size_t start = line.find('<') + 1;
                size_t end = line.find('>', start);
                if (end != string::npos) 
                {
                    static const map<string, string> state_map = 
                    {
                        {"RUN", "RUNNING"}, {"PEND", "PENDING"}, {"PROV", "STARTING"},
                        {"DONE", "COMPLETED"}, {"EXIT", "FAILED"}, {"USUSP", "SUSPENDED"},
                        {"PSUSP", "SUSPENDED"}
                    };
                    string lsf_state = line.substr(start, end - start);
                    job.Status = state_map.count(lsf_state) ? state_map.at(lsf_state) : lsf_state;
                }
            }
            else if (line.find("User <") != string::npos) 
            {
                size_t start = line.find('<') + 1;
                size_t end = line.find('>', start);
                if (end != string::npos) 
                {
                    string user_info = line.substr(start, end - start);
                    size_t paren = user_info.find('(');
                    job.User = (paren != string::npos) ? user_info.substr(0, paren) : user_info;
                }
            }
            else if (line.find("Started on ") != string::npos) 
            {
                size_t prefix_len = strlen("Started on ");
                job.Start_Time = line.substr(prefix_len);
            }
            else if (line.find("CWD <") != string::npos) 
            {
                size_t start = line.find('<') + 1;
                size_t end = line.find('>', start);
                if (end != string::npos) 
                    job.Path = line.substr(start, end - start);
            }
        }
    } catch (const runtime_error& e) {
        cerr << e.what() << endl;
        job.Error = e.what();
    }
    return job;
}

int _jobquery::JobQuery::write_job_query(JobInfo job, const char *query_data)
{
    FILE* fp_qdata = fopen(query_data, "w");
    fprintf(fp_qdata, "Job ID    : %s\n", job.ID.c_str());
    fprintf(fp_qdata, "Job Name  : %s\n", job.Name.c_str());
    fprintf(fp_qdata, "Job Status: %s\n", job.Status.c_str());
    fprintf(fp_qdata, "Job Time  : %s\n", job.Start_Time.c_str());
    fprintf(fp_qdata, "Job User  : %s\n", job.User.c_str());
    fprintf(fp_qdata, "Job Path  : %s\n", job.Path.c_str());
    fprintf(fp_qdata, "Error     : %s\n", job.Error.c_str());
    fclose(fp_qdata);
    printf("Written %s file!\n", query_data);
    return 0;
}

vector<_jobquery::JobInfo> _jobquery::JobQuery::query_all_jobs(const string& scheduler) 
{
    vector<JobInfo> jobs;
    vector<string> job_ids;
    string current_user = getenv("USER");
    try {
        pair<string, int> result;
        if (scheduler == "slurm")
            result = execute_command({"squeue", "-u", current_user, "-h", "-o", "%i"});
        else if (scheduler == "qpbs")
            result = execute_command({"qstat", "-u", current_user});
        else if (scheduler == "lsf")
            result = execute_command({"bjobs", "-u", current_user, "-o", "jobid", "-noheader"});
        stringstream ss(result.first);
        string line;
        regex id_regex((scheduler == "slurm" || scheduler == "lsf") ? "(\\d+)" : "(\\d+)\\.");
        while (getline(ss, line)) 
        {
            smatch match;
            if (regex_search(line, match, id_regex))
                job_ids.push_back(match[1].str());
        }
        sort(job_ids.begin(), job_ids.end());
        job_ids.erase(unique(job_ids.begin(), job_ids.end()), job_ids.end());
        for (const auto& id : job_ids)
        {
            if (scheduler == "slurm")
                jobs.push_back(query_slurm(id));
            else if  (scheduler == "qpbs")
                jobs.push_back(query_qpbs(id));
            else if  (scheduler == "lsf")
                jobs.push_back(query_lsf(id));
        }
    } catch (const exception& e) {
        cerr << "Error querying all jobs: " << e.what() << endl;
    }
    return jobs;
}

int _jobquery::JobQuery::write_all_jobs(const vector<JobInfo>& jobs, const char* filename) 
{
    FILE* fp_qlist = fopen(filename, "w");
    if (jobs.empty())
    {
        fprintf(fp_qlist, "No running jobs found for current user in the list.\n");
        fclose(fp_qlist);
        printf("Written %s file!\n", filename);
        return 0;
    }

    fprintf(fp_qlist, "%-12s | %-20s | %-10s | %-25s | %-10s | %s\n",
            "Job ID", "Job Name", "Status", "Start Time", "User", "Path");
    fprintf(fp_qlist, "-------------|----------------------|------------|---------------------------|------------|--------\n");
    for (const auto& job : jobs) 
    {
        fprintf(fp_qlist, "%-12s | %-20s | %-10s | %-25s | %-10s | %s\n",
                job.ID.c_str(),
                job.Name.substr(0,20).c_str(),
                job.Status.c_str(),
                job.Start_Time.substr(0,25).c_str(),
                job.User.c_str(),
                job.Path.c_str());
    }
    fclose(fp_qlist);
    printf("Written %s file!\n", filename);
    return 0;
}