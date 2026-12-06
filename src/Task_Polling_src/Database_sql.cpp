#include "../../include/Task_Polling_include/Database.h"

const char POLLING::db_Tasks_head[] = 
    "ID INTEGER PRIMARY KEY AUTOINCREMENT," \
    "job_name INTEGER NOT NULL," \
    "task_id TEXT DEFAULT NULL," \
    "task_status TEXT DEFAULT NULL," \
    "task_script TEXT DEFAULT NULL," \
    "task_submit_path TEXT DEFAULT NULL," \
    "task_created_time TEXT DEFAULT NULL," \
    "task_updated_time TEXT DEFAULT NULL," \
    "task_user TEXT DEFAULT NULL," \
    "task_convergence TEXT DEFAULT NULL," \
    "task_ssh_file TEXT DEFAULT NULL," \
    "task_UUID TEXT DEFAULT NULL," \
    "PATH VARCHAR DEFAULT NULL," \
    "NAME VARCHAR DEFAULT NULL, " \
    "FOREIGN KEY (job_name) REFERENCES jobs_list(job_name)";

const char POLLING::db_Jobs_head[] = 
    "ID INTEGER PRIMARY KEY AUTOINCREMENT," \
    "job_name TEXT KEY," \
    "job_id TEXT KEY," \
    "job_status TEXT DEFAULT NULL," \
    "job_total_tasks INTEGER DEFAULT 0," \
    "job_completed_tasks INTEGER DEFAULT 0," \
    "job_created_time TEXT DEFAULT NULL," \
    "job_updated_time TEXT DEFAULT NULL," \
    "job_script TEXT DEFAULT NULL," \
    "job_submit_path TEXT DEFAULT NULL," \
    "job_user TEXT DEFAULT NULL," \
    "job_folder TEXT DEFAULT NULL," \
    "job_type TEXT DEFAULT NULL," \
    "PATH VARCHAR DEFAULT NULL," \
    "NAME VARCHAR DEFAULT NULL";

extern const char POLLING::db_Jobs_column[] = "job_name,job_id,job_status,job_total_tasks,job_completed_tasks,job_created_time,job_updated_time,job_script,job_submit_path,job_user,job_folder,job_type";
extern const char POLLING::db_Tasks_column[] = "job_name,task_id,task_status,task_script,task_submit_path,task_created_time,task_updated_time,task_user,task_convergence,task_ssh_file,task_UUID,PATH,NAME";

vector<pair<string, string>> POLLING::job_field_map(const Job& job)
{
    return
    {
        {"job_name", job.job_name},
        {"job_id", job.job_id},
        {"job_status", Status_To_String(job.job_status)},
        {"job_total_tasks", to_string(job.job_total_tasks)},
        {"job_completed_tasks", to_string(job.job_completed_tasks)},
        {"job_created_time", job.job_created_time},
        {"job_updated_time", job.job_updated_time},
        {"job_script", POLLING::SQLite::standard_content(job.job_script)},
        {"job_submit_path", job.job_submit_path},
        {"job_user", job.job_user},
        {"job_folder", job.job_folder},
        {"job_type", job.job_type},
    };
}

vector<pair<string, string>> POLLING::task_field_map(const Task& task)
{
    return 
    {
        {"job_name", task.job_name},
        {"task_id", task.task_id},
        {"task_status", Status_To_String(task.task_status)},
        {"task_script", POLLING::SQLite::standard_content(task.task_script)},
        {"task_submit_path", task.task_submit_path},
        {"task_created_time", task.task_created_time},
        {"task_updated_time", task.task_updated_time},
        {"task_convergence", Convergence_To_String(task.task_convergence)},
        {"task_ssh_file", task.task_ssh_file},
        {"task_user", task.task_user},
        {"task_UUID", task.task_UUID},
        {"PATH", task.SDaMD_PATH},
        {"NAME", task.SDaMD_NAME}
    };
}

POLLING::SQLite::SQLite(const string& db_path)
{
    db = new sqlite3*(nullptr);
    int err_open = VMdb::open_database(db, db_path.c_str());
    if(err_open != 0 || *db == nullptr) 
    {
        const char* errMsg = *db ? sqlite3_errmsg(*db) : "Database open failed";
        if (*db) 
        {
            sqlite3_close(*db);
            *db = nullptr;
        }
        delete db;
        db = nullptr;
        throw runtime_error(string("Failed to open database at ") + db_path + ": " + errMsg);
    }
    /*int err_creat_job = VMdb::create_table(db, "jobs_list", db_Jobs_head);
    if(err_creat_job != 0) 
    {
        const char* errMsg = sqlite3_errmsg(*db);
        sqlite3_close(*db);
        *db = nullptr;
        delete db;
        db = nullptr;
        throw runtime_error("Failed to create jobs_list table: " + string(errMsg ? errMsg : "Unknown error"));
    }*/
}

POLLING::SQLite::~SQLite()
{
    if(db) 
    {
        if(*db) 
        {
            sqlite3_db_release_memory(*db);
            sqlite3_close(*db);
            *db = nullptr;
        }
        delete db;
        db = nullptr;
    }
}

POLLING::SQLite::SQLite(SQLite&& other) noexcept : db(other.db)
{
    other.db = nullptr;
}

POLLING::SQLite& POLLING::SQLite::operator=(SQLite&& other) noexcept
{
    if(this != &other) 
    {
        if(db) 
        {
            if(*db) sqlite3_close(*db);
            delete db;
        }
        db = other.db;
        other.db = nullptr;
    }
    return *this;
}

int POLLING::SQLite::add_Job(const Job& job)
{
    if(!db || !*db)
        throw runtime_error("add_Job: Database connection is invalid");
    auto field_map = job_field_map(job);
    vector<string> values;
    values.reserve(field_map.size());
    for (const auto& field : field_map)
        values.push_back(field.second);
    int db_return = VMdb::create_table(db, "jobs_list", POLLING::db_Jobs_head);
    db_return = VMdb::insert_data_no_print(db, "jobs_list", POLLING::db_Jobs_column, values);
    db_return = VMdb::create_table(db, job.job_name.c_str(), POLLING::db_Tasks_head);
    return db_return;
}

POLLING::Job POLLING::SQLite::get_Job(const string& job_name)
{
    if(!db || !*db)
        throw runtime_error("get_Job: Database connection is invalid");
    POLLING::Job job;
    job.job_name = job_name;
    job.job_id = VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_id");
    try {
        job.job_status = String_To_Status(VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_status"));
        job.job_total_tasks = stoi(VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_total_tasks"));
        job.job_completed_tasks = stoi(VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_completed_tasks"));
    } catch(const exception& e) {
        throw runtime_error("get_Job: Invalid number format - " + string(e.what()));
    }
    job.job_created_time = VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_created_time");
    job.job_updated_time = VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_updated_time");
    job.job_script = VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_script");
    job.job_submit_path = VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_submit_path");
    job.job_user = VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_user");
    job.job_folder = VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_folder");
    job.job_type = VMdb::get_column_value_by_condition(db, "jobs_list", "job_name", job_name.c_str(), "job_type");
    return job;
}

int POLLING::SQLite::update_Job(const Job& job)
{
    if(!db || !*db)
        throw runtime_error("update_Job: Database connection is invalid");
    string update_fields;
    auto field_map = job_field_map(job);
    for (const auto& field_entry : field_map)
    {
        if (!update_fields.empty()) update_fields += ", ";
        update_fields += "'" + field_entry.first + "' = '" + field_entry.second + "'";
    }
    string condition = "job_name='" + job.job_name + "'";
    return VMdb::update_table_no_print(db, "jobs_list", update_fields.c_str(), condition.c_str());
}

int POLLING::SQLite::add_Task(const string& job_name, const Task& task)
{
    if(!db || !*db)
        throw runtime_error("add_Task: Database connection is invalid");
    auto field_map = task_field_map(task);
    vector<string> fields;
    vector<string> values;
    for (const auto& field_entry : field_map) 
    {
        fields.push_back(field_entry.first);
        values.push_back(field_entry.second);
    }
    string columns;
    for (size_t i = 0; i < fields.size(); i++)
    {
        if (i > 0) columns += ",";
            columns += fields[i];
    }
    return VMdb::insert_data(db, job_name.c_str(), columns.c_str(), values);
}

int POLLING::SQLite::remove_Task(const string& job_name, const string& task_id)
{
    if(!db || !*db)
        throw runtime_error("remove_Task: Database connection is invalid");
    string columns = "task_id=" + task_id;
    return VMdb::delete_data(db, job_name.c_str(), columns.c_str());
}

int POLLING::SQLite::update_Task(const string& job_name, const Task& task)
{
    if(!db || !*db)
        throw runtime_error("update_Task: Database connection is invalid");
    auto field_map = task_field_map(task);
    string update_fields;
    for (const auto& field_entry : field_map)
    {
        if (!update_fields.empty())
            update_fields += ", ";
        update_fields += "'" + field_entry.first + "' = '" + field_entry.second + "'";
    }
    string condition = "task_UUID='" + task.task_UUID + "'";
    return VMdb::update_table_no_print(db, job_name.c_str(), update_fields.c_str(), condition.c_str());
}

POLLING::Task POLLING::SQLite::get_Task(const string& job_name, const string& uuid)
{
    if(!db || !*db)
        throw runtime_error("get_Task: Database connection is invalid");
    POLLING::Task task;
    task.job_name = job_name;
    task.task_UUID = uuid;
    try {
        task.task_status = String_To_Status(VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "task_status"));
    } catch(const exception& e) {
        throw runtime_error("get_Task: Invalid number format - " + string(e.what()));
    }
    task.task_created_time = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "task_created_time");
    task.task_updated_time = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "task_updated_time");
    task.task_id = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "task_id");
    task.task_script = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "task_script");
    task.task_submit_path = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "task_submit_path");
    task.task_user = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "task_user");
    task.task_ssh_file = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "task_ssh_file");
    task.task_convergence = String_To_Convergence(VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "task_convergence"));
    task.SDaMD_PATH = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "PATH");
    task.SDaMD_NAME = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_UUID", uuid.c_str(), "NAME");
    return task;
}

POLLING::Task POLLING::SQLite::get_Task_By_id(const string& job_name, const string& task_id)
{
    if(!db || !*db)
        throw runtime_error("get_Task: Database connection is invalid");
    POLLING::Task task;
    task.job_name = job_name;
    task.task_id = task_id;
    try {
        task.task_status = String_To_Status(VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "task_status"));
    } catch(const exception& e) {
        throw runtime_error("get_Task: Invalid number format - " + string(e.what()));
    }
    task.task_UUID = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "task_UUID");
    task.task_created_time = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "task_created_time");
    task.task_updated_time = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "task_updated_time");
    task.task_script = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "task_script");
    task.task_submit_path = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "task_submit_path");
    task.task_user = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "task_user");
    task.task_ssh_file = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "task_ssh_file");
    task.task_convergence = String_To_Convergence(VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "task_convergence"));
    task.SDaMD_PATH = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "PATH");
    task.SDaMD_NAME = VMdb::get_column_value_by_condition(db, job_name.c_str(), "task_id", task_id.c_str(), "NAME");
    return task;
}

vector<POLLING::Task> POLLING::SQLite::get_Tasks_By_Job(const string& job_name)
{
    if(!db || !*db)
        throw runtime_error("get_Tasks_By_Job: Database connection is invalid");
    vector<Task> tasks;
    vector<string> uuids = VMdb::get_all_in_column(db, job_name.c_str(), "task_UUID");
    for (const string& uuid : uuids)
    {
        try {
            POLLING::Task task = get_Task(job_name, uuid);
            tasks.push_back(task);
        } catch(const exception& e) {
            cerr << "Error getting task " << uuid << ": " << e.what() << endl;
        }
    }
    return tasks;
}

string POLLING::SQLite::standard_content(const string& input)
{
    string output;
    for (char c : input) 
    {
        if (c == '\'') 
        {
            output += "''";
        } 
        else 
        {
            output += c;
        }
    }
    return output;
}