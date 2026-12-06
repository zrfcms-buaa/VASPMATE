#pragma once
#ifndef _Task_Polling_db_
#define _Task_Polling_db_

#include <vector>
#include <stdexcept>
#include "Task.h"
using namespace std;

namespace POLLING
{
    class Database 
    {
        public:
            virtual ~Database() = default;
            
            virtual int add_Job(const Job& job) = 0;
            virtual Job get_Job(const string& job_name) = 0;
            virtual int update_Job(const Job& job) = 0;
            
            virtual int add_Task(const string& job_name, const Task& task) = 0;
            virtual int remove_Task(const string& job_name, const string& task_id) = 0;
            virtual int update_Task(const string& job_name, const Task& task) = 0;
            virtual Task get_Task(const string& job_name, const string& uuid) = 0;
            virtual Task get_Task_By_id(const string& job_name, const string& task_id) =0;
            virtual vector<Task> get_Tasks_By_Job(const string& job_name) = 0;
    };
}

#include"../VASPMATE_include/sqlitedb.h"
namespace POLLING
{
    extern const char db_Jobs_head[];
    extern const char db_Jobs_column[];

    extern const char db_Tasks_head[];
    extern const char db_Tasks_column[];

    vector<pair<string, string>> job_field_map(const Job& job);
    vector<pair<string, string>> task_field_map(const Task& job);

    class SQLite : public Database
    {
        public:
            explicit SQLite(const string& db_path);
            SQLite(const SQLite&) = delete;
            SQLite& operator=(const SQLite&) = delete;
            SQLite(SQLite&& other) noexcept;
            SQLite& operator=(SQLite&& other) noexcept;
            ~SQLite() override;
            int add_Job(const Job& job) override;
            Job get_Job(const string& job_name) override;
            int update_Job(const Job& job) override;
            int add_Task(const string& job_name, const Task& task) override;
            int remove_Task(const string& job_name, const string& task_id) override;
            int update_Task(const string& job_name, const Task& task) override;
            Task get_Task(const string& job_name, const string& uuid) override;
            Task get_Task_By_id(const string& job_name, const string& task_id) override;
            vector<Task> get_Tasks_By_Job(const string& job_name) override;
            static string standard_content(const string& input);
        private:
            sqlite3** db;
    };
};

#endif