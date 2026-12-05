#include "../../include/poco_include/LogUtils.h"
#include <Poco/DateTime.h>
#include <Poco/DateTimeFormatter.h>
#include <fstream>

using namespace std;

namespace VM_POCO
{
    void log(const string& logFile, const string& message)
    {
        ofstream logfile(logFile, ios::app);
        if (logfile) {
            logfile << Poco::DateTimeFormatter::format(Poco::DateTime(), "%Y-%m-%d %H:%M:%S")
                    << " - " << message << endl;
        }
    }
}
