#pragma once
#ifndef _POCO_CMD_
#define _POCO_CMD_
#define _POSIX_C_SOURCE 200809L
#include <setjmp.h>
#include <signal.h>
#include <Poco/Task.h>
#include <string>
#include <atomic>
#include <sys/types.h>


#if defined(_WIN32) || defined(__MINGW32__)
    #include <tlhelp32.h>
#endif

#ifdef __CYGWIN__
#include <windows.h>
#include <tlhelp32.h>
#include <functional>
#endif

using namespace std;

namespace VM_POCO
{
    class CommandTask : public Poco::Task
    {
    public:
        CommandTask(const string& command, const string& logFile, const string& pidFile);
        void runTask() override;
        void cancel() override;

    private:
        string _command;
        string _pidFile;
        string _logFile;
        pid_t _processId;
        atomic<bool> _cancelled;
        void log(const string& msg);
    };

    class ScriptTask : public Poco::Task
    {
    public:
        ScriptTask(const string& script, const string& logFile, const string& pidFile);
        void runTask() override;
        void cancel() override;

    private:
        string _script;
        string _pidFile;
        string _logFile;
        pid_t _processId;
        atomic<bool> _cancelled;
        void log(const string& msg);
    };

#ifdef __CYGWIN__
void killProcessTree(DWORD pid);
#else
void killProcessTree(pid_t pid);
#endif

}

#endif