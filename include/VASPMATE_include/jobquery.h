#pragma once
#ifndef _jobquery_
#define _jobquery_

#include<stdio.h>
#include<stdlib.h>
#include<string>
#include<vector>
#include<unistd.h>
#if defined(_WIN32) || defined(__MINGW32__)
    #include <process.h> 
#else
    #include <sys/wait.h>
#endif
#include<map>
#include<algorithm>
#include<dirent.h>
#include<regex>
#include<algorithm>
#include"tools.h"
#include "../../include/ssh_include/operator.h"

using namespace std;

enum JobScheduler {SLURM, QPBS, LSF, UNKNOWN};

namespace _jobquery
{
    typedef struct JobInfo {
        JobScheduler scheduler;
        string ID;
        string Name;
        //string Type;
        string Status;
        string Start_Time;
        string User;
        string Path;
        string Error;
        map<string, string> details;
        //void print(ostream& os) const;
        string scheduler_name() const
        {
            switch(scheduler) 
            {
                case SLURM: return "Slurm";
                case QPBS: return "QPBS";
                case LSF: return "LSF";
                default: return "Unknown";
            }
        }
    } JobInfo;
    
    class JobQuery
    { 
        public:
            // read from slurm
            JobInfo query_slurm(const string& jobid);
            // read from qpbs
            JobInfo query_qpbs(const string& jobid);
            // read from lsf
            JobInfo query_lsf(const string& jobid);
            int operator_job_query(int argc, char* argv[]);
            static string detect_scheduler(); //Scheduler include
            static string detect_scheduler(shared_ptr<VASPMATE_SSH::SSH_operator> ssh_op); //Scheduler include ssh
            static string detect_jobid(); //Scheduler include
            int write_job_query(JobInfo job, const char *query_data);
            vector<JobInfo> query_all_jobs(const string& scheduler); //Scheduler include
            int write_all_jobs(const vector<JobInfo>& jobs, const char* filename);
        private:
            static pair<string, int> execute_command(const vector<string>& args);
            vector<string> split(const string& s, char delim);
            string trim(const string &s);
            bool validate_jobid(const string& id);
    };
}
#endif