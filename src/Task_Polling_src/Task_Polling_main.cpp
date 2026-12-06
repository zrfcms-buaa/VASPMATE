#include<vector>
#include<string>
#include<iostream>
#ifdef __CYGWIN__
#include <windows.h>
#endif
#include"../../include/VASPMATE_include/tools.h"
#include"../../include/VASPMATE_include/jobquery.h"
#include"../../include/VASPMATE_include/sqlitedb.h"
#include "../../include/Task_Polling_include/Task_Polling_main.h"
#include "../../include/Task_Polling_include/Database.h"
#include "../../include/Task_Polling_include/Scheduler.h"
#include "../../include/Task_Polling_include/Task_Manager.h"
#include "../../include/Task_Polling_include/Task_Monitor.h"
#include "../../include/Task_Polling_include/POLLING_tool.h"
#include "../../include/Task_Polling_include/post_processing.h"
using namespace std;
using namespace POLLING;

inline bool is_success(int code) { return code == 0; }
inline bool is_failure(int code) { return code != 0; }

#define CHECK_SUCCESS(expr) \
    do { \
        int _code = (expr); \
        if (is_failure(_code)) { \
            cerr << "[ERROR] Operation failed: " #expr " (code=" << _code << ")" << endl; \
            return _code; \
        } \
    } while(0)

int Task_Polling_main(int argc, char* argv[])
{
	if (argc == 2)
	{
		printf("************************************************************************************************************************\n");
		printf("***                                            VASPMATE Task Daemon System                                           ***\n");
		printf("***     Automated framework for submitting, monitoring, managing and post-processing high-throughput VASP tasks      ***\n");
		printf("************************************************************************************************************************\n");
		printf("***------------------------------------------------------Syntax------------------------------------------------------***\n");
		printf("***     VASPMATE --daemon/--dp [job] (-db [file]) (-user [name]) (-ssh [config]) <-option> [arguments...]            ***\n");
		printf("************************************************************************************************************************\n");
		printf("***--------------------------------------------------Daemon Control--------------------------------------------------***\n");
		printf("*** -start [script]            # Start daemon             |*| -restart                  # Restart via database       ***\n");
		printf("*** -stop                      # Stop daemon              |*| -polltime/time [s]        # Set polling interval       ***\n");
		printf("*** -waitcount/count [num]     # Idle-stop setting        |*|                                                        ***\n");
		printf("*** -recover                   # Recover failed tasks      |*|                                                        ***\n");
		printf("************************************************************************************************************************\n");
		printf("***--------------------------------------------------Core Functions--------------------------------------------------***\n");
		printf("*** -submit/sub [script]       # Submit new task          |*| -add [id]                 # Add task                   ***\n");
		printf("*** -remove/rem [id]           # Remove task not cancel   |*| -delete/del [id]          # Remove & cancel task       ***\n");
		printf("*** -state                     # Job state                |*| -list                     # List all tasks             ***\n");
		printf("*** -type [type]               # Assign job type          |*| -calculate/cal [...]      # Post-processing via -type  ***\n");
		printf("*** -resub                     # Auto-resub unconverged   |*| -collect/col [db]         # Collect results            ***\n");
		printf("************************************************************************************************************************\n");
		printf("***------------------------------------------------------Modes-------------------------------------------------------***\n");
		printf("***                  HPC Daemon Mode: direct submission & polling on HPC clusters (Slurm/PBS/LSF).                   ***\n");
		printf("***                 Local Daemon + SSH Mode: local control of remote HPC tasks via YAML SSH config.                  ***\n");
		printf("***                       SQLite-based Management: all jobs & tasks stored in <job_name>.db.                         ***\n");
		printf("************************************************************************************************************************\n");
		printf("***                          For detailed explanation, please refer to Manual Section 3.21.                          ***\n");
		printf("************************************************************************************************************************\n");
		return 0;
	}
	string VASPMATE_path = string(argv[0]);
#if defined(_WIN32) || defined(__CYGWIN__)
	if(VASPMATE_path != "VASPMATE")
	{
		char win_path[MAX_PATH];
		if (GetModuleFileNameA(NULL, win_path, MAX_PATH) != 0)
		{
			VASPMATE_path = string(win_path);
			VASPMATE_path = normalize_path(VASPMATE_path);
		}
		else
			VASPMATE_path = make_absolute_path(VASPMATE_path);
	}
#else
	if(VASPMATE_path != "VASPMATE")
		VASPMATE_path = make_absolute_path(VASPMATE_path);
#endif
	
	//job_name
	string job_name;
	job_name = string(argv[2]);
	if (job_name.empty() || job_name[0] == '-')
	{
		cout << "[Reminder] No job name specified after '--daemon'; using default_job" << endl;
		job_name = "default_job";
	}

	//p_start
	int p_start;
	int check_start = check_para(argc, argv, "-start", 1 , &p_start);
	string script_file = "default";
	/*
	if (check_start == 1)
	{
		script_file = string(argv[p_start + 1]);
		script_file = make_absolute_path(script_file);
	}
	*/
	if (check_start == 1)
	{
		string start_argument = string(argv[p_start + 1]);
		if (!start_argument.empty() && start_argument[0] == '-')
		{
			check_start = 0;
		}
		else
		{
			script_file = make_absolute_path(start_argument);
		}
	}

	//db_file
	string db_file;
	int p_db;
	int check_db = check_para(argc, argv, "-db", 1, &p_db);
	bool db_explicit = false;

	if (check_db == 1)
	{
		db_file = string(argv[p_db + 1]);
		if (db_file.empty() || db_file[0] == '-')
		{
			cout << "[Reminder] No database file specified after '-db'; using default '" 
				<< job_name << ".db'." << endl;
			db_file = job_name + ".db";
		}
		else
		{
			db_explicit = true;
		}
	}
	else
	{
		db_file = job_name + ".db";
		cout << "[Reminder] No database file specified; using default '" 
			<< db_file << "'." << endl;
	}
	db_file = make_absolute_path(db_file);

	if (check_start == 1 || check_start == 0)
	{
		int counter = 1;
		string base_name = job_name;
		if (!db_explicit)
		{
			sqlite3* db = nullptr;
			string current_db_file = db_file;
			while (true)
			{
				if (VMdb::open_database_no_print(&db, current_db_file.c_str()) != 0)
				{
					if (db) { sqlite3_close(db); db = nullptr; }
					db_file = make_absolute_path(current_db_file);
					break;
				}
				bool exists = VMdb::table_exists_no_print(&db, job_name.c_str());
				if (!exists)
				{
					sqlite3_close(db);
					db = nullptr;
					db_file = make_absolute_path(current_db_file);
					break;
				}
				sqlite3_close(db);
				db = nullptr;
				char suffix[8];
				snprintf(suffix, sizeof(suffix), "_%03d", counter++);
				job_name = base_name + suffix;
				current_db_file = make_absolute_path(base_name + suffix + ".db");
			}
			if (counter > 1)
			{
				cout << "[INFO] Job name already exists. Renamed to '"
					<< job_name << "' and database to '"
					<< db_file << "'." << endl;
			}
		}
		else
		{
			sqlite3* db = nullptr;
			if (VMdb::open_database_no_print(&db, db_file.c_str()) != 0)
			{
				cout << "[Reminder] Could not open explicitly specified database '" << db_file << "'. Skipping duplicate check." << endl;
			}
			else
			{
				while (VMdb::table_exists_no_print(&db, job_name.c_str()))
				{
					char suffix[8];
					snprintf(suffix, sizeof(suffix), "_%03d", counter++);
					job_name = base_name + suffix;
				}
				if (counter > 1)
				{
					cout << "[INFO] Job name already exists in database '"
						<< db_file << "'. Renamed job to '"
						<< job_name << "'." << endl;
				}
				sqlite3_close(db);
			}
		}
	}

	//collect_file
	string collect_file;
	int p_collect;
	int check_collect = check_para(argc, argv, "-collect", "-col", 1, &p_collect);
	if (check_collect == 1)
	{
		collect_file = string(argv[p_collect + 1]);
		if (collect_file.empty() || collect_file[0] == '-')
		{
			cout << "[Reminder] No collect file specified after '-collect'; using default '" 
				<< job_name << "_collect.db'." << endl;
			collect_file = extract_directory_path(db_file) + job_name + "_collect.db";
		}
	}
	else
		collect_file = extract_directory_path(db_file) + job_name + "_collect.db";
	collect_file = make_absolute_path(collect_file);

	//user
	string user;
	int p_user;
	int check_user = check_para(argc, argv, "-user", 1, &p_user);
	if (check_user == 1)
	{
		user = string(argv[p_user + 1]);
		if (user.empty() || user[0] == '-')
		{
			cout << "[Reminder] No user name provided after '-user'; using default 'default'." << endl;
			user = "default";
		}
	}
	else
		user = "default";

	//type
	string type;
	int p_type;
	int check_type = check_para(argc, argv, "-type", 1, &p_type);
	if (check_type == 1)
	{
		type = string(argv[p_type + 1]);
		if (type.empty() || type[0] == '-')
		{
			cout << "[Reminder] No type specified after '-type'; using empty type." << endl;
			type = "";
		}
	}
	else
		type = "";

	//task
	string task_submit_path;
	int p_submit;
	int check_submit = check_para(argc, argv, "-submit", "-sub", 1, &p_submit);
	if (check_submit == 1)
	{
		task_submit_path = string(argv[p_submit + 1]);
		if (task_submit_path.empty() || task_submit_path[0] == '-')
		{
			cout << "[Reminder] No submit path specified after '-submit'; using current directory '.'." << endl;
			task_submit_path = ".";
		}
	}
	else if (check_submit == 0)
	{
		cout << "[Reminder] No submit path specified after '-submit'; using current directory '.'." << endl;
		task_submit_path = ".";
	}
	else
	{
		task_submit_path = ".";
	}

	string task_id;
	int p_add;
	int check_add = check_para(argc, argv, "-add", 1 , &p_add);
	if (check_add == 1)
	{
		task_id = string(argv[p_add + 1]);
		if (task_id.empty() || task_id[0] == '-')
		{
			cout << "[Reminder] No task ID provided after '-add'; using empty ID." << endl;
			task_id = "";
		}
	}
	else if (check_add == 0)
	{
		cout << "[Reminder] No task ID provided after '-add'; using empty ID." << endl;
		task_id = "";
	}
	else
	{
		task_id = "";
	}

	string remove_id;
	int p_remove;
	int check_remove = check_para(argc, argv, "-remove", "-rem", 1, &p_remove);
	if (check_remove == 1)
	{
		remove_id = string(argv[p_remove + 1]);
		if (remove_id.empty() || remove_id[0] == '-')
		{
			cout << "[Reminder] No remove ID provided after '-remove'; using empty ID." << endl;
			remove_id = "";
		}
	}
	else if (check_remove == 0)
	{
		cout << "[Reminder] '-remove' specified but no ID provided; using empty ID." << endl;
		remove_id = "";
	}
	else
	{
		remove_id = "";
	}

	string delete_id;
	int p_delete;
	int check_delete = check_para(argc, argv, "-delete", "-del", 1, &p_delete);
	if (check_delete == 1)
	{
		delete_id = string(argv[p_delete + 1]);
		if (delete_id.empty() || delete_id[0] == '-')
		{
			cout << "[Reminder] No delete ID provided after '-delete'; using empty ID." << endl;
			delete_id = "";
		}
	}
	else if (check_delete == 0)
	{
		cout << "[Reminder] No delete ID provided after '-delete'; using empty ID." << endl;
		delete_id = "";
	}
	else
	{
		delete_id = "";
	}

int polltime = 60;
int p_polltime;
int check_polltime =
    check_para(argc, argv, "-polltime", "-time", 1, &p_polltime);

if (check_polltime == 1)
{
    polltime = atoi(argv[p_polltime + 1]);

    if (polltime <= 0)
        polltime = 60;
}

int waitcount = 10;
int p_waitcount;
int check_waitcount =
    check_para(argc, argv, "-waitcount", "-count", 1, &p_waitcount);

if (check_waitcount == 1)
{
    waitcount = atoi(argv[p_waitcount + 1]);

    if (waitcount <= 0)
        waitcount = 10;
}


	//job
	int p_state;
    int check_state = check_para(argc, argv, "-state", 0 , &p_state);

	//task
	int p_list;
    int check_list = check_para(argc, argv, "-list", 0 , &p_list);

	//polling
	string polling;
    int p_polling;
    int check_polling = check_para(argc, argv, "-polling", 0 , &p_polling);

	//calculate
	int p_calculate;
    int check_calculate = check_para(argc, argv, "-calculate", "-cal", 1 , &p_calculate);

	//resub
	int p_resub;
    int check_resub = check_para(argc, argv, "-resub", 0 , &p_resub);

	int p_recover;
	int check_recover = check_para(argc, argv, "-recover", 0, &p_recover);
	bool recovery_enabled = (check_recover == 1);


	//ssh
	int p_ssh;
    int check_ssh = check_para(argc, argv, "-ssh", 1 , &p_ssh);
	string config_file = "";
	if (check_ssh == 1)
	{
		if (p_ssh + 1 < argc && argv[p_ssh + 1][0] != '-')
			config_file = string(argv[p_ssh + 1]);
		else
			config_file = "./" + job_name + "_ssh.yaml";
		if (!VM_fileexist(config_file.c_str()))
		{
			cout << "[Reminder] No SSH config! A blank file will be generated!" << endl;
			ofstream out_file(config_file);
			if (!out_file)
			{
				cerr << "[ERROR] Error: Failed to create config file!" << endl;
				return -1;
			}
			out_file << R"(#ssh
connection:
host: your_host
port: 22
username: 'your_user'
password: 'your_password'
timeout: 30
directories:
local: ''
remote: ''
authentication:
key_path: ''
passphrase: ''
advanced:
compression: true
log_level: warning
#login_script:
#  rules:
#  - expect: ''
#    send: ''
#  - expect: ''
#    send: ''
#  script: '')";
			out_file.close();
			cout << "[Reminder] SSH config file generated: " << config_file << endl;
			return 0;
		}
		config_file = make_absolute_path(config_file);
	}

	int p_restart; int p_stop;
	int check_restart = check_para(argc, argv, "-restart", 0 , &p_restart);
	int check_stop = check_para(argc, argv, "-stop", 0 , &p_stop);

	bool no_task =
		check_start == 2 &&
		check_submit == 2 &&
		check_add == 2 &&
		check_remove == 2 &&
		check_delete == 2 &&
		check_state == 2 &&
		check_list == 2 &&
		check_collect == 2 &&
		check_calculate == 2 &&
		check_polling == 2 &&
		check_resub == 2 &&
		check_restart == 2 &&
		check_stop == 2;

	// VASPMATE --daemon job_name
	if (no_task) {
		cout << "[Reminder] No daemon task specified for job '" << job_name << "'." << endl;
		cout << "           Example: VASPMATE --daemon " << job_name << " -start" << endl;
		cout << "           Use `VASPMATE --daemon` for full daemon help." << endl;
		return 0;
	}

	if (check_ssh == 1 || check_ssh == 0)
	{
		VASPMATE_SSH::SSH_Config config;
		if (!config.load_from_yaml(config_file.c_str()))
		{
			cerr << "[ERROR] Failed to load SSH config!" << endl;
			return -1;
		}
		auto session = make_shared<VASPMATE_SSH::SSH_Session>();
		try {
			session->connect(config);
			session->set_remote_path(config.remotepath());
		} catch (const exception& e) {
			cerr << "[ERROR] SSH Error: " << e.what() << endl;
			return -1;
		}
    	auto ops = make_shared<VASPMATE_SSH::SSH_operator>(session);
		try {	
			unique_ptr<Scheduler> sched_local;
			unique_ptr<Scheduler_ssh> sched_remote;
			string scheduler_local_type = _jobquery::JobQuery::detect_scheduler();
			string scheduler_remote_type = _jobquery::JobQuery::detect_scheduler(ops);
			if (scheduler_local_type == "Unknown" && ((check_start == 0 || check_start == 1) || (check_restart == 1)))
			{
				cout << "[Reminder] No SLURM, PBS, or LSF job management system detected; starting VASPMATE to run in the background!" << endl;
			}
			if (scheduler_remote_type == "Unknown" && ((check_start == 0 || check_start == 1) || (check_restart == 1)))
			{
				cerr << "[ERROR] The remote server does not have a supported SLURM, PBS, or LSF job management system!" << endl;
				return 0;
			}
			try {
				if (!(check_start == 0 || check_start == 1) && !VM_fileexist(db_file.c_str()))
				{
					cerr << "[ERROR] Database file does not exist. Please start a daemon process with -start first!" << endl;
					return -1;
				}				
				SQLite db(db_file);
				auto sched_local = create_scheduler(scheduler_local_type, db_file, VASPMATE_path);
				auto sched_remote = create_scheduler_ssh(scheduler_remote_type);
				Task_Manager_ssh manager(db, move(sched_local), move(sched_remote), ops, VASPMATE_path);
				if (check_start == 0 || check_start == 1)
				{
					CHECK_SUCCESS(manager.create_Job(job_name, user, type, db_file));
					Job job_polling = manager.get_Job(job_name);
					/*
					string command = VASPMATE_path + " --daemon " + job_name + " -db " + db_file + " -polling -ssh " + config_file + " -time " + to_string(polltime) + " -count " + to_string(waitcount); //VASPMATE --daemon hull -db test.db -polling -ssh config_file
					*/
					string command = VASPMATE_path + " --daemon " + job_name + " -db " + db_file + " -polling -ssh " + config_file;
					if (recovery_enabled)
						command += " -recover";
					command += " -time " + to_string(polltime) + " -count " + to_string(waitcount);
					Task_Monitor<Task_Manager_ssh> monitor(manager, job_polling);
					CHECK_SUCCESS(monitor.create_polling(script_file, command));
					CHECK_SUCCESS(manager.write_sdui(db_file, job_name));
					cout << "[OK] Job '" << job_name << "' created successfully, polling started!" << endl;
				}
				if (check_polling == 1)
				{
					Job job_polling = manager.get_Job(job_name);
					/* Task_Monitor<Task_Manager_ssh> monitor(manager, job_polling); */
					Task_Monitor<Task_Manager_ssh> monitor(manager, job_polling, recovery_enabled);
					CHECK_SUCCESS(monitor.start_polling(polltime, waitcount));
					monitor.wait();
					cout << "[OK] Polling started for job '" << job_name << "'!" << endl;
				}
				if (check_submit == 0 || check_submit == 1)
				{
					if (!manager.get_ssh_ops()->remote_file_exists_and_nonempty(task_submit_path))
					{
						cerr << "[ERROR] The target submission script does not exist or is empty!" << endl;
						return -1;
					}
					CHECK_SUCCESS(manager.create_Task_To_Job(job_name, user, "", task_submit_path, config_file));
					cout << "[OK] Task submitted to job '" << job_name << "'!" << endl;
				}
				if (check_add == 1)
				{
					task_submit_path = manager.get_Submit_Script_Path(task_id);
					CHECK_SUCCESS(manager.create_Task_To_Job(job_name, user, task_id, task_submit_path, config_file));
					cout << "[OK] Task '" << task_id << "' added to job '" << job_name << "'!" << endl;
				}
				if (check_remove == 1)
				{
					CHECK_SUCCESS(manager.remove_Task(job_name, remove_id));
				}
				if (check_delete == 1)
				{
					manager.delete_Task(delete_id);
					CHECK_SUCCESS(manager.remove_Task(job_name, delete_id));
				}
				if (check_state == 1)
				{
					CHECK_SUCCESS(manager.write_job(job_name));
					cout << "[OK] State of job '" << job_name << "' displayed!" << endl;
				}
				if (check_list == 1)
				{
					vector<Task> tasks = manager.get_Tasks_By_Job(job_name);
					CHECK_SUCCESS(manager.write_task(tasks));
					cout << "[OK] Tasks for job '" << job_name << "' listed!" << endl;
				}
				if (check_collect == 0 || check_collect == 1)
				{
					Job job_post = manager.get_Job(job_name);
					Task_Post_ssh post(manager, job_post, VASPMATE_path);
					CHECK_SUCCESS(post.collect_job(collect_file, config_file));
					cout << "[OK] Job '" << job_name << "' results collected!" << endl;
				}
				if (check_calculate == 1)
				{
					Job job_post = manager.get_Job(job_name);
					Task_Post_ssh post(manager, job_post, VASPMATE_path);
					string mode = string(argv[p_calculate + 1]);
					if (mode == "hull")
					{
						vector<double> ref_en;
						ref_en.reserve(argc - (p_calculate + 2));
						if (p_calculate > (argc - 5))
						{
							for (int i = p_calculate + 2; i < argc; i++)
							{
								if (VM_isnumb(argv[i]))
									ref_en.push_back(atof(argv[i]));
								else
									break;
							}
						}
						CHECK_SUCCESS(post.calculate_hull(ref_en));
						cout << "[OK] Job '" << job_name << "' hull results calculated!" << endl;
					}
					else if (mode == "elae")
					{
						CHECK_SUCCESS(post.calculate_elae());
						cout << "[OK] Job '" << job_name << "' elae results calculated!" << endl;
					}
					else if (mode == "elas")
					{
						CHECK_SUCCESS(post.calculate_elas());
						cout << "[OK] Job '" << job_name << "' elas results calculated!" << endl;
					}
				}
				else if (check_calculate == 0)
				{
					return -1;
				}
				if (check_stop == 1)
				{
					Job job_polling = manager.get_Job(job_name);
					if (job_polling.job_status != POLLING::Status::RUNNING &&
						job_polling.job_status != POLLING::Status::PENDING &&
						job_polling.job_status != POLLING::Status::SUBMITTED)
					{
						cerr << "[ERROR] Job '" << job_name 
							<< "' cannot be stopped (current status: " 
							<< Status_To_String(job_polling.job_status) << ")." << endl;
						return 0;
					}
					Task_Monitor<Task_Manager_ssh> monitor(manager, job_polling);
					CHECK_SUCCESS(monitor.stop_job());
					cout << "[OK] Job '" << job_name << "' stopped!" << endl;
				}
				if (check_restart == 1)
				{
					Job job_polling = manager.get_Job(job_name);
					if (job_polling.job_status == POLLING::Status::RUNNING ||
						job_polling.job_status == POLLING::Status::PENDING ||
						job_polling.job_status == POLLING::Status::SUBMITTED)
					{
						cerr << "[ERROR] Job '" << job_name
							<< "' is still running or pending, cannot restart." << endl;
						return 0;
					}
					Task_Monitor<Task_Manager_ssh> monitor(manager, job_polling);
					CHECK_SUCCESS(monitor.re_create_polling());
					cout << "[OK] Job '" << job_name << "' restarted!" << endl;
				}
				POLLING::Job job = manager.get_Job(job_name);
				CHECK_SUCCESS(manager.update_Job(job));
			} catch (const exception& e) {
				cerr << "[EXCEPTION] " << e.what() << endl;
				return -1;
		}
		} catch (const exception& e) {
			cerr << "[EXCEPTION] " << e.what() << endl;
			return -1;
		}
	}
	else
	{
		try {
			unique_ptr<Scheduler> scheduler_ptr;
			string scheduler_type = _jobquery::JobQuery::detect_scheduler();
			if (scheduler_type == "Unknown" && ((check_start == 0 || check_start == 1) || (check_restart == 1)))
			{
				cerr << "[ERROR] No supported job scheduler detected (SLURM / PBS / LSF)." << endl;
    			cerr << "[Reminder] For your safety, we do not recommend polling tasks directly on the local machine." << endl;
				cerr << "[Reminder] Please use -ssh <config.yaml> to connect to a remote HPC." << endl;
				string config_file_local = "./" + job_name + "_ssh.yaml";
				ofstream out_file(config_file_local);
				out_file << R"(#ssh
connection:
host: your_host
port: 22
username: 'your_user'
password: 'your_password'
timeout: 30
directories:
local: ''
remote: ''
authentication:
key_path: ''
passphrase: ''
advanced:
compression: true
log_level: warning
#login_script:
#  rules:
#  - expect: ''
#    send: ''
#  - expect: ''
#    send: ''
#  script: '')";
				out_file.close();
				cout << "[Reminder] SSH config file generated: " << config_file_local << endl;
				return 0;
			}
			try {
				if (!(check_start == 0 || check_start == 1) && !VM_fileexist(db_file.c_str()))
				{
					cerr << "[ERROR] Database file does not exist. Please start a daemon process with -start first!" << endl;
					return -1;
				}
				SQLite db(db_file);
				auto scheduler_ptr = create_scheduler(scheduler_type, db_file);
				Task_Manager manager(db, move(scheduler_ptr), VASPMATE_path);
				if (check_start == 0 || check_start == 1)
				{
					CHECK_SUCCESS(manager.create_Job(job_name, user, type, db_file));
					Job job_polling = manager.get_Job(job_name);
					/*
					string command = VASPMATE_path + " --daemon " + job_name + " -db " + db_file + " -polling" + " -time " + to_string(polltime) + " -count " + to_string(waitcount); //VASPMATE --daemon hull -db test.db -polling
					*/
					string command = VASPMATE_path + " --daemon " + job_name + " -db " + db_file + " -polling";
					if (recovery_enabled)
						command += " -recover";
					command += " -time " + to_string(polltime) + " -count " + to_string(waitcount);
					Task_Monitor<Task_Manager> monitor(manager, job_polling);
					CHECK_SUCCESS(monitor.create_polling(script_file, command));
					CHECK_SUCCESS(manager.write_sdui(db_file, job_name));
					cout << "[OK] Job '" << job_name << "' created successfully, polling started!" << endl;
				}
				if (check_polling == 1)
				{
					Job job_polling = manager.get_Job(job_name);
					/* Task_Monitor<Task_Manager> monitor(manager, job_polling); */
					Task_Monitor<Task_Manager> monitor(manager, job_polling, recovery_enabled);
					CHECK_SUCCESS(monitor.start_polling(polltime, waitcount));
					monitor.wait();
					cout << "[OK] Polling started for job '" << job_name << "'!" << endl;
				}
				if (check_submit == 0 || check_submit == 1)
				{
					if (!VM_fileexist(task_submit_path.c_str()))
					{
						cerr << "[ERROR] The target submission script does not exist or is empty!" << endl;
						return -1;
					}
					CHECK_SUCCESS(manager.create_Task_To_Job(job_name, user, "", task_submit_path, config_file));
					cout << "[OK] Task submitted to job '" << job_name << "'!" << endl;
				}

				if (check_add == 1)
{
    task_submit_path = manager.get_Submit_Script_Path(task_id);

    if (task_submit_path.empty() ||
        task_submit_path.rfind("-ERR_", 0) == 0)
    {
        cerr << "[ERROR] Cannot determine PBS submission script path for "
             << task_id << ": " << task_submit_path << endl;
        return -1;
    }

    CHECK_SUCCESS(manager.create_Task_To_Job(
        job_name, user, task_id, task_submit_path, config_file));

    cout << "[OK] Task '" << task_id
         << "' added to job '" << job_name << "'!" << endl;
}
				if (check_remove == 1)
				{
					CHECK_SUCCESS(manager.remove_Task(job_name, remove_id));
				}
				if (check_delete == 1)
				{
					manager.delete_Task(delete_id);
					CHECK_SUCCESS(manager.remove_Task(job_name, delete_id));
				}
				if (check_state == 1)
				{
					CHECK_SUCCESS(manager.write_job(job_name));
					cout << "[OK] State of job '" << job_name << "' displayed!" << endl;
				}
				if (check_list == 1)
				{
					vector<Task> tasks = manager.get_Tasks_By_Job(job_name);
					CHECK_SUCCESS(manager.write_task(tasks));
					cout << "[OK] Tasks for job '" << job_name << "' listed!" << endl;
				}
				if (check_collect == 0 || check_collect == 1)
				{
					Job job_post = manager.get_Job(job_name);
					Task_Post post(manager, job_post, VASPMATE_path);
					CHECK_SUCCESS(post.collect_job(collect_file, config_file));
					cout << "[OK] Job '" << job_name << "' results collected!" << endl;
				}
				if (check_calculate == 1)
				{
					Job job_post = manager.get_Job(job_name);
					Task_Post post(manager, job_post, VASPMATE_path);
					string mode = string(argv[p_calculate + 1]);
					if (mode == "hull")
					{
						vector<double> ref_en;
						ref_en.reserve(argc - (p_calculate + 2));
						if (p_calculate > (argc - 4))
						{
							for (int i = p_calculate + 2; i < argc; i++)
							{
								if (VM_isnumb(argv[i]))
									ref_en.push_back(atof(argv[i]));
								else
									break;
							}
						}
						CHECK_SUCCESS(post.calculate_hull(ref_en));
						cout << "[OK] Job '" << job_name << "' hull results calculated!" << endl;
					}
					else if (mode == "elae")
					{
						CHECK_SUCCESS(post.calculate_elae());
						cout << "[OK] Job '" << job_name << "' elae results calculated!" << endl;
					}
					else if (mode == "elas")
					{
						CHECK_SUCCESS(post.calculate_elas());
						cout << "[OK] Job '" << job_name << "' elas results calculated!" << endl;
					}
				}
				else if  (check_calculate == 0)
				{
					return -1;
				}
				if (check_stop == 1)
				{
					Job job_polling = manager.get_Job(job_name);
					if (job_polling.job_status != POLLING::Status::RUNNING &&
						job_polling.job_status != POLLING::Status::PENDING &&
						job_polling.job_status != POLLING::Status::SUBMITTED)
					{
						cerr << "[ERROR] Job '" << job_name 
							<< "' cannot be stopped (current status: " 
							<< Status_To_String(job_polling.job_status) << ")." << endl;
						return 0;
					}
					Task_Monitor<Task_Manager> monitor(manager, job_polling);
					CHECK_SUCCESS(monitor.stop_job());
					cout << "[OK] Job '" << job_name << "' stopped!" << endl;
				}
				if (check_restart == 1)
				{
					Job job_polling = manager.get_Job(job_name);
					if (job_polling.job_status == POLLING::Status::RUNNING ||
						job_polling.job_status == POLLING::Status::PENDING ||
						job_polling.job_status == POLLING::Status::SUBMITTED)
					{
						cerr << "[ERROR] Job '" << job_name
							<< "' is still running or pending, cannot restart." << endl;
						return 0;
					}
					Task_Monitor<Task_Manager> monitor(manager, job_polling);
					CHECK_SUCCESS(monitor.re_create_polling());
					cout << "[OK] Job '" << job_name << "' restarted!" << endl;
				}
				POLLING::Job job = manager.get_Job(job_name);
				CHECK_SUCCESS(manager.update_Job(job));
			} catch (const exception& e) {
				cerr << "[EXCEPTION] " << e.what() << endl;
				return -1;
		}
		} catch (const exception& e) {
			cerr << "[EXCEPTION] " << e.what() << endl;
			return -1;
		}
	}
	return 0;
}
