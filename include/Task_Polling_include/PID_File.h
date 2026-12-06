#pragma once
#ifndef _Task_Polling_PID_
#define _Task_Polling_PID_

#include <string>
#include <fstream>
#include <unistd.h>
#include <sys/stat.h>
#include <cstdlib>
#include <sstream>
#include <iostream>
#include <vector>
#include <sys/types.h>
#include <signal.h>
using namespace std;

namespace POLLING
{
    class PIDFile
    {
        public:
            explicit PIDFile(const string& projectName) 
                : file_path(getAbsolutePath("VASPMATE_" + projectName + ".pid")), db_path(getAbsolutePath("VASPMATE_" + projectName + ".db")) {}
            bool pid_create();
            bool pid_remove() const;
            pid_t read_PID() const;
            string read_Db_Path() const;
            bool isRunning() const;
            string getAbsolutePath(const string& path);

            const string& get_Db_Path() const { return db_path; }
            const pid_t get_PID() const { return pid_number; }
        private:
            string file_path;
            string db_path;
            pid_t pid_number = 0;
    };
};

#endif