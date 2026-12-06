#include "../../include/poco_include/command.h"
#include "../../include/poco_include/PidFile.h"
#include <Poco/Process.h>
#include <Poco/Pipe.h>
#include <Poco/PipeStream.h>
#include <Poco/StreamCopier.h>
#include <Poco/DateTime.h>
#include <Poco/DateTimeFormatter.h>
#include <Poco/Thread.h>
#include <Poco/Util/Application.h>
#include <Poco/Util/ServerApplication.h>
#include <fstream>
#include <csignal>
#include <atomic>
#include <iostream>
#include <cstdio>

#ifdef __CYGWIN__
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace {
    Poco::Mutex logMutex;
}

using namespace std;

bool isWindowsPowerShellEnv()
{
#ifdef _WIN32
    return true;
#else
    const char* psPath = getenv("PSModulePath");
    return (psPath != nullptr);
#endif
}

#ifdef __CYGWIN__
DWORD getNativePid(DWORD cygwinPid)
{
    string cmd = "ps -p " + to_string(cygwinPid) + " -o winpid | tail -1";
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return 0;
    char buffer[128];
    if (fgets(buffer, sizeof(buffer), pipe))
    {
        pclose(pipe);
        return atoi(buffer);
    }
    pclose(pipe);
    return 0;
}

void VM_POCO::killProcessTree(DWORD pid)
{
    DWORD nativePid = getNativePid(pid);
    if (nativePid == 0) nativePid = pid;
    string cmd = "taskkill /F /T /PID " + to_string(nativePid);
    system(cmd.c_str());
}

#elif defined(__APPLE__)
#include <unistd.h>
#include <signal.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <sstream>
#include <iostream>

std::vector<pid_t> getChildProcesses_mac(pid_t parentPid)
{
    std::vector<pid_t> children;
    FILE* pipe = popen("ps -eo pid=,ppid=", "r");
    if (!pipe) return children;
    char buffer[256];
    while (fgets(buffer, sizeof(buffer), pipe))
    {
        std::stringstream ss(buffer);
        pid_t pid = 0, ppid = 0;
        ss >> pid >> ppid;

        if (ppid == parentPid && pid > 0)
        {
            children.push_back(pid);
        }
    }
    pclose(pipe);
    return children;
}

void VM_POCO::killProcessTree(pid_t pid)
{
    std::vector<pid_t> children = getChildProcesses_mac(pid);
    for (pid_t child : children)
	{
        killProcessTree(child);
    }
    if (kill(pid, SIGTERM) == 0) {
        usleep(100000);
        if (kill(pid, 0) == 0) {
            kill(pid, SIGKILL);
        }
    }
}

#else
#include <unistd.h>
#include <signal.h>
#include <dirent.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include <sstream>
#include <iostream>
#include <fstream>

std::vector<pid_t> getChildProcesses(pid_t parentPid)
{
    std::vector<pid_t> children;
#if defined(_WIN32) || defined(__MINGW32__)
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 pe32;
        pe32.dwSize = sizeof(PROCESSENTRY32);
        if (Process32First(hSnapshot, &pe32)) {
            do {
                if (pe32.th32ParentProcessID == (DWORD)parentPid) {
                    children.push_back(pe32.th32ProcessID);
                    std::vector<long long int> grandkids = getChildProcesses(pe32.th32ProcessID);
                    children.insert(children.end(), grandkids.begin(), grandkids.end());
                }
            } while (Process32Next(hSnapshot, &pe32));
        }
        CloseHandle(hSnapshot);
    }
#else
    DIR* dir = opendir("/proc");
    if (!dir) return children;

    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        if (entry->d_type != DT_DIR) continue;
        char* end;
        long pid = strtol(entry->d_name, &end, 10);
        if (*end != '\0' || pid <= 0) continue;
        std::string statusPath = "/proc/" + std::to_string(pid) + "/status";
        std::ifstream file(statusPath);
        if (!file.is_open()) continue;

        std::string line;
        while (std::getline(file, line)) {
            if (line.substr(0, 5) == "PPid:") {
                long ppid = std::stol(line.substr(5));
                if (static_cast<pid_t>(ppid) == parentPid) {
                    children.push_back(static_cast<pid_t>(pid));
                }
                break;
            }
        }
    }
    closedir(dir);
    return children;
#endif
}
void VM_POCO::killProcessTree(pid_t pid)
{
#if defined(_WIN32) || defined(__MINGW32__)
    std::vector<long long int> children = getChildProcesses(pid);
    for (long long int child_pid : children) {
        killProcessTree((pid_t)child_pid);
    }
    HANDLE hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, (DWORD)pid);
    if (hProcess != NULL) {
        TerminateProcess(hProcess, 0);
        CloseHandle(hProcess);
    }
#else
    std::vector<pid_t> children = getChildProcesses(pid);
    for (pid_t child : children) {
        killProcessTree(child);
    }
    if (kill(pid, SIGTERM) == 0) {
        usleep(100000);
        if (kill(pid, 0) == 0) {
            kill(pid, SIGKILL);
        }
    }
#endif
}
#endif

// ================= CommandTask =================
VM_POCO::CommandTask::CommandTask(const string& command, const string& logFile, const string& pidFile)
    : Task("CommandTask"), _command(command), _logFile(logFile), _pidFile(pidFile), _processId(0), _cancelled(false) {}

void VM_POCO::CommandTask::runTask()
{
    log("Starting command: " + _command);
    try {
        Poco::Process::Args processArgs;
        string program;
        if (isWindowsPowerShellEnv())
        {
            program = "powershell.exe";
            processArgs.push_back("-Command");
            processArgs.push_back(_command);
        }
        else
        {
            string command = _command;
            size_t pos = command.find(' ');
            program = (pos != string::npos) ? command.substr(0, pos) : command;
            string arguments = (pos != string::npos) ? command.substr(pos + 1) : "";
            if (!arguments.empty())
            {
                size_t start = 0;
                while (start < arguments.length())
                {
                    size_t end = arguments.find(' ', start);
                    if (end == string::npos) end = arguments.length();
                    string arg = arguments.substr(start, end - start);
                    if (!arg.empty())
                        processArgs.push_back(arg);
                    start = end + 1;
                }
            }
        }
        Poco::ProcessHandle ph = Poco::Process::launch(program, processArgs);
        _processId = ph.id();
        #ifdef __CYGWIN__
        DWORD nativePid = getNativePid(_processId);
        if (nativePid > 0)
        {
            log("Native Windows PID: " + to_string(nativePid));
            _processId = nativePid;
        }
        #endif
        log("Command started with PID: " + to_string(_processId));
        int exitCode = -1;
        while (!_cancelled)
        {
            exitCode = ph.tryWait();
            if (exitCode != -1) break;
            Poco::Thread::sleep(100);
        }
        
        if (_cancelled)
        {
            log("Command cancellation detected");
            log("Terminating process tree for PID: " + to_string(_processId));
            
            #ifdef __CYGWIN__
            log("Killing process tree, root PID: " + to_string(_processId));
            killProcessTree(_processId);
            #else
            log("Killing entire process tree, root PID: " + std::to_string(_processId));
            killProcessTree(_processId);
            #endif
            
            log("Waiting for process termination");
            for (int i = 0; i < 2; ++i)
            {
                if (Poco::Process::isRunning(_processId)) {
                    log("Process still running, waiting...");
                    Poco::Thread::sleep(200);
                }
                else {
                    log("Process terminated");
                    break;
                }
            }
            
            if (Poco::Process::isRunning(_processId))
            {
                log("Process still running, force killing");
                #ifdef __CYGWIN__
                system(("taskkill /F /PID " + to_string(_processId)).c_str());
                #else
                Poco::Process::kill(_processId);
                #endif
                log("Force killed residual process");
            }
            
            exitCode = ph.wait();
            log("Command terminated with exit code: " + to_string(exitCode));
        } else {
            log("Command finished with exit code: " + to_string(exitCode));
            log("CommandTask finished successfully, terminating application");
            Poco::Util::ServerApplication::terminate();
        }
    } catch (const exception& e) {
        log("Command failed: " + string(e.what()));
        if (!_cancelled)
        {
            log("Terminating application after failure");
            Poco::Util::ServerApplication::terminate();
        }
    } catch (...) {
        log("Unknown error during command execution");
        if (!_cancelled)
        {
            log("Terminating application after unknown error");
            Poco::Util::ServerApplication::terminate();
        }
    }
    
    log("CommandTask exiting");
}

void VM_POCO::CommandTask::cancel()
{
    log("CommandTask cancellation requested");
    _cancelled = true;
    if (_processId > 0) {
        log("Cancellation requested for command");
    }
}

void VM_POCO::CommandTask::log(const string& msg)
{
    Poco::Mutex::ScopedLock lock(logMutex);
    cout << Poco::DateTimeFormatter::format(Poco::DateTime(), "%Y-%m-%d %H:%M:%S")
         << " [CMD] - " << msg << endl;
    cout.flush();
}

// ================= ScriptTask =================
VM_POCO::ScriptTask::ScriptTask(const string& script, const string& logFile, const string& pidFile)
    : Task("ScriptTask"), _script(script), _logFile(logFile), _pidFile(pidFile), _processId(0), _cancelled(false) {}

void VM_POCO::ScriptTask::runTask()
{
    log("Starting script: " + _script);
    try {
        Poco::Process::Args processArgs;
        std::string program;
        if (isWindowsPowerShellEnv())
        {
            program = "powershell.exe";
            processArgs.push_back("-ExecutionPolicy");
            processArgs.push_back("Bypass");
            processArgs.push_back("-File");
            processArgs.push_back(_script);
        }
        else
        {
            program = "/bin/bash";
            processArgs.push_back(_script);
        }
        Poco::ProcessHandle ph = Poco::Process::launch(program, processArgs);
        _processId = ph.id();
        #ifdef __CYGWIN__
        DWORD nativePid = getNativePid(_processId);
        if (nativePid > 0)
        {
            log("Native Windows PID: " + to_string(nativePid));
            _processId = nativePid;
        }
        #endif
        log("Script started with PID: " + std::to_string(_processId));
        int exitCode = -1;
        while (!_cancelled)
        {
            exitCode = ph.tryWait();
            if (exitCode != -1) break;
            Poco::Thread::sleep(100);
        }
        
        if (_cancelled)
        {
            log("Script cancellation detected");
            log("Terminating process tree for PID: " + to_string(_processId));
            
            #ifdef __CYGWIN__
            log("Killing process tree, root PID: " + to_string(_processId));
            killProcessTree(_processId);
            #else
            log("Killing process tree, root PID: " + to_string(_processId));
            killProcessTree(_processId);
            #endif
            
            log("Waiting for process termination");
            for (int i = 0; i < 2; ++i)
            {
                if (Poco::Process::isRunning(_processId)) {
                    log("Process still running, waiting...");
                    Poco::Thread::sleep(200);
                }
                else {
                    log("Process terminated");
                    break;
                }
            }
            
            if (Poco::Process::isRunning(_processId))
            {
                log("Process still running, force killing");
                #ifdef __CYGWIN__
                system(("taskkill /F /PID " + to_string(_processId)).c_str());
                #else
                Poco::Process::kill(_processId);
                #endif
                log("Force killed residual process");
            }
            
            exitCode = ph.wait();
            log("Script terminated with exit code: " + std::to_string(exitCode));
        }
        else
        {
            log("Script finished with exit code: " + std::to_string(exitCode));
            log("ScriptTask finished successfully, terminating application");
            Poco::Util::ServerApplication::terminate();
        }
    } catch (const std::exception& e) {
        log("Script failed: " + std::string(e.what()));
        if (!_cancelled)
        {
            log("Terminating application after failure");
            Poco::Util::ServerApplication::terminate();
        }
    } catch (...) {
        log("Unknown error during script execution");
        if (!_cancelled)
        {
            log("Terminating application after unknown error");
            Poco::Util::ServerApplication::terminate();
        }
    }
    
    log("ScriptTask exiting");
}

void VM_POCO::ScriptTask::cancel()
{
    log("ScriptTask cancellation requested");
    _cancelled = true;
    if (_processId > 0) {
        log("Cancellation requested for script");
    }
}

void VM_POCO::ScriptTask::log(const string& msg)
{
    Poco::Mutex::ScopedLock lock(logMutex);
    cout << Poco::DateTimeFormatter::format(Poco::DateTime(), "%Y-%m-%d %H:%M:%S")
         << " [SCRIPT] - " << msg << endl;
    cout.flush();
}
