#include "../../include/Task_Polling_include/POLLING_tool.h"
#include <vector>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <unistd.h>
#include <limits.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/types.h>
#if defined(_WIN32) || defined(__MINGW32__)
    #include <process.h> 
#else
    #include <sys/wait.h>
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#include <windows.h>
#else
#include <unistd.h>
#endif

#ifdef __CYGWIN__
#include <windows.h>
#include <tlhelp32.h>
#endif
#include <Poco/Process.h>
#include <Poco/Pipe.h>
#include <Poco/PipeStream.h>
#include <Poco/StreamCopier.h>

using namespace std;

bool isWindowsRuntime()
{
    #if defined(_WIN32) || defined(__CYGWIN__)
    return true;
    #else
    const char* winDir = getenv("SystemRoot");
    return (winDir != nullptr);
    #endif
}

string POLLING::get_current_working_dir() 
{
    if (isWindowsRuntime())
    {
        #if defined(_WIN32) || defined(__CYGWIN__)
        char buffer[MAX_PATH];
        if (GetCurrentDirectoryA(MAX_PATH, buffer) == 0) {
            cerr << "Failed to get current directory. Error: " << GetLastError() << endl;
            return "";
        }
        return buffer;
        #else
        char buffer[PATH_MAX];
        if (getcwd(buffer, sizeof(buffer)) == nullptr) {
            perror("getcwd");
            return "";
        }
        return buffer;
        #endif
    }
    else
    {
        char buffer[PATH_MAX];
        if (getcwd(buffer, sizeof(buffer)) == nullptr)
        {
            perror("getcwd");
            return "";
        }
        return buffer;
    }
}

string POLLING::normalize_path(const string& path)
{
    if (path.empty()) return ".";
    string normalized = path;
    string temp;
    char last_ch = 0;
    for (char c : normalized)
    {
        if ((c == '/' || c == '\\') && last_ch == c)
            continue;
        temp += c;
        last_ch = c;
    }
    normalized = temp;
    bool is_absolute = false;
    if (!normalized.empty() && (normalized[0] == '/' || normalized[0] == '\\'))
        is_absolute = true;
    else if (normalized.size() >= 2 && isalpha(normalized[0]) && normalized[1] == ':')
        is_absolute = true;
    vector<string> parts;
    size_t start = 0;
    for (size_t i = 0; i <= normalized.size(); ++i)
    {
        if (i == normalized.size() || normalized[i] == '/' || normalized[i] == '\\')
        {
            string part = normalized.substr(start, i - start);
            start = i + 1;

            if (part.empty() || part == ".") continue;
            if (part == "..")
            {
                if (!parts.empty() && parts.back() != "..")
                    parts.pop_back();
                else if (!is_absolute)
                    parts.push_back(part);
            }
            else
                parts.push_back(part);
        }
    }
    string result;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0)
        {
            char sep = '/';
            size_t pos = path.find_last_of("/\\");
            if (pos != string::npos) sep = path[pos];
            result += sep;
        }
        result += parts[i];
    }
    if (is_absolute && !result.empty())
    {
        if (normalized[0] == '/' || normalized[0] == '\\')
            result = normalized[0] + result;
        else if (isalpha(normalized[0]) && normalized[1] == ':')
            ;
    }
    if (result.empty())
        result = ".";

    return result;
}



string POLLING::make_absolute_path(const string& path) 
{
    if (path.empty()) 
        return path;
    
    const bool isWindows = isWindowsRuntime();
    bool is_already_absolute = false;
    
    if (isWindows) {
        if ((path.size() > 2 && isalpha(path[0]) && path[1] == ':' && (path[2] == '\\' || path[2] == '/')) ||
            (path.size() > 1 && (path[0] == '\\' || path[0] == '/') && (path[1] == '\\' || path[1] == '/')))
            is_already_absolute = true;
    } else {
        if (!path.empty() && path[0] == '/')
            is_already_absolute = true;
    }

    if (is_already_absolute)
        return normalize_path(path);
    
    string cwd = get_current_working_dir();
    if (cwd.empty())
        return normalize_path(path);
    
    string full_path;
    if (isWindows) {
        full_path = cwd + '\\' + path;
    } else {
        full_path = cwd + '/' + path;
    }
    return normalize_path(full_path);
}

string POLLING::extract_directory_path(const string& absolute_path)
{
    if (absolute_path.empty()) return "";
    string normalized = normalize_path(absolute_path);
    if (normalized.empty()) return "";
    size_t last_sep = normalized.find_last_of("/\\");
    if (last_sep == string::npos)
        return ".";
    if (last_sep == normalized.length() - 1)
        last_sep = normalized.find_last_of("/\\", last_sep - 1);
    if (last_sep == string::npos)
        return ".";
    return normalized.substr(0, last_sep + 1);
}

string POLLING::extract_parent_directory(const string& path, int levels)
{
    if (path.empty() || levels <= 0)
        return path;
    string normalized = normalize_path(path);
    if (normalized.empty())
        return normalized;
    if (!normalized.empty() && (normalized.back() == '/' || normalized.back() == '\\'))
        normalized.pop_back();
    for (int i = 0; i < levels; ++i)
    {
        size_t last_sep = normalized.find_last_of("/\\");
        if (last_sep == string::npos)
            return ".";
        normalized = normalized.substr(0, last_sep);
    }
    if (normalized == "/" || normalized == "\\" ||
        (normalized.size() == 2 && isalpha(normalized[0]) && normalized[1] == ':') ||
        (normalized.size() == 3 && isalpha(normalized[0]) && normalized[1] == ':' &&
         (normalized[2] == '\\' || normalized[2] == '/')))
        return normalized;
    size_t last_sep = path.find_last_of("/\\");
    char original_sep = (last_sep != string::npos) ? path[last_sep] : '/';
    return normalized + original_sep;
}



string POLLING::run_command(const string& command, const string& run_dir)
{
#if defined(__CYGWIN__) || defined(_WIN32)
    try {
        Poco::Pipe outPipe;
        Poco::Pipe errPipe;
        vector<string> args =
        {
            "-NoProfile",
            "-Command",
            "cd '" + run_dir + "'; &" + command
        };
        Poco::ProcessHandle ph = Poco::Process::launch(
            "powershell.exe",
            args,
            nullptr,
            &outPipe,
            &errPipe
        );
        Poco::PipeInputStream istr(outPipe);
        Poco::PipeInputStream estr(errPipe);
        ostringstream outBuf, errBuf;
        Poco::StreamCopier::copyStream(istr, outBuf);
        Poco::StreamCopier::copyStream(estr, errBuf);
        int result = ph.wait();
        string output = outBuf.str();
        string errout = errBuf.str();
        if (!output.empty() && output.back() == '\n')
            output.pop_back();
        if (!output.empty() && output.back() == '\r')
            output.pop_back();
        if (!errout.empty())
        {
            if (!output.empty()) output += "\n";
            output += errout;
        }
        if (result != 0)
        {
            throw runtime_error("PowerShell command failed (code " +
                                to_string(result) + "): " + errout);
        }
        return output;
    }
    catch (const exception& e)
    {
        throw runtime_error(string("Exception running PowerShell: ") + e.what());
    }
#else
    string cmd = "cd \"" + run_dir + "\" && " + command + " 2>&1";
    auto pipe_deleter = [](FILE* fp) { if (fp) pclose(fp); };
    unique_ptr<FILE, decltype(pipe_deleter)> pipe(popen(cmd.c_str(), "r"), pipe_deleter);
    if (!pipe)
    {
        const int err = errno;
        throw runtime_error("popen() failed: " + string(strerror(err)));
    }
    string output;
    char buffer[128];
    while (fgets(buffer, sizeof(buffer), pipe.get()) != nullptr) {
        output += buffer;
    }
    if (!output.empty() && output.back() == '\n')
        output.pop_back();
    if (!output.empty() && output.back() == '\r')
        output.pop_back();
    return output;
#endif
}

string POLLING::to_UTC_String(time_t timestamp)
{
    tm gmt;
    gmtime_r(&timestamp, &gmt);
    ostringstream oss;
    oss << put_time(&gmt, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

string POLLING::to_Local_String(time_t timestamp)
{
    tm local;
    localtime_r(&timestamp, &local);
    ostringstream oss;
    oss << put_time(&local, "%Y-%m-%d %H:%M:%S %Z");
    return oss.str();
}