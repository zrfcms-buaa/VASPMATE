#pragma once
#ifndef _MY_SERVER_APP_H_
#define _MY_SERVER_APP_H_

#define _POSIX_C_SOURCE 200809L
#include <Poco/Thread.h>
#include <Poco/Util/ServerApplication.h>
#include <Poco/Event.h>
#include <string>
#include <vector>
#include <sys/types.h> // for pid_t

using namespace std;

namespace Poco
{
    namespace Util
    {
        class OptionSet;
        class Application;
    }
}

class MyServerApp : public Poco::Util::ServerApplication
{
protected:
    void defineOptions(Poco::Util::OptionSet& options) override;
    void initialize(Poco::Util::Application& self) override;
    int main(const vector<string>& args) override;

private:
    string _command;
    string _script;
    bool _stopRequested = false;
    pid_t _stopPid = 0;
    string _currentDir;
    string _pidFile;
    string _logFile;
    string _stoppidFile;
    
    void handlePoco(const string&, const string& value);
    void handleRun(const string&, const string& value);
    void handleStop(const string&, const string& value);
    void handleScript(const string&, const string& value);
    void logToFile(const string& msg);
    int stopByPid(pid_t pid);
};

#endif // _MY_SERVER_APP_H_