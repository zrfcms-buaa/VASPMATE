#include "../../include/poco_include/PidFile.h"
#include <fstream>
#include <unistd.h>
#include <iostream>

namespace VM_POCO
{
    void writePid(const string& path, pid_t pid)
    {
        ofstream pidFile(path);
        if (pidFile)
            pidFile << pid << endl;
    }

    void removePid(const string& path)
    {
        if (::access(path.c_str(), F_OK) != -1)
        {
            if (::unlink(path.c_str()) == 0)
                cout << "Successfully removed PID file: " << path << endl;
            else
                cerr << "Failed to remove PID file: " << path << endl;
        }
        else
            cerr << "PID file does not exist: " << path << endl;
    }
}