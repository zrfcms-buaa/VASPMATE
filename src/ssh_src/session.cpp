#include "../../include/ssh_include/session.h"

#if defined(_WIN32)
#include <ws2tcpip.h>
#endif

struct VASPMATE_SSH::SSH_Session::Impl
{
    LIBSSH2_SESSION* session = nullptr;
    socket_t socket_fd;
    socket_t sockfd = INVALID_SOCKET_VALUE;
    bool connected = false;
    bool winsock_Initialized = false;
    bool libssh2_Initialized = false;

    string remote_path;
    
    ~Impl()
    {
        if (session)
        {
            libssh2_session_disconnect(session, "Destructor cleanup");
            libssh2_session_free(session);
            session = nullptr;
        }
        if (sockfd != INVALID_SOCKET_VALUE)
        {
            CLOSE_SOCKET(sockfd);
            sockfd = INVALID_SOCKET_VALUE;
        }
        if (libssh2_Initialized)
        {
            libssh2_exit();
            libssh2_Initialized = false;
        }
        #ifdef _WIN32
        if (winsock_Initialized)
        {
            WSACleanup();
            winsock_Initialized = false;
        }
        #endif
    }
};

VASPMATE_SSH::SSH_Session::SSH_Session() : _impl(make_unique<Impl>()), _config()
{
    #ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        throw runtime_error("WSAStartup failed: " + 
            to_string(WSAGetLastError()));
    }
    _impl->winsock_Initialized = true;
    #endif
    
    if (libssh2_init(0) != 0)
        throw runtime_error("libssh2 initialization failed");
    _impl->libssh2_Initialized = true;
}

VASPMATE_SSH::SSH_Session::~SSH_Session()
{
    disconnect();
}

bool VASPMATE_SSH::SSH_Session::is_connected() const
{
    return _impl && _impl->connected;
}

const string& VASPMATE_SSH::SSH_Session::remote_path() const noexcept
{
    return _impl->remote_path;
}

void VASPMATE_SSH::SSH_Session::set_remote_path(const string& path) noexcept
{
    _impl->remote_path = path;
}

LIBSSH2_SESSION* VASPMATE_SSH::SSH_Session::get_session() const
{
    return _impl ? _impl->session : nullptr;
}

void VASPMATE_SSH::SSH_Session::set_login_script_executed(bool executed) noexcept
{
    _login_script_executed = executed;
}

bool VASPMATE_SSH::SSH_Session::is_login_script_executed() const noexcept
{
    return _login_script_executed;
}

void VASPMATE_SSH::SSH_Session::check_Libssh2_Error(int rc, const string& context) const
{
    if (rc != 0)
    {
        char* errmsg = nullptr;
        libssh2_session_last_error(_impl->session, &errmsg, nullptr, 0);
        throw runtime_error(context + ": " + (errmsg ? errmsg : "Unknown libssh2 error"));
    }
}

/*string VASPMATE_SSH::SSH_Session::convert_Cygwin_Path(const string& path) const
{
    #ifdef __CYGWIN__
    char win_path[PATH_MAX];
    if (cygwin_conv_path(CCP_POSIX_TO_WIN_A | CCP_RELATIVE, path.c_str(), win_path, PATH_MAX) == 0)
    {
        return win_path;
    }
    #endif
    return path;
}*/

/*bool VASPMATE_SSH::SSH_Session::change_to_remote_directory()
{
    if (_impl->remote_path.empty())
    {
        cerr << "Warning: No remote directory specified, using default home directory" << endl;
        return false;
    }
    LIBSSH2_CHANNEL* channel = libssh2_channel_open_session(_impl->session);
    if (!channel)
    {
        cerr << "Failed to open channel for changing directory: " 
             << libssh2_session_last_error(_impl->session, nullptr, nullptr, 0) << endl;
        return false;
    }
    string command = "cd \"" + _impl->remote_path + "\" && echo $PWD";
    int rc = libssh2_channel_exec(channel, command.c_str());
    if (rc != 0)
    {
        cerr << "Failed to execute cd command: " 
             << libssh2_session_last_error(_impl->session, nullptr, nullptr, 0) << endl;
        libssh2_channel_close(channel);
        libssh2_channel_free(channel);
        return false;
    }
    char buffer[256];
    ssize_t bytes_read = libssh2_channel_read(channel, buffer, sizeof(buffer)-1);
    if (bytes_read > 0)
    {
        buffer[bytes_read] = '\0';
        string actual_path = buffer;
        if (actual_path.find(_impl->remote_path) == string::npos && 
            actual_path.find('\n') != string::npos) {
            actual_path = actual_path.substr(0, actual_path.find('\n'));
        }
        cout << "Changed to directory: " << actual_path << endl;
    }

    libssh2_channel_wait_eof(channel);
    libssh2_channel_close(channel);
    libssh2_channel_free(channel);
    
    return true;
}*/

void VASPMATE_SSH::SSH_Session::setup_Socket(const SSH_Config& config)
{
    _impl->sockfd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (_impl->sockfd == INVALID_SOCKET_VALUE) {
        #ifdef _WIN32
        int err = WSAGetLastError();
        throw runtime_error("Failed to create socket. Error: " + to_string(err));
        #else
        throw runtime_error("Failed to create socket: " + string(strerror(errno)));
        #endif
    }
    
    #ifdef _WIN32
    DWORD timeout = config.timeout() * 1000;
    setsockopt(_impl->sockfd, SOL_SOCKET, SO_RCVTIMEO, 
               reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    setsockopt(_impl->sockfd, SOL_SOCKET, SO_SNDTIMEO, 
               reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    #else
    timeval tv = {config.timeout(), 0};
    setsockopt(_impl->sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(_impl->sockfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    #endif

    addrinfo hints = {};
    addrinfo* result = nullptr;
    
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    
    int status = ::getaddrinfo(config.host().c_str(), nullptr, &hints, &result);
    if (status != 0)
    {
        string errmsg = "Could not resolve hostname: " + config.host();
        #ifdef _WIN32
        errmsg += " (" + to_string(WSAGetLastError()) + ")";
        #else
        errmsg += " (" + string(::gai_strerror(status)) + ")";
        #endif
        throw runtime_error(errmsg);
    }
    
    if (result == nullptr)
    {
        throw runtime_error("No address found for: " + config.host());
    }
    
    sockaddr_in sin = {};
    sin.sin_family = AF_INET;
    sin.sin_port = htons(config.port());
    
    if (result->ai_addr)
    {
        memcpy(&sin.sin_addr, &reinterpret_cast<sockaddr_in*>(result->ai_addr)->sin_addr, 
               sizeof(sin.sin_addr));
    }
    else
    {
        ::freeaddrinfo(result);
        throw runtime_error("Invalid address structure for: " + config.host());
    }
    
    ::freeaddrinfo(result);
    
    if (::connect(_impl->sockfd, reinterpret_cast<const sockaddr*>(&sin), sizeof(sin)) != 0)
    {
        #ifdef _WIN32
        int err = WSAGetLastError();
        string errmsg = "Connection to " + config.host() + " failed. Error: " + to_string(err);
        #else
        string errmsg = "Connection failed: " + string(strerror(errno));
        #endif
        throw runtime_error(errmsg);
    }
}

void VASPMATE_SSH::SSH_Session::authenticate(const SSH_Config& config)
{
    _impl->session = libssh2_session_init();
    if (!_impl->session)
    {
        throw runtime_error("Failed to create SSH session");
    }
    libssh2_session_set_timeout(_impl->session, config.timeout() * 1000);

    int rc = libssh2_session_handshake(_impl->session, _impl->sockfd);
    check_Libssh2_Error(rc, "SSH handshake failed");

    char* authlist = libssh2_userauth_list(
        _impl->session, 
        config.username().c_str(), 
        static_cast<unsigned int>(config.username().length())
    );
    
    if (!authlist)
    {
        throw runtime_error("No supported authentication methods available");
    }
    
    if (!config.keypath().empty())
    {
        if (strstr(authlist, "publickey"))
        {
            rc = libssh2_userauth_publickey_fromfile(
                _impl->session,
                config.username().c_str(),
                nullptr,
                config.keypath().c_str(),
                config.passphrase().empty() ? nullptr : config.passphrase().c_str()
            );
            if (rc == 0)
            {
                _impl->connected = true;
                return;
            }
        }
    }

    if (strstr(authlist, "password"))
    {
        rc = libssh2_userauth_password(
            _impl->session,
            config.username().c_str(),
            config.password().c_str()
        );
        check_Libssh2_Error(rc, "Password authentication failed");
    }
    else
    {
        throw runtime_error("No supported authentication method available");
    }
    
    _impl->connected = true;
}

void VASPMATE_SSH::SSH_Session::connect(const SSH_Config& config)
{
    _config = config;
    disconnect();
    try {
        setup_Socket(config);
        authenticate(config);
    }
    catch (...) {
        disconnect();
        throw;
    }
}

void VASPMATE_SSH::SSH_Session::disconnect()
{
    if (_impl)
    {
        if (_impl->session)
        {
            libssh2_session_disconnect(_impl->session, "Normal exit");
            libssh2_session_free(_impl->session);
            _impl->session = nullptr;
        }
        if (_impl->sockfd != INVALID_SOCKET_VALUE)
        {
            CLOSE_SOCKET(_impl->sockfd);
            _impl->sockfd = INVALID_SOCKET_VALUE;
        }
        _impl->connected = false;
    }
}

socket_t VASPMATE_SSH::SSH_Session::get_socket_fd() const
{
    return _impl->socket_fd;
}

void VASPMATE_SSH::SSH_Session::wait_for_pattern(LIBSSH2_CHANNEL* channel, const string& pattern, const string& send_cmd, int timeout_seconds)
{
    string buffer;
    char read_buf[256];
    auto start = chrono::steady_clock::now();
    regex pattern_regex(pattern, regex_constants::icase);
    while (true)
    {
        auto now = chrono::steady_clock::now();
        auto elapsed = chrono::duration_cast<chrono::seconds>(now - start).count();
        if (elapsed > timeout_seconds)
            throw runtime_error("Timeout waiting for pattern: " + pattern);
            
        int rc = libssh2_channel_read(channel, read_buf, sizeof(read_buf) - 1);
        if (rc > 0)
        {
            read_buf[rc] = '\0';
            buffer.append(read_buf);
            if (regex_search(buffer, pattern_regex))
            {
                string cmd_to_send = send_cmd;
                if (cmd_to_send.back() != '\n')
                        cmd_to_send += '\n';
                libssh2_channel_write(channel, cmd_to_send.c_str(), cmd_to_send.size());
                return;
            }
        }
        else if (rc != LIBSSH2_ERROR_EAGAIN)
            throw runtime_error("Channel read error: " + to_string(rc));
        this_thread::sleep_for(chrono::milliseconds(100));
    }
}

bool VASPMATE_SSH::SSH_Session::execute_login_script(LIBSSH2_CHANNEL* channel)
{
    if (!channel)
    {
        cerr << "Error: Channel is null for login script" << endl;
        return false;
    }
    const auto& rules = _config.login_script_rules();
    if (rules.empty())
         return true;
    if (_login_script_executed)
        return true;
    try {
        run_expect_send_sequence(channel, rules);
        _login_script_executed = true;
        return true;
    } catch (const exception& e) {
        cerr << "Login script execution failed: " << e.what() << endl;
        return false;
    }
}

void VASPMATE_SSH::SSH_Session::run_expect_send_sequence(LIBSSH2_CHANNEL* channel, const vector<LoginScriptRule>& rules)
{
    int blocking_prev = libssh2_session_get_blocking(get_session());
    libssh2_session_set_blocking(get_session(), 0);
    string buffer;
    const int timeout_seconds = 15;
    for (const auto& rule : rules)
         wait_for_pattern(channel, rule.expect, rule.send, timeout_seconds);
    libssh2_session_set_blocking(get_session(), blocking_prev);
}