#pragma once
#ifndef _Task_Polling_POST_
#define _Task_Polling_POST_
#define _POSIX_C_SOURCE 2
#include <fstream>
#include "Database.h"
#include "Scheduler.h"
#include "UUID.h"
#include "Task.h"
#include "POLLING_tool.h"
#include "Task_Manager.h"
#include "../../include/VASPMATE_include/RaW4db.h"
#include "../../include/VASPMATE_include/enth.h"
#include "../../include/VASPMATE_include/spa_plot.h"
using namespace std;

namespace POLLING
{
    class Task_Post
    {
        public:
            Task_Post(const Task_Manager& manager, const Job& job, const string VASPMATE_path) : manager(manager), job(job), VASPMATE_path(VASPMATE_path){};
            int collect_job(const string& collect_file, const string& scheduler_type);
            int calculate_hull(vector<double> ref_en);
            int calculate_elae();
            int calculate_elas();

        private:
            const Task_Manager& manager;
            const Job& job;
            const string VASPMATE_path;
    };

    class Task_Post_ssh
    {
        public:
            Task_Post_ssh(const Task_Manager_ssh& manager, const Job& job, const string VASPMATE_path) : manager(manager), job(job), VASPMATE_path(VASPMATE_path){};
            int collect_job(const string& collect_file, const string& ssh_file);
            int calculate_hull(vector<double> ref_en);
            int calculate_elae();
            int calculate_elas();

        private:
            const Task_Manager_ssh& manager;
            const Job& job;
            const string VASPMATE_path;
    };
}

#endif