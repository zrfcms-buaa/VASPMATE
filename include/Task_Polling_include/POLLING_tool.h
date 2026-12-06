#pragma once
#ifndef POLLING_TOOL
#define POLLING_TOOL
#define _POSIX_C_SOURCE 2
#include <string>
#include <cstdio>       // popen, pclose
#include <memory>       // unique_ptr
#include <system_error> // system_error
#include <stdexcept>    // runtime_error
#include <cstring>      // strerror
#include <cerrno>       // errno
#include <iomanip>
#include <sstream>
using namespace std;

namespace POLLING
{
    string make_absolute_path(const string& path);
    string get_current_working_dir();
    string normalize_path(const string& path);
    string run_command(const string& command, const string& run_dir);
    string extract_directory_path(const string& absolute_path);
    string extract_parent_directory(const string& path, int levels);
    string to_UTC_String(time_t timestamp);
    string to_Local_String(time_t timestamp);
}

#endif