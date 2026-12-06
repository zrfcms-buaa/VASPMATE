#pragma once
#define _POSIX_C_SOURCE 200809L
#include <setjmp.h>
#include <signal.h>
#include <string>
#include <Poco/Thread.h>
#include <sys/types.h>
#if defined(_WIN32) || defined(__MINGW32__)
    #include <process.h>
#else
    #include <unistd.h>
#endif

using namespace std;

namespace VM_POCO
{
    void writePid(const string& path, pid_t pid);
    void removePid(const string& path);
}