#include "../../include/poco_include/SignalHandler.h"
#include <Poco/Util/ServerApplication.h>

volatile sig_atomic_t VM_POCO::g_signalReceived = 0;

namespace VM_POCO
{
    void handler(int sig)
    {
        VM_POCO::g_signalReceived = sig;
        Poco::Util::ServerApplication::terminate();
    }

    void setup()
    {
#if defined(_WIN32) || defined(__MINGW32__)
        signal(SIGTERM, handler);
        signal(SIGINT, handler);
#else
        struct sigaction sa;
        sa.sa_handler = handler;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;

        sigaction(SIGTERM, &sa, nullptr);
        sigaction(SIGINT, &sa, nullptr);
        sigaction(SIGHUP, &sa, nullptr);
#endif
    }
}
