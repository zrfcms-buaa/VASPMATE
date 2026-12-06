#pragma once
#ifndef _SSH_SESSION_
#define _SSH_SESSION_

#if defined(__CYGWIN__) || defined(__linux__)
#define _POSIX_C_SOURCE 200112L
#define _XOPEN_SOURCE 600
#endif

#include <libssh2.h>
#include <string>
#include <memory>
#include <stdexcept>
#include <vector>
#include <fstream>
#include <cstring>
#include <sstream>
#include <system_error>
#include <iostream>
#include <chrono>
#include <thread>
#include <regex>
#include "config.h"
using namespace std;

#if defined(_WIN32)
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <windows.h>
    #include <io.h>
    typedef SOCKET socket_t;
    #define CLOSE_SOCKET(s) closesocket(s)
    #define INVALID_SOCKET_VALUE INVALID_SOCKET
    #pragma comment(lib, "ws2_32.lib")
#else
    #include <sys/types.h>
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <netdb.h>
    #include <unistd.h>
    #include <sys/time.h>
    #define CLOSE_SOCKET(s) close(s)
    typedef int socket_t;
    #define INVALID_SOCKET_VALUE -1
#endif

#ifdef __CYGWIN__
    #include <sys/cygwin.h>
    #include <climits>
#endif

#if __cplusplus < 201402L
template<typename T, typename... Args>
unique_ptr<T> make_unique(Args&&... args)
{
    return unique_ptr<T>(new T(forward<Args>(args)...));
}
#endif

namespace VASPMATE_SSH
{
    class SSH_Session
    {
        public:
            SSH_Session();
                ~SSH_Session();
            
            void connect(const SSH_Config& config);
            void disconnect();
            
            bool is_connected() const;
            LIBSSH2_SESSION* get_session() const;

            const string& remote_path() const noexcept;
            void set_remote_path(const string& path) noexcept;

            socket_t get_socket_fd() const;

            bool execute_login_script(LIBSSH2_CHANNEL* channel);
            void run_expect_send_sequence(LIBSSH2_CHANNEL* channel, const vector<LoginScriptRule>& rules);
            void set_login_script_executed(bool executed) noexcept;
            bool is_login_script_executed() const noexcept;

            const SSH_Config& config() const noexcept { return _config; };
        private:
            void setup_Socket(const SSH_Config& config);
            void authenticate(const SSH_Config& config);
            //string convert_Cygwin_Path(const string& path) const;
            void check_Libssh2_Error(int rc, const string& context) const;

            struct Impl;
            unique_ptr<Impl> _impl;
            SSH_Config _config;

            bool _login_script_executed = false;
            
            void wait_for_pattern(LIBSSH2_CHANNEL* channel, const string& pattern, const string& send_cmd, int timeout_seconds);
    };
}

#endif