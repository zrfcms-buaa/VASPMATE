#include "../../include/poco_include/DaemonUtils.h"
#include "../../include/poco_include/LogUtils.h"
#include <fcntl.h>
#include <cstdlib>
#include <iostream>
#if defined(_WIN32) || defined(__MINGW32__)
    #include <process.h>
    #include <windows.h>
#else
    #include <unistd.h>
    #include <sys/types.h>
    #include <sys/stat.h>
#endif
#include <limits.h>   // for PATH_MAX
#include <string.h>   // for strerror

namespace VM_POCO
{
    void daemonize(const std::string& logFile)
    {
#if defined(_WIN32) || defined(__MINGW32__)
        char cwd[MAX_PATH];
        if (_getcwd(cwd, sizeof(cwd)) == nullptr)
        {
            exit(EXIT_FAILURE);
        }
        if (!logFile.empty())
        {
            freopen(logFile.c_str(), "a", stdout);
            freopen(logFile.c_str(), "a", stderr);
        }
        VM_POCO::log(logFile, "Windows context: Running in foreground (cwd: " + std::string(cwd) + ")");
#else
        char cwd[PATH_MAX];
        if (getcwd(cwd, sizeof(cwd)) == nullptr)
        {
            std::cerr << "getcwd() failed: " << strerror(errno) << std::endl;
            exit(EXIT_FAILURE);
        }
        pid_t pid = fork();
        if (pid < 0) exit(EXIT_FAILURE);
        if (pid > 0) exit(EXIT_SUCCESS);
        if (setsid() < 0) exit(EXIT_FAILURE);
        pid = fork();
        if (pid < 0) exit(EXIT_FAILURE);
        if (pid > 0) exit(EXIT_SUCCESS);
        ::umask(0);
        if (chdir(cwd) != 0)
        {
            std::cerr << "chdir() failed: " << strerror(errno) << std::endl;
            exit(EXIT_FAILURE);
        }
        close(STDIN_FILENO);
        int log_fd = open(logFile.c_str(), O_WRONLY | O_APPEND | O_CREAT, 0666);
        if (log_fd != -1)
        {
            dup2(log_fd, STDOUT_FILENO);
            dup2(log_fd, STDERR_FILENO);
            close(log_fd);
        }
        else
        {
            int fd = open("/dev/null", O_RDWR);
            if (fd != -1)
            {
                dup2(fd, STDOUT_FILENO);
                dup2(fd, STDERR_FILENO);
                close(fd);
            }
        }
        VM_POCO::log(logFile, "Daemonization completed (cwd restored to: " + std::string(cwd) + ")");
#endif
    }
}
