#if defined(_WIN32) || defined(_WIN64)
    #define popen  _popen
    #define pclose _pclose
#endif

#include "../../include/Task_Polling_include/Task_Manager.h"

int POLLING::Task_Manager::create_Job(const string& job_name, const string& job_user, const string& job_type, const string& job_folder)
{
    time_t created_time = time(nullptr); time_t updated_time = time(nullptr);
    string utc_created_time = to_Local_String(created_time); string utc_updated_time = to_Local_String(updated_time);
    //"job_name,job_id,job_status,job_total_tasks,job_completed_tasks,job_created_time,job_updata_time,job_script,job_submit_path,job_user,job_folder"
    Job job = JobBuilder()
        .setJobName(job_name)
        .setJobId("none")
        .setStatus(Status::SUBMITTED)
        .setTotalTasks(0)
        .setCompletedTasks(0)
        .setCreatedTime(utc_created_time)
        .setUpdatedTime(utc_updated_time)
        .setScript("")
        .setSubmitPath("")
        .setUser(job_user)
        .setFolder(job_folder)
        .setType(job_type)
        .build();
    return db.add_Job(job);
}

int POLLING::Task_Manager::create_Task_To_Job(const string& job_name, const string& task_user, const string& task_id, const string& task_submit_path, const string& task_ssh_file)
{
    time_t created_time = time(nullptr); time_t updated_time = time(nullptr);
    string utc_created_time = to_Local_String(created_time); string utc_updated_time = to_Local_String(updated_time);
    string task_script;

    ifstream file(task_submit_path);
if (!file.is_open()) {
    cerr << "[ERROR] Cannot open task submission script: "
         << task_submit_path << endl;
    return -1;
}

task_script.assign(
    (istreambuf_iterator<char>(file)),
    istreambuf_iterator<char>()
);
    //"job_name,task_id,task_status,task_script,task_submit_path,task_created_time,task_updated_time,task_user,task_UUID"
    Task task = TaskBuilder()
        .setJobName(job_name)
        .setTaskId(task_id)
        .setStatus(Status::SUBMITTED)
        .setScript(task_script)
        .setSubmitPath(task_submit_path)
        .setCreatedTime(utc_created_time)
        .setUpdatedTime(utc_updated_time)
        .setConvergence(Convergence::UnChecked)
        .setSshPath(task_ssh_file)
        .setUUID(generate_UUID())
        .setSDaMDPATH(job_name)
        .setSDaMDNAME("")
        .build();
    if (task_id != "")
        task.task_status = Status::PENDING;
    db.add_Task(job_name, task);
    if (task_id == "")
        return submit_Task(task.job_name, task.task_UUID);
    else
        return 0;
}

int POLLING::Task_Manager::submit_Task(const string& job_name, const string& UUID)
{
    Task task = db.get_Task(job_name, UUID);
    task.task_id = scheduler->submit_Task(task.task_submit_path);
    if (task.task_id.size() >= 5 && task.task_id.substr(0, 5) == "-ERR_")
        task.task_status = Status::SUBMITTED;
    else
        task.task_status = Status::PENDING;
    time_t updated_time = time(nullptr);
    string utc_updated_time = to_Local_String(updated_time);
    task.task_updated_time = utc_updated_time;
    return db.update_Task(task.job_name, task);
}

int POLLING::Task_Manager::re_submit_Task(const string& job_name, const string& UUID)
{
    Task task = db.get_Task(job_name, UUID);
    if ((task.task_status == Status::COMPLETED || task.task_status == Status::FAILED) && 
        (task.task_convergence == Convergence::UnChecked || task.task_convergence == Convergence::Force_UnConvergence))
    {
        string cmd_cp = "cp CONTCAR POSCAR ";
        run_command(cmd_cp, extract_directory_path(task.task_submit_path));
        task.task_id = scheduler->submit_Task(task.task_submit_path);
        if (task.task_id.size() >= 5 && task.task_id.substr(0, 5) == "-ERR_")
            task.task_status = Status::SUBMITTED;
        else
            task.task_status = Status::PENDING;
        time_t updated_time = time(nullptr);
        string utc_updated_time = to_Local_String(updated_time);
        task.task_updated_time = utc_updated_time;
        return db.update_Task(task.job_name, task);
    }
    else
        return 1;
}

int POLLING::Task_Manager::submit_Job(const string& job_name, const string& log_file, const string& command)
{
    Job job = db.get_Job(job_name);
    string script_extension = ".sh";
    string job_submit_path = extract_directory_path(job.job_folder) + job_name + "_submit" + script_extension;
    job.job_submit_path = job_submit_path;
    if (log_file == "default")
        scheduler->generate_Script_default(job.job_name, job.job_submit_path, job.job_user, command);
    else
        scheduler->generate_Script(job.job_name, job.job_submit_path, log_file, command);
    job.job_id = scheduler->submit_Task(job.job_submit_path);
    if (job.job_id.size() >= 5 && job.job_id.substr(0, 5) == "-ERR_")
        job.job_status = Status::SUBMITTED;
    else
        job.job_status = Status::PENDING;
    string job_script;
    ifstream file(job.job_submit_path);
    file.seekg(0, ios::end);
    job_script.reserve(file.tellg());
    file.seekg(0, ios::beg);
    job_script.assign((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());
    job.job_script = job_script;
    time_t updated_time = time(nullptr);
    string utc_updated_time = to_Local_String(updated_time);
    job.job_updated_time = utc_updated_time;
    return db.update_Job(job);
}

int POLLING::Task_Manager::re_submit_Job(const string& job_name)
{
    Job job = db.get_Job(job_name);
    job.job_id = scheduler->submit_Task(job.job_submit_path);
    if (job.job_id.size() >= 5 && job.job_id.substr(0, 5) == "-ERR_")
        job.job_status = Status::SUBMITTED;
    else
        job.job_status = Status::PENDING;
    string job_script;
    ifstream file(job.job_submit_path);
    file.seekg(0, ios::end);
    job_script.reserve(file.tellg());
    file.seekg(0, ios::beg);
    job_script.assign((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());
    job.job_script = job_script;
    time_t updated_time = time(nullptr);
    string utc_updated_time = to_Local_String(updated_time);
    job.job_updated_time = utc_updated_time;
    return db.update_Job(job);
}

int POLLING::Task_Manager::update_Job(Job job)
{
    vector<Task> tasks = db.get_Tasks_By_Job(job.job_name);
    job.job_total_tasks = tasks.size();
    int completed_tasks = 0;
    for (auto task : tasks)
    {
        if(task.task_status == POLLING::Status::COMPLETED)
            completed_tasks++;
    }
    job.job_completed_tasks = completed_tasks;
    time_t updated_time = time(nullptr);
    job.job_updated_time = to_Local_String(updated_time);
    
    //job.job_status = String_To_Status(scheduler->get_Task_Status(job.job_id));
    if (!job.job_id.empty())
    job.job_status =
        String_To_Status(
            scheduler->get_Task_Status(job.job_id)
        );
    return db.update_Job(job);
}

int POLLING::Task_Manager::update_Task_Status(Task& task)
{
    string status_str = scheduler->get_Task_Status(task.task_id);
    transform(status_str.begin(), status_str.end(), status_str.begin(), ::toupper);
    task.task_status = String_To_Status(status_str);
    time_t updated_time = time(nullptr);
    task.task_updated_time = to_Local_String(updated_time);
    return db.update_Task(task.job_name, task);
}

int POLLING::Task_Manager::update_Task_Convergence(Task& task)
{
    string cmd_conv = VASPMATE_ + " --check -out ";
    run_command(cmd_conv, extract_directory_path(task.task_submit_path));

    string conv_str = "";
    string file_path = task.task_submit_path + "/Converge_INFO.dat";
    string cmd_awk = " awk 'NR==1 {print $1}' \"" + file_path + "\" ";
    conv_str = run_command(cmd_awk, extract_directory_path(task.task_submit_path));
    
    if (!conv_str.empty() && conv_str.back() == '\n')
        conv_str.pop_back();
    if (conv_str == "1")
        task.task_convergence = Convergence::Energy_Convergence;
    else if (conv_str == "2")
        task.task_convergence = Convergence::Force_Convergence;
    else if (conv_str == "3")
        task.task_convergence = Convergence::Energy_UnConvergence;
    else if (conv_str == "4")
        task.task_convergence = Convergence::Force_UnConvergence;
    else
        task.task_convergence = Convergence::None;
    time_t updated_time = time(nullptr);
    task.task_updated_time = to_Local_String(updated_time);
    return db.update_Task(task.job_name, task);
}

vector<POLLING::Task> POLLING::Task_Manager::get_Tasks_Status(const string& job_name, Status status)
{
    vector<POLLING::Task> all_tasks = db.get_Tasks_By_Job(job_name);
    vector<POLLING::Task> result;
    for (const auto& task : all_tasks)
    {
        if (task.task_status == status)
            result.push_back(task);
    }
    return result;
}

int POLLING::Task_Manager::write_task(vector<Task> tasks)
{
    map<string, vector<Task>> job_groups;
    int fail_count = 0;
    for (const auto& task : tasks)
        job_groups[task.job_name].push_back(task);
    for (const auto& job : job_groups)
    {
        const string& job_name = job.first;
        const vector<Task>& tasks_in_job = job.second;
        string filename = job_name + "_tasks.dat";
        FILE* outfile = fopen(filename.c_str(), "w");
        if (outfile == nullptr) 
        {
            fail_count++;
            continue;
        }
        fprintf(outfile, "job_name\ttask_id\ttask_status\ttask_submit_path\n");
        printf("job_name\ttask_id\ttask_status\ttask_submit_path\n");
        for (const auto& t : tasks_in_job) 
        {
            int result = fprintf(outfile, "%s\t%s\t%s\t%s\n",
                                t.job_name.c_str(),
                                t.task_id.c_str(),
                                Status_To_String(t.task_status).c_str(),
                                t.task_submit_path.c_str());
            result = printf("%s\t%s\t%s\t%s\n",
                                t.job_name.c_str(),
                                t.task_id.c_str(),
                                Status_To_String(t.task_status).c_str(),
                                t.task_submit_path.c_str());
            if (result < 0) 
            {
                fail_count++;
                break;
            }
        }
        printf("Written %s file!\n", filename.c_str());
        if (fclose(outfile) != 0)
            fail_count++;
    }
    return fail_count;
}

int POLLING::Task_Manager::write_job(string& job_name)
{
    int fail_count = 0;
    Job job = db.get_Job(job_name);
    printf("job_name\tjob_status\tjob_total_tasks\tjob_completed_tasks\n");
    int result = printf("%s\t%s\t\t%d\t%d\n", job_name.c_str(), Status_To_String(job.job_status).c_str(), job.job_total_tasks, job.job_completed_tasks);
    if (result < 0) 
        fail_count++;
    return fail_count;
}

int POLLING::Task_Manager::write_sdui(string& db_file, string& job_name)
{
    string basename = db_file;
    size_t last_slash = db_file.find_last_of("/\\");
    if (last_slash != string::npos)
        basename = db_file.substr(last_slash + 1);
    string filename = db_file;
    size_t pos = filename.rfind(".db");
    if (pos != string::npos && pos == filename.length() - 3)
        filename.replace(pos, 3, ".sdui");
    else
        filename += ".sdui";
    FILE* outfile = fopen(filename.c_str(), "w");
    if (!outfile)
        return -1;
    fprintf(outfile, "DataBase: %s\n", basename.c_str());
    fprintf(outfile, "MainTable: %s\n", job_name.c_str());
    fprintf(outfile, "Name: Default\n");
    fprintf(outfile, "Tab:  task_info\n");
    // Group: Basic_info
    fprintf(outfile, "Group: Basic_info: 10 30 780 130\n");
    fprintf(outfile, "Color: 220 220 255\n");
    fprintf(outfile, "Textsize: 17\n");
    fprintf(outfile, "Char: NULL job_name 185 40 205 30\n");
    fprintf(outfile, "Label: job_name: 20 40 185 30\n");
    fprintf(outfile, "Char: NULL task_user 575 40 205 30\n");
    fprintf(outfile, "Label: task_user: 415 40 185 30\n");
    fprintf(outfile, "Char: NULL task_created_time 185 80 205 30\n");
    fprintf(outfile, "Label: task_created_time: 20 80 185 30\n");
    fprintf(outfile, "Char: NULL task_UUID 575 80 205 30\n");
    fprintf(outfile, "Label: task_UUID: 415 80 185 30\n");
    fprintf(outfile, "Char: NULL task_ssh_file 185 120 595 30\n");
    fprintf(outfile, "Label: task_ssh_file: 20 120 185 30\n");
    fprintf(outfile, "GroupEnd\n");
    // Group: Instant_info
    fprintf(outfile, "Group: Instant_info: 10 200 780 90\n");
    fprintf(outfile, "Color: 252 228 225\n");
    fprintf(outfile, "Textsize: 17\n");
    fprintf(outfile, "Char: NULL task_id 185 210 205 30\n");
    fprintf(outfile, "Label: task_id: 20 210 185 30\n");
    fprintf(outfile, "Char: NULL task_status 575 210 205 30\n");
    fprintf(outfile, "Label: task_status: 415 210 185 30\n");
    fprintf(outfile, "Char: NULL task_updated_time 185 250 205 30\n");
    fprintf(outfile, "Label: task_updated_time: 20 250 185 30\n");
    fprintf(outfile, "Char: NULL task_convergence 575 250 205 30\n");
    fprintf(outfile, "Label: task_convergence: 415 250 185 30\n");
    fprintf(outfile, "GroupEnd\n");
    // Group: Script_info
    fprintf(outfile, "Group: Script_info: 10 330 780 245\n");
    fprintf(outfile, "Textsize: 17\n");
    fprintf(outfile, "Char: NULL task_submit_path 185 340 595 30\n");
    fprintf(outfile, "Label: task_submit_path: 20 340 185 30\n");
    fprintf(outfile, "Text: NULL task_script 20 380 760 190\n");
    fprintf(outfile, "GroupEnd\n");
    fprintf(outfile, "TabEnd\n");
    fclose(outfile);
    return 0;
}

//ssh

int POLLING::Task_Manager_ssh::create_Job(const string& job_name, const string& job_user, const string& job_type, const string& job_folder)
{
    time_t created_time = time(nullptr); time_t updated_time = time(nullptr);
    string utc_created_time = to_Local_String(created_time); string utc_updated_time = to_Local_String(updated_time);
    //"job_name,job_id,job_status,job_total_tasks,job_completed_tasks,job_created_time,job_updata_time,job_script,job_submit_path,job_user,job_folder"
    Job job = JobBuilder()
        .setJobName(job_name)
        .setJobId("none")
        .setStatus(Status::SUBMITTED)
        .setTotalTasks(0)
        .setCompletedTasks(0)
        .setCreatedTime(utc_created_time)
        .setUpdatedTime(utc_updated_time)
        .setScript("")
        .setSubmitPath("")
        .setUser(job_user)
        .setFolder(job_folder)
        .setType(job_type)
        .build();
    return db.add_Job(job);
}

int POLLING::Task_Manager_ssh::create_Task_To_Job(const string& job_name, const string& task_user, const string& task_id, const string& task_submit_path, const string& task_ssh_file)
{
    time_t created_time = time(nullptr); time_t updated_time = time(nullptr);
    string utc_created_time = to_Local_String(created_time); string utc_updated_time = to_Local_String(updated_time);
    string task_script;
    try {
        task_script = ssh_ops->read_file(task_submit_path);
    } catch (const exception& e) {
        cerr << "Failed to read remote file: " << e.what() << endl;
        return -1;
    }
    //"job_name,task_id,task_status,task_script,task_submit_path,task_created_time,task_updated_time,task_user,task_UUID"
    Task task = TaskBuilder()
        .setJobName(job_name)
        .setTaskId(task_id)
        .setStatus(Status::SUBMITTED)
        .setScript(task_script)
        .setSubmitPath(task_submit_path)
        .setCreatedTime(utc_created_time)
        .setUpdatedTime(utc_updated_time)
        .setConvergence(Convergence::UnChecked)
        .setSshPath(task_ssh_file)
        .setUser(task_user)
        .setSDaMDPATH(job_name)
        .setSDaMDNAME("")
        .setUUID(generate_UUID())
        .build();
    if (task_id != "")
        task.task_status = Status::PENDING;
    db.add_Task(job_name, task);
    if (task_id == "")
        return submit_Task(task.job_name, task.task_UUID);
    else
        return 0;
}

int POLLING::Task_Manager_ssh::submit_Task(const string& job_name, const string& UUID)
{
    Task task = db.get_Task(job_name, UUID);
    task.task_id = sched_remote->submit_Task(task.task_submit_path, ssh_ops);
    if (task.task_id.size() >= 5 && task.task_id.substr(0, 5) == "-ERR_")
        task.task_status = Status::SUBMITTED;
    else
        task.task_status = Status::PENDING;
    time_t updated_time = time(nullptr);
    string utc_updated_time = to_Local_String(updated_time);
    task.task_updated_time = utc_updated_time;
    return db.update_Task(task.job_name, task);
}

int POLLING::Task_Manager_ssh::re_submit_Task(const string& job_name, const string& UUID)
{
    Task task = db.get_Task(job_name, UUID);
    if ((task.task_status == Status::COMPLETED || task.task_status == Status::FAILED) && 
        (task.task_convergence == Convergence::UnChecked || task.task_convergence == Convergence::Force_UnConvergence))
    {
        string command_ssh = VASPMATE_ + " --ssh " + task.task_ssh_file + " -cmd " + extract_directory_path(task.task_submit_path);
        string cmd_ssh_cp = command_ssh + " \" cp CONTCAR POSCAR\" ";
        run_command(cmd_ssh_cp, "./");
        task.task_id = sched_remote->submit_Task(task.task_submit_path, ssh_ops);
        if (task.task_id.size() >= 5 && task.task_id.substr(0, 5) == "-ERR_")
            task.task_status = Status::SUBMITTED;
        else
            task.task_status = Status::PENDING;
        time_t updated_time = time(nullptr);
        string utc_updated_time = to_Local_String(updated_time);
        task.task_updated_time = utc_updated_time;
        return db.update_Task(task.job_name, task);
    }
    else
        return 1;
}

int POLLING::Task_Manager_ssh::submit_Job(const string& job_name, const string& log_file,  const string& command)
{
    Job job = db.get_Job(job_name);
    #ifdef __CYGWIN__
    string script_extension = ".ps1";
    #else
    string script_extension = ".sh";
    #endif
    string job_submit_path = extract_directory_path(job.job_folder) + job_name + "_submit" + script_extension;
    job.job_submit_path = job_submit_path;

    if (log_file == "default")
        sched_local->generate_Script_default(job.job_name, job.job_submit_path, job.job_user, command);
    else
        sched_local->generate_Script(job.job_name, job.job_submit_path, log_file, command);

    job.job_id = sched_local->submit_Task(job.job_submit_path);
    if (job.job_id.size() >= 5 && job.job_id.substr(0, 5) == "-ERR_")
        job.job_status = Status::SUBMITTED;
    else
        job.job_status = Status::PENDING;
    string job_script;
    ifstream file(job.job_submit_path);
    file.seekg(0, ios::end);
    job_script.reserve(file.tellg());
    file.seekg(0, ios::beg);
    job_script.assign((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());
    job.job_script = job_script;
    time_t updated_time = time(nullptr);
    string utc_updated_time = to_Local_String(updated_time);
    job.job_updated_time = utc_updated_time;
    return db.update_Job(job);
}

int POLLING::Task_Manager_ssh::re_submit_Job(const string& job_name)
{
    Job job = db.get_Job(job_name);
    job.job_id = sched_local->submit_Task(job.job_submit_path);
    if (job.job_id.size() >= 5 && job.job_id.substr(0, 5) == "-ERR_")
        job.job_status = Status::SUBMITTED;
    else
        job.job_status = Status::PENDING;
    string job_script;
    ifstream file(job.job_submit_path);
    file.seekg(0, ios::end);
    job_script.reserve(file.tellg());
    file.seekg(0, ios::beg);
    job_script.assign((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());
    job.job_script = job_script;
    time_t updated_time = time(nullptr);
    string utc_updated_time = to_Local_String(updated_time);
    job.job_updated_time = utc_updated_time;
    return db.update_Job(job);
}

int POLLING::Task_Manager_ssh::update_Job(Job job)
{
    vector<Task> tasks = db.get_Tasks_By_Job(job.job_name);
    job.job_total_tasks = tasks.size();
    int completed_tasks = 0;
    for (auto task : tasks)
    {
        if(task.task_status == POLLING::Status::COMPLETED)
            completed_tasks++;
    }
    job.job_completed_tasks = completed_tasks;
    time_t updated_time = time(nullptr);
    job.job_updated_time = to_Local_String(updated_time);
    //job.job_status = String_To_Status(sched_local->get_Task_Status(job.job_id));
    if (!job.job_id.empty())
    job.job_status =
        String_To_Status(
            sched_local->get_Task_Status(job.job_id)
        );
    return db.update_Job(job);
}

int POLLING::Task_Manager_ssh::update_Task_Status(Task& task)
{
    string status_str = sched_remote->get_Task_Status(task.task_id, ssh_ops);
    transform(status_str.begin(), status_str.end(), status_str.begin(), ::toupper);
    task.task_status = String_To_Status(status_str);
    time_t updated_time = time(nullptr);
    task.task_updated_time = to_Local_String(updated_time);
    return db.update_Task(task.job_name, task);
}

int POLLING::Task_Manager_ssh::update_Task_Convergence(Task& task)
{
    //VASPMATE --ssh yaml -cmd_local task_submit_path "VASPMATE --check -out && awk 'NR==1 {print $1}' Converge_INFO.dat"
    string base_dir = extract_directory_path(task.task_submit_path);
    string ssh_file = task.task_ssh_file;
    string cmd_total;
#if defined(__CYGWIN__)
cmd_total =
    VASPMATE_ + " --ssh " + ssh_file +
    " -cmd_local " + base_dir +
    " \"" + VASPMATE_ + " --check -out ; (Get-Content Converge_INFO.dat | Select-Object -First 1).Split()[0]\"";
#else
cmd_total =
    VASPMATE_ + " --ssh " + ssh_file +
    " -cmd_local " + base_dir +
    " \"" + VASPMATE_ + " --check -out && head -n 1 Converge_INFO.dat | awk '{print $1}'\"";
#endif
    string conv_str = run_command(cmd_total, "./");
    size_t pos = conv_str.find_last_of('\n');
    string last_line = (pos != string::npos) ? conv_str.substr(pos + 1) : conv_str;
    smatch match;
    if (regex_search(last_line, match, regex("\\b([0-9]+)\\b")))
        conv_str = match[1].str();
    else
        conv_str = "";
    
    if (conv_str == "1")
        task.task_convergence = Convergence::Energy_Convergence;
    else if (conv_str == "2")
        task.task_convergence = Convergence::Force_Convergence;
    else if (conv_str == "3")
        task.task_convergence = Convergence::Energy_UnConvergence;
    else if (conv_str == "4")
        task.task_convergence = Convergence::Force_UnConvergence;
    else
        task.task_convergence = Convergence::None;
    time_t updated_time = time(nullptr);
    task.task_updated_time = to_Local_String(updated_time);
    return db.update_Task(task.job_name, task);
}

vector<POLLING::Task> POLLING::Task_Manager_ssh::get_Tasks_Status(const string& job_name, Status status)
{
    vector<POLLING::Task> all_tasks = db.get_Tasks_By_Job(job_name);
    vector<POLLING::Task> result;
    for (const auto& task : all_tasks)
    {
        if (task.task_status == status)
            result.push_back(task);
    }
    return result;
}

int POLLING::Task_Manager_ssh::write_task(vector<Task> tasks)
{
    map<string, vector<Task>> job_groups;
    int fail_count = 0;
    for (const auto& task : tasks)
        job_groups[task.job_name].push_back(task);
    for (const auto& job : job_groups)
    {
        const string& job_name = job.first;
        const vector<Task>& tasks_in_job = job.second;
        string filename = job_name + "_tasks.dat";
        FILE* outfile = fopen(filename.c_str(), "w");
        if (outfile == nullptr) 
        {
            fail_count++;
            continue;
        }
        fprintf(outfile, "job_name\ttask_id\ttask_status\ttask_submit_path\n");
        printf("job_name\ttask_id\ttask_status\ttask_submit_path\n");
        for (const auto& t : tasks_in_job) 
        {
            int result = fprintf(outfile, "%s\t%s\t%s\t%s\n",
                                t.job_name.c_str(),
                                t.task_id.c_str(),
                                Status_To_String(t.task_status).c_str(),
                                t.task_submit_path.c_str());
            result = printf("%s\t%s\t%s\t%s\n",
                                t.job_name.c_str(),
                                t.task_id.c_str(),
                                Status_To_String(t.task_status).c_str(),
                                t.task_submit_path.c_str());
            if (result < 0) 
            {
                fail_count++;
                break;
            }
        }
        printf("Written %s file!\n", filename.c_str());
        if (fclose(outfile) != 0)
            fail_count++;
    }
    return fail_count;
}

int POLLING::Task_Manager_ssh::write_job(string& job_name)
{
    int fail_count = 0;
    Job job = db.get_Job(job_name);
    printf("job_name\tjob_status\tjob_total_tasks\tjob_completed_tasks\n");
    int result = printf("%s\t%s\t%d\t%d\n", job_name.c_str(), Status_To_String(job.job_status).c_str(), job.job_total_tasks, job.job_completed_tasks);
    if (result < 0) 
        fail_count++;
    return fail_count;
}

int POLLING::Task_Manager_ssh::write_sdui(string& db_file, string& job_name)
{
    string basename = db_file;
    size_t last_slash = db_file.find_last_of("/\\");
    if (last_slash != string::npos)
        basename = db_file.substr(last_slash + 1);
    string filename = db_file;
    size_t pos = filename.rfind(".db");
    if (pos != string::npos && pos == filename.length() - 3)
        filename.replace(pos, 3, ".sdui");
    else
        filename += ".sdui";
    FILE* outfile = fopen(filename.c_str(), "w");
    if (!outfile)
        return -1;
    fprintf(outfile, "DataBase: %s\n", basename.c_str());
    fprintf(outfile, "MainTable: %s\n", job_name.c_str());
    fprintf(outfile, "Name: Default\n");
    fprintf(outfile, "Tab:  task_info\n");
    // Group: Basic_info
    fprintf(outfile, "Group: Basic_info: 10 30 780 130\n");
    fprintf(outfile, "Color: 220 220 255\n");
    fprintf(outfile, "Textsize: 17\n");
    fprintf(outfile, "Char: NULL job_name 185 40 205 30\n");
    fprintf(outfile, "Label: job_name: 20 40 185 30\n");
    fprintf(outfile, "Char: NULL task_user 575 40 205 30\n");
    fprintf(outfile, "Label: task_user: 415 40 185 30\n");
    fprintf(outfile, "Char: NULL task_created_time 185 80 205 30\n");
    fprintf(outfile, "Label: task_created_time: 20 80 185 30\n");
    fprintf(outfile, "Char: NULL task_UUID 575 80 205 30\n");
    fprintf(outfile, "Label: task_UUID: 415 80 185 30\n");
    fprintf(outfile, "Char: NULL task_ssh_file 185 120 595 30\n");
    fprintf(outfile, "Label: task_ssh_file: 20 120 185 30\n");
    fprintf(outfile, "GroupEnd\n");
    // Group: Instant_info
    fprintf(outfile, "Group: Instant_info: 10 200 780 90\n");
    fprintf(outfile, "Color: 252 228 225\n");
    fprintf(outfile, "Textsize: 17\n");
    fprintf(outfile, "Char: NULL task_id 185 210 205 30\n");
    fprintf(outfile, "Label: task_id: 20 210 185 30\n");
    fprintf(outfile, "Char: NULL task_status 575 210 205 30\n");
    fprintf(outfile, "Label: task_status: 415 210 185 30\n");
    fprintf(outfile, "Char: NULL task_updated_time 185 250 205 30\n");
    fprintf(outfile, "Label: task_updated_time: 20 250 185 30\n");
    fprintf(outfile, "Char: NULL task_convergence 575 250 205 30\n");
    fprintf(outfile, "Label: task_convergence: 415 250 185 30\n");
    fprintf(outfile, "GroupEnd\n");
    // Group: Script_info
    fprintf(outfile, "Group: Script_info: 10 330 780 245\n");
    fprintf(outfile, "Textsize: 17\n");
    fprintf(outfile, "Char: NULL task_submit_path 185 340 595 30\n");
    fprintf(outfile, "Label: task_submit_path: 20 340 185 30\n");
    fprintf(outfile, "Text: NULL task_script 20 380 760 190\n");
    fprintf(outfile, "GroupEnd\n");
    fprintf(outfile, "TabEnd\n");
    fclose(outfile);
    return 0;
}

