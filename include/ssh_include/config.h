#pragma once
#ifndef _SSH_CONFIG_
#define _SSH_CONFIG_

#include <string>
#include <fstream>
#include <vector>
#include <sstream>
#include <stdexcept>
#include <yaml-cpp/yaml.h> // YAML-CPP library

using namespace std;

namespace VASPMATE_SSH
{
    struct LoginScriptRule
    {
        string expect;
        string send;
    };

    class SSH_Config
    {
        public:
            bool load_from_yaml(const string& yaml_file);  // Changed to YAML
            // connection
            const string& host() const noexcept;
            int port() const noexcept;
            const string& username() const noexcept;
            const string& password() const noexcept;
            int timeout() const noexcept;
            // directories
            const string& localpath() const noexcept;
            const string& remotepath() const noexcept;
            // authentication
            const string& keypath() const noexcept;
            const string& passphrase() const noexcept;
            // advanced
            bool compression() const noexcept;
            const string& loglevel() const noexcept;
            // login_script
            const vector<LoginScriptRule>& login_script_rules() const noexcept { return _login_script_rules; }
            const string& login_script() const noexcept { return _login_script; }

        private:
            // connection
            string _host;
            int _port = 22;
            string _username;
            string _password;
            int _timeout = 10;
            // directories
            string _local_path;
            string _remote_path;
            // authentication
            string _key_path;
            string _pass_phrase;
            // advanced
            bool _compression = true;
            string _log_level = "warning";
            // login_script
            vector<LoginScriptRule> _login_script_rules;
            string _login_script;
    };
}

#endif
