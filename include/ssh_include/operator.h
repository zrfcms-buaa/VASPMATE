#pragma once
#ifndef _SSH_OPERATOR_
#define _SSH_OPERATOR_

#include <cerrno>
#include <fcntl.h>
#if defined(_WIN32) || defined(__MINGW32__)
    #include <winsock2.h>
#else
    #include <sys/select.h>
#endif
#include <unistd.h>
#include <string>
#include <memory>
#include <fstream>
#include <algorithm>
#include <stdexcept>
#include <iomanip>
#include <libssh2.h>
#include <libssh2_sftp.h>
#include <chrono>
#include <thread>
#include <sys/stat.h>
#include <sys/types.h>
#include "session.h"
#include "terminal.h"
using namespace std;

namespace VASPMATE_SSH
{
    class SSH_operator
    {
        public:
            explicit SSH_operator(shared_ptr<SSH_Session> session);
            
            string make_remote_path(const string& path) const;
            bool init_sftp();
            void ensure_sftp_ready();
            void handle_error(const string& context, int* error_code = nullptr);
            bool create_remote_directory(const string& path);
            bool create_local_path(const string& path);
            bool download_file(const string& remotePath, const string& localPath);
            bool download_file_no_print(const string& remotePath, const string& localPath);
            bool download_directory(const string& remoteDir, const string& localDir);
            bool upload_file(const string& localPath, const string& remotePath);
            bool upload_directory(const string& localDir, const string& remoteDir);
            bool remote_file_exists_and_nonempty(const string& remote_path);
            bool download_directory_structure(const string& remoteDir, const string& localTempFile);
            bool process_remote_data(const string& remoteDir, const string& commandPattern);
            string execute_command(const string& command, bool printResult);
            string read_file(const string& remote_path);
            void run_interactive_session();

        private:
            Terminal terminal_;
            LIBSSH2_CHANNEL* shell_channel_ = nullptr;
            LIBSSH2_CHANNEL* command_channel_ = nullptr;
            
            shared_ptr<SSH_Session> _session;
            string _remote_base_path;
            LIBSSH2_SFTP* _sftp_session = nullptr;
            bool _sftp_initialized = false;

            string escape_shell_arg(const string& arg) const;

            LIBSSH2_CHANNEL* get_or_create_command_channel();
            void close_command_channel();
    };
}

#endif