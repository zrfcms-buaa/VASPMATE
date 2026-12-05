#if defined(_WIN32) || defined(_WIN64)
    #define popen  _popen
    #define pclose _pclose
#endif

#include "../../include/Task_Polling_include/post_processing.h"
#include <cstdio>
using namespace std;

int POLLING::Task_Post::collect_job(const string& collect_file, const string& scheduler_type)
{
	vector<POLLING::Task> all_tasks = manager.get_Tasks_By_Job(job.job_name);
    string command_job = VASPMATE_path + " --job -sched " + scheduler_type;
    for (const auto& task : all_tasks)
    {
        if (task.task_status == Status::COMPLETED || task.task_status == Status::FAILED|| task.task_status == Status::CANCEL)
        {
            run_command(command_job, extract_directory_path(task.task_submit_path));
            string command_db2s = VASPMATE_path + " --db2s " + collect_file + " -table " + job.job_name;
            cout << run_command(command_db2s, extract_directory_path(task.task_submit_path)) << endl;
        }
    }
    return 0;
}

int POLLING::Task_Post::calculate_hull(vector<double> ref_en)
{
    vector<POLLING::Task> all_tasks = manager.get_Tasks_By_Job(job.job_name);
    string job_dir = extract_directory_path(job.job_submit_path);
    string hull_file = job_dir + "convex_hull.dat";
    remove(hull_file.c_str());
    for (const auto& task : all_tasks)
    {
        if (task.task_status != Status::COMPLETED) continue;
        if (task.task_convergence == Convergence::Energy_UnConvergence ||
            task.task_convergence == Convergence::Force_UnConvergence) continue;
        string task_dir = extract_directory_path(task.task_submit_path);
        enth::daemon_convexhull(task_dir, job_dir, ref_en);
    }
    hull_point hp;
    hp.spa_convexhull("convex_hull.dat");
    return 0;
}

int POLLING::Task_Post::calculate_elae()
{
    vector<POLLING::Task> all_tasks = manager.get_Tasks_By_Job(job.job_name);
    string command_elae = VASPMATE_path + " --elae -d && cp ELAS_INFO.dat " + extract_directory_path(job.job_folder);
    cout << run_command(command_elae, extract_parent_directory(all_tasks[0].task_submit_path, 3)) << endl;
    return 0;
}

int POLLING::Task_Post::calculate_elas()
{
    vector<POLLING::Task> all_tasks = manager.get_Tasks_By_Job(job.job_name);
    string command_elas = VASPMATE_path + " --elas -d && cp ELAS_INFO.dat " + extract_directory_path(job.job_folder);
    cout << run_command(command_elas, extract_parent_directory(all_tasks[0].task_submit_path, 3)) << endl;
    return 0;
}

int POLLING::Task_Post_ssh::collect_job(const string& collect_file, const string& config_file)
{
    vector<POLLING::Task> all_tasks = manager.get_Tasks_By_Job(job.job_name);
    for (const auto& task : all_tasks)
    {
        string processed_path = task.task_submit_path;
        while (!processed_path.empty() && (processed_path.back() == '/' || processed_path.back() == '\\'))
        {
            processed_path.pop_back();
        }
        size_t pos = processed_path.find_last_of("/\\");
        if (pos != string::npos)
            processed_path = processed_path.substr(0, pos);
        else
            processed_path = ".";
        while (!processed_path.empty() && (processed_path.back() == '/' || processed_path.back() == '\\'))
        {
            processed_path.pop_back();
        }
        if (processed_path.empty())
            processed_path = ".";
        string command_ssh = VASPMATE_path + " --ssh " + config_file + " -cmd_local \"" + processed_path + "\"";
        if (task.task_status == Status::COMPLETED || task.task_status == Status::FAILED || task.task_status == Status::CANCEL)
        {
            string command_db2s =
                command_ssh + " \"" +
                VASPMATE_path + " --db2s " +
                collect_file + " -table " + job.job_name + "\"";
            cout << run_command(command_db2s, extract_directory_path("./")) << endl;
        }
    }
    return 0;
}

int POLLING::Task_Post_ssh::calculate_hull(vector<double> ref_en)
{
    vector<POLLING::Task> all_tasks = manager.get_Tasks_By_Job(job.job_name);
    string job_dir = extract_directory_path(job.job_submit_path);
    string hull_file = job_dir + "convex_hull.dat";
    remove(hull_file.c_str());
    for (const auto& task : all_tasks)
    {
        if (task.task_status != Status::COMPLETED) continue;
        if (task.task_convergence == Convergence::Energy_UnConvergence ||
            task.task_convergence == Convergence::Force_UnConvergence) continue;
        string task_dir = extract_directory_path(task.task_submit_path);
        enth::daemon_convexhull_ssh(task_dir, job_dir, ref_en, manager.get_ssh_ops());
    }
    hull_point hp;
    hp.spa_convexhull("convex_hull.dat");
    return 0;
}

int POLLING::Task_Post_ssh::calculate_elae()
{
    vector<POLLING::Task> all_tasks = manager.get_Tasks_By_Job(job.job_name);
    string base_dir = extract_parent_directory(all_tasks[0].task_submit_path, 3);
    string job_dir  = extract_directory_path(job.job_folder);
    string ssh_file = all_tasks[0].task_ssh_file;
    string command_ssh = VASPMATE_path + " --ssh " + ssh_file + " -cmd_local " + base_dir;
    string command_elae;
#if defined(__CYGWIN__)
    command_elae = command_ssh + " \"" + VASPMATE_path + " --elae -d ; cp ELAS_INFO.dat " + job_dir + "\"";
#else
    command_elae = command_ssh + " \"" + VASPMATE_path + " --elae -d && cp ELAS_INFO.dat " + job_dir + "\"";
#endif
    cout << run_command(command_elae, extract_directory_path("./")) << endl;
    return 0;
}


int POLLING::Task_Post_ssh::calculate_elas()
{
    vector<POLLING::Task> all_tasks = manager.get_Tasks_By_Job(job.job_name);
    string base_dir = extract_parent_directory(all_tasks[0].task_submit_path, 3);
    string job_dir  = extract_directory_path(job.job_folder);
    string ssh_file = all_tasks[0].task_ssh_file;
    string command_ssh = VASPMATE_path + " --ssh " + ssh_file + " -cmd_local " + base_dir;
    string command_elas;
#if defined(__CYGWIN__)
    command_elas = command_ssh + " \"" + VASPMATE_path + " --elas -d ; cp ELAS_INFO.dat " + job_dir + "\"";
#else
    command_elas = command_ssh + " \"" + VASPMATE_path + " --elas -d && cp ELAS_INFO.dat " + job_dir + "\"";
#endif
    cout << run_command(command_elas, extract_directory_path("./")) << endl;
    return 0;
}
