#define _POSIX_C_SOURCE 200809L

#if defined(_WIN32) || defined(__MINGW32__)
    #include <windows.h>
#else
    #include <signal.h>
#endif
#include <setjmp.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#if defined(_WIN32) || defined(__MINGW32__)
    #include <process.h> 
#else
    #include <sys/wait.h>
#endif
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <climits> // PATH_MAX
#include <fstream>

#include <Poco/Thread.h>
#include <Poco/Util/ServerApplication.h>
#include <Poco/Util/OptionSet.h>
#include <Poco/TaskManager.h>
#include <Poco/DateTimeFormatter.h>
#include <Poco/Process.h>
#include <Poco/Timestamp.h>
#include <Poco/Mutex.h>
#include <Poco/File.h>

#if defined(__CYGWIN__) || defined(_WIN32) || defined(__MINGW32__)
#include <windows.h>
#include <tlhelp32.h>
#include <functional>
#include <psapi.h>
#endif

#include "../../include/poco_include/MyServerApp.h"
#include "../../include/poco_include/DaemonUtils.h"
#include "../../include/poco_include/PidFile.h"
#include "../../include/poco_include/SignalHandler.h"
#include "../../include/poco_include/command.h"
#include "../../include/Task_Polling_include/POLLING_tool.h"

using namespace Poco::Util;
using namespace std;

namespace {
    Poco::Mutex logMutex;
}

#if defined(__CYGWIN__) || defined(_WIN32) || defined(__MINGW32__)
void killProcessTreeWindows(DWORD pid)
{
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32 pe;
    pe.dwSize = sizeof(PROCESSENTRY32);
    if (Process32First(hSnapshot, &pe))
    {
        do
        {
            if (pe.th32ParentProcessID == pid)
                killProcessTreeWindows(pe.th32ProcessID);
        } while (Process32Next(hSnapshot, &pe));
    }
    CloseHandle(hSnapshot);
    hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) return;
    HANDLE hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (hProcess)
    {
        TerminateProcess(hProcess, 1);
        CloseHandle(hProcess);
    }
    CloseHandle(hSnapshot);
}

vector<DWORD> getChildProcesses(DWORD parentPid)
{
    vector<DWORD> childPids;
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) return childPids;
    PROCESSENTRY32 pe;
    pe.dwSize = sizeof(PROCESSENTRY32);
    if (Process32First(hSnapshot, &pe))
    {
        do
        {
            if (pe.th32ParentProcessID == parentPid)
                childPids.push_back(pe.th32ProcessID);
        } while (Process32Next(hSnapshot, &pe));
    }
    CloseHandle(hSnapshot);
    return childPids;
}

void terminateProcessTreeCompletely(DWORD pid)
{
    vector<DWORD> childPids = getChildProcesses(pid);
    for (DWORD childPid : childPids)
        terminateProcessTreeCompletely(childPid);
    HANDLE hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (hProcess)
    {
        TerminateProcess(hProcess, 1);
        CloseHandle(hProcess);
    }
    childPids = getChildProcesses(pid);
    for (DWORD childPid : childPids)
    {
        HANDLE hChildProcess = OpenProcess(PROCESS_TERMINATE, FALSE, childPid);
        if (hChildProcess)
        {
            TerminateProcess(hChildProcess, 1);
            CloseHandle(hChildProcess);
        }
    }
}
#endif

void MyServerApp::defineOptions(OptionSet& options)
{
    ServerApplication::defineOptions(options);
    options.addOption(
        Option("poco", "", "Enable poco mode (no-op)")
            .required(false)
            .repeatable(false)
            .callback(OptionCallback<MyServerApp>(this, &MyServerApp::handlePoco)));
    options.addOption(
        Option("run", "run", "Run a command in background")
            .required(false)
            .repeatable(false)
            .argument("cmd")
            .callback(OptionCallback<MyServerApp>(this, &MyServerApp::handleRun)));
    options.addOption(
        Option("stop", "stop", "Stop daemon by PID")
            .required(false)
            .repeatable(false)
            .argument("pid")
            .callback(OptionCallback<MyServerApp>(this, &MyServerApp::handleStop)));
    options.addOption(
        Option("script", "script", "Run a script in background")
            .required(false)
            .repeatable(false)
            .argument("path")
            .callback(OptionCallback<MyServerApp>(this, &MyServerApp::handleScript)));
}

void MyServerApp::initialize(Application& self)
{
    ServerApplication::initialize(self);
    char cwd[PATH_MAX];
    if (::getcwd(cwd, sizeof(cwd)))
        _currentDir = cwd;
    else
        _currentDir = ".";
    _pidFile = _currentDir + "/";
    _logFile = _currentDir + "/";
}

void MyServerApp::logToFile(const string& msg)
{
    Poco::Mutex::ScopedLock lock(logMutex);
    cout << Poco::DateTimeFormatter::format(Poco::DateTime(), "%Y-%m-%d %H:%M:%S")
         << " [MAIN] - " << msg << endl;
    cout.flush();
}

int MyServerApp::main(const vector<string>& args)
{
    if (_stopRequested) {
        logToFile("Stop requested for PID: " + to_string(_stopPid));
        return stopByPid(_stopPid);
    }
    
    if (_command.empty() && _script.empty())
    {
        cerr << "No command or script specified." << endl;
        return Application::EXIT_USAGE;
    }
    
    Poco::Timestamp now;
    string timestamp = Poco::DateTimeFormatter::format(now, "%Y%m%d%H%M%S%f");
    timestamp.erase(remove_if(timestamp.begin(), timestamp.end(), ::isspace), timestamp.end());
    cout << timestamp << endl;
    _pidFile = _pidFile + timestamp + ".pid";
    _logFile = _logFile + timestamp + ".log";
    
    // daemonize (platform-dependent inside VM_POCO::daemonize)
    VM_POCO::daemonize(_logFile);
    pid_t daemonPid = 0;
#if defined(__CYGWIN__) || defined(_WIN32) || defined(__MINGW32__)
    daemonPid = static_cast<pid_t>(GetCurrentProcessId()); // use Windows API under Cygwin
#else
    daemonPid = getpid(); // Unix-like
#endif
    
    // write PID file
    VM_POCO::writePid(_pidFile, daemonPid);
    VM_POCO::setup();
    
    logToFile("Daemon started with PID: " + to_string(daemonPid));
    logToFile("Log file: " + _logFile);
    logToFile("PID file: " + _pidFile);
    
    Poco::TaskManager tm;
    if (!_command.empty())
    {
        logToFile("Starting command task: " + _command);
        tm.start(new VM_POCO::CommandTask(_command, _logFile, _pidFile));
    }
    else if (!_script.empty())
    {
        logToFile("Starting script task: " + _script);
        tm.start(new VM_POCO::ScriptTask(_script, _logFile, _pidFile));
    }
    
    Poco::Thread::sleep(1000);
    if (tm.count() == 0)
    {
        logToFile("Failed to start task, terminating");
        return Application::EXIT_SOFTWARE;
    }
    
    waitForTerminationRequest();
    logToFile("Termination request received");
    
    if (tm.count() > 0)
    {
        logToFile("Shutdown signal received, stopping tasks...");
        tm.cancelAll();
        Poco::Timestamp start;
        while (tm.count() > 0 && start.elapsed() < 5000000)
        {
            Poco::Thread::sleep(200);
        }
        if (tm.count() > 0)
        {
            logToFile("Tasks did not respond to cancellation, forcing termination");
        }
    }
    tm.joinAll();
    logToFile("All tasks have been stopped");
    try {
        VM_POCO::removePid(_pidFile);
        logToFile("PID file removed: " + _pidFile);
    } catch (const exception& e) {
        logToFile("Error removing PID file: " + string(e.what()));
    }
    
    logToFile("Daemon exiting");
    return Application::EXIT_OK;
}

void MyServerApp::handlePoco(const string& name, const string& value)
{
    // no-op: just accept --poco so it's not "unknown option"
}

void MyServerApp::handleRun(const string&, const string& value)
{
    _command = value;
}

void MyServerApp::handleStop(const string&, const string& value)
{
    try {
        string pid_file = "./" + value + ".pid";
        _stoppidFile = pid_file;
        ifstream pidFile(pid_file);
        if (!pidFile.is_open())
        {
            cerr << "Cannot open PID file: " << value << endl;
            return;
        }
        string pidStr;
        if (!getline(pidFile, pidStr))
        {
            cerr << "Failed to read PID from file: " << value << endl;
            return;
        }
        // stoi is fine; cast to pid_t
        _stopPid = static_cast<pid_t>(stoi(pidStr));
        _stopRequested = true;
    } catch (const exception& e) {
        cerr << "Error processing PID file: " << e.what() << endl;
    }
}

void MyServerApp::handleScript(const string&, const string& value)
{
    _script = POLLING::make_absolute_path(value);
}

int MyServerApp::stopByPid(pid_t pid)
{
    if (pid <= 0)
    {
        cerr << "Invalid PID" << endl;
        return -1;
    }
    
    logToFile("Attempting to stop PID: " + to_string(pid));
    
#if defined(__CYGWIN__) || defined(_WIN32) || defined(__MINGW32__)
    logToFile("Terminating process tree for PID: " + to_string(pid));
    terminateProcessTreeCompletely(static_cast<DWORD>(pid));
    logToFile("Process tree terminated completely");
    
    if (!_stoppidFile.empty())
    {
        if (remove(_stoppidFile.c_str()) == 0)
            logToFile("PID file removed: " + _stoppidFile);
        else
            logToFile("Failed to remove PID file: " + _stoppidFile);
    }
    return 0;
#else
    logToFile("Sending SIGTERM to process group " + to_string(pid));
    if (kill(pid, SIGTERM) != 0)
    {
        perror("kill");
        logToFile("Error sending SIGTERM: " + string(strerror(errno)));
        return -1;
    }
    
    for (int i = 0; i < 50; ++i)
    {
        if (kill(pid, 0) != 0)
        {
            logToFile("Process " + to_string(pid) + " terminated");
            if (!_stoppidFile.empty())
            {
                if (remove(_stoppidFile.c_str()) == 0)
                    logToFile("PID file removed: " + _stoppidFile);
                else
                    logToFile("Failed to remove PID file: " + _stoppidFile);
            }
            return 0;
        }
        Poco::Thread::sleep(100);
    }
    
    logToFile("Process " + to_string(pid) + " did not exit in time");
    return -1;
#endif
}