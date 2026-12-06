#include "../../include/ssh_include/config.h"

bool VASPMATE_SSH::SSH_Config::load_from_yaml(const string& yaml_file)
{
    // Parse YAML file
    YAML::Node config;
    try {
        config = YAML::LoadFile(yaml_file);
    } catch (const exception& e) {
        throw runtime_error("YAML parse error: " + string(e.what()));
    }
    try {
        // connection
        if (config["connection"])
        {
            const auto& conn = config["connection"];
            
            if (conn["host"] && conn["host"].IsScalar()) 
                _host = conn["host"].as<string>();
            
            if (conn["port"] && conn["port"].IsScalar()) 
                _port = conn["port"].as<int>();
            
            if (conn["username"] && conn["username"].IsScalar()) 
                _username = conn["username"].as<string>();
            
            if (conn["password"] && conn["password"].IsScalar()) 
                _password = conn["password"].as<string>();
            
            if (conn["timeout"] && conn["timeout"].IsScalar()) 
                _timeout = conn["timeout"].as<int>();
        }
        
        // directories
        if (config["directories"])
        {
            const auto& dir = config["directories"];
            
            if (dir["local"] && dir["local"].IsScalar())
                _local_path = dir["local"].as<string>();
            
            if (dir["remote"] && dir["remote"].IsScalar())
                _remote_path = dir["remote"].as<string>();
        }
        
        // authentication
        if (config["authentication"])
        {
            const auto& auth = config["authentication"];
            
            if (auth["key_path"] && auth["key_path"].IsScalar())
                _key_path = auth["key_path"].as<string>();
            
            if (auth["passphrase"] && auth["passphrase"].IsScalar())
                _pass_phrase = auth["passphrase"].as<string>();
        }
        
        // advanced
        if (config["advanced"])
        {
            const auto& adv = config["advanced"];
            
            if (adv["compression"] && adv["compression"].IsScalar())
                _compression = adv["compression"].as<bool>();
            
            if (adv["log_level"] && adv["log_level"].IsScalar())
                _log_level = adv["log_level"].as<string>();
        }
        
        // login_script
        if (config["login_script"])
        {
            const auto& ls = config["login_script"];
            
            if (ls["script"] && ls["script"].IsScalar())
                _login_script = ls["script"].as<string>();
            
            if (ls["rules"] && ls["rules"].IsSequence())
            {
                for (const auto& rule : ls["rules"])
                    if (rule["expect"] && rule["expect"].IsScalar() && rule["send"] && rule["send"].IsScalar())
                        _login_script_rules.push_back({ rule["expect"].as<string>(), rule["send"].as<string>()});
            }
        }
    } catch (const exception& e) {
        throw runtime_error("YAML processing error: " + string(e.what()));
    }
    
    return !_host.empty() && !_username.empty();
}


// Getter
const string& VASPMATE_SSH::SSH_Config::host() const noexcept { return _host; }
int VASPMATE_SSH::SSH_Config::port() const noexcept { return _port; }
const string& VASPMATE_SSH::SSH_Config::username() const noexcept { return _username; }
const string& VASPMATE_SSH::SSH_Config::password() const noexcept { return _password; }
int VASPMATE_SSH::SSH_Config::timeout() const noexcept { return _timeout; }
const string& VASPMATE_SSH::SSH_Config::localpath() const noexcept { return _local_path; }
const string& VASPMATE_SSH::SSH_Config::remotepath() const noexcept { return _remote_path; }
const string& VASPMATE_SSH::SSH_Config::keypath() const noexcept { return _key_path; }
const string& VASPMATE_SSH::SSH_Config::passphrase() const noexcept { return _pass_phrase; }
bool VASPMATE_SSH::SSH_Config::compression() const noexcept { return _compression; }
const string& VASPMATE_SSH::SSH_Config::loglevel() const noexcept { return _log_level; }
