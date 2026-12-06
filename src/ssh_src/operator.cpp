#include "../../include/ssh_include/operator.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <cstring>
#include <cstdlib>

#if defined(_WIN32) || defined(__MINGW32__)
#include <windows.h>
#include <conio.h>
#include <direct.h>
#include <winsock2.h>
#define mkdir(path, mode) _mkdir(path)
#else
#include <dirent.h>
#endif

#ifdef __CYGWIN__
#include <windows.h>
#include <tlhelp32.h>
#endif
#include <Poco/Process.h>
#include <Poco/Pipe.h>
#include <Poco/PipeStream.h>
#include <Poco/StreamCopier.h>

VASPMATE_SSH::SSH_operator::SSH_operator(shared_ptr<SSH_Session> session)
    : _session(move(session)), _remote_base_path(_session->remote_path()){}

string VASPMATE_SSH::SSH_operator::make_remote_path(const string& path) const 
{
    if (!path.empty() && path[0] == '/') 
        return path;
    
    if (!_remote_base_path.empty())
    {
        if (_remote_base_path.back() == '/' && !path.empty() && path[0] == '/') 
            return _remote_base_path + path.substr(1);
        if (_remote_base_path.back() != '/' && !path.empty() && path[0] != '/') 
            return _remote_base_path + '/' + path;
        return _remote_base_path + path;
    }
    
    return path;
}

bool VASPMATE_SSH::SSH_operator::init_sftp()
{
    if (!_sftp_initialized)
    {
        _sftp_session = libssh2_sftp_init(_session->get_session());
        if (!_sftp_session)
        {
            handle_error("SFTP initialization failed");
            return false;
        }
        _sftp_initialized = true;
    }
    return true;
}

void VASPMATE_SSH::SSH_operator::ensure_sftp_ready()
{
    if (!_sftp_initialized && !init_sftp())
        throw runtime_error("SFTP subsystem not available");
}

void VASPMATE_SSH::SSH_operator::handle_error(const string& context, int* error_code)
{
    char* errmsg;
    int err = libssh2_session_last_error(_session->get_session(), &errmsg, nullptr, 0);
    if (error_code) *error_code = err;
    string full_error = context + ": " + (errmsg ? errmsg : "Unknown error");
    throw runtime_error(full_error);
}

bool VASPMATE_SSH::SSH_operator::create_remote_directory(const string& path)
{
    LIBSSH2_SFTP_ATTRIBUTES attrs;
    if (libssh2_sftp_stat(_sftp_session, path.c_str(), &attrs) == 0)
        return LIBSSH2_SFTP_S_ISDIR(attrs.permissions);
    size_t pos = 0;
    bool pathCreated = false;
    while (pos != string::npos)
    {
        pos = path.find('/', pos + 1);
        string subdir = path.substr(0, pos);
        if (libssh2_sftp_mkdir(_sftp_session, subdir.c_str(),
                               LIBSSH2_SFTP_S_IRWXU |
                               LIBSSH2_SFTP_S_IRGRP | LIBSSH2_SFTP_S_IXGRP |
                               LIBSSH2_SFTP_S_IROTH | LIBSSH2_SFTP_S_IXOTH))
        {
            if (libssh2_sftp_stat(_sftp_session, subdir.c_str(), &attrs) != 0)
            {
                handle_error("Failed to create remote directory");
                return false;
            }
        }
        pathCreated = true;
    }
    return pathCreated;
}

bool VASPMATE_SSH::SSH_operator::download_file(const string& remotePath, const string& localPath)
{
    string full_remote_path = make_remote_path(remotePath);
    ensure_sftp_ready();
    LIBSSH2_SFTP_HANDLE* sftpHandle = libssh2_sftp_open(_sftp_session, full_remote_path.c_str(), LIBSSH2_FXF_READ, 0);
    if (!sftpHandle)
    {
        cerr << "[ERROR] Failed to open remote file: " << remotePath << endl;
        handle_error("Failed to open remote file for reading");
        return false;
    }
    LIBSSH2_SFTP_ATTRIBUTES attrs;
    if (libssh2_sftp_fstat(sftpHandle, &attrs) != 0)
    {
        libssh2_sftp_close(sftpHandle);
        cerr << "[ERROR] Failed to get file size: " << remotePath << endl;
        handle_error("Failed to get file size");
        return false;
    }
    const long long fileSize = attrs.filesize;
    cout << "Downloading [" << remotePath << "] (" << fileSize << " bytes)" << flush;
    ofstream localFile(localPath, ios::binary);
    if (!localFile)
    {
        libssh2_sftp_close(sftpHandle);
        cerr << "[ERROR] Failed to create local file: " << localPath << endl;
        return false;
    }
    using namespace chrono;
    auto startTime = steady_clock::now();
    auto lastUpdateTime = startTime;
    char buffer[16 * 1024];
    long long totalRead = 0;
    const int barWidth = 50;
    const milliseconds minUpdateInterval(200);
    while (totalRead < fileSize)
    {
        int readSize = min(static_cast<long long>(sizeof(buffer)), fileSize - totalRead);
        ssize_t nread = libssh2_sftp_read(sftpHandle, buffer, readSize);
        if (nread < 0)
        {
            libssh2_sftp_close(sftpHandle);
            localFile.close();
            cerr << "\n[ERROR] Download failed at byte " << totalRead 
                 << " of " << fileSize << ": " << remotePath << endl;
            return false;
        }
        localFile.write(buffer, nread);
        totalRead += nread;
        auto now = steady_clock::now();
        if (fileSize > 0 && (now - lastUpdateTime >= minUpdateInterval || totalRead == fileSize)) 
        {
            int progress = static_cast<int>(static_cast<float>(totalRead) / fileSize * barWidth);
            int percentage = static_cast<int>(static_cast<float>(totalRead) / fileSize * 100);
            cout << "\rDownloading [" << remotePath << "] ["
                 << string(progress, '=') << string(barWidth - progress, ' ') << "] "
                 << setw(3) << percentage << "%"
                 << flush;
            lastUpdateTime = now;
        }
    }
    auto endTime = steady_clock::now();
    double duration = duration_cast<milliseconds>(endTime - startTime).count() / 1000.0;
    double speed = (duration > 0) ? (fileSize / duration / 1024) : 0;
    cout << "\rDownloaded [" << remotePath << "] ["
         << string(barWidth, '=') << "] 100% in "
         << fixed << setprecision(duration >= 0.1 ? 1 : 3) << duration << "s (" 
         << fixed << setprecision(speed > 0.1 ? 1 : 3) << speed << " KB/s)"
         << endl;
    libssh2_sftp_close(sftpHandle);
    localFile.close();
    return true;
}

bool VASPMATE_SSH::SSH_operator::download_file_no_print(const string& remotePath, const string& localPath)
{
    string full_remote_path = make_remote_path(remotePath);
    ensure_sftp_ready();
    LIBSSH2_SFTP_HANDLE* sftpHandle = libssh2_sftp_open(_sftp_session, full_remote_path.c_str(), LIBSSH2_FXF_READ, 0);
    if (!sftpHandle)
    {
        cerr << "[ERROR] Failed to open remote file: " << remotePath << endl;
        handle_error("Failed to open remote file for reading");
        return false;
    }
    LIBSSH2_SFTP_ATTRIBUTES attrs;
    if (libssh2_sftp_fstat(sftpHandle, &attrs) != 0)
    {
        libssh2_sftp_close(sftpHandle);
        cerr << "[ERROR] Failed to get file size: " << remotePath << endl;
        handle_error("Failed to get file size");
        return false;
    }
    const long long fileSize = attrs.filesize;
    ofstream localFile(localPath, ios::binary);
    if (!localFile)
    {
        libssh2_sftp_close(sftpHandle);
        cerr << "[ERROR] Failed to create local file: " << localPath << endl;
        return false;
    }
    using namespace chrono;
    auto startTime = steady_clock::now();
    auto lastUpdateTime = startTime;
    char buffer[16 * 1024];
    long long totalRead = 0;
    const int barWidth = 50;
    const milliseconds minUpdateInterval(200);
    while (totalRead < fileSize)
    {
        int readSize = min(static_cast<long long>(sizeof(buffer)), fileSize - totalRead);
        ssize_t nread = libssh2_sftp_read(sftpHandle, buffer, readSize);
        if (nread < 0)
        {
            libssh2_sftp_close(sftpHandle);
            localFile.close();
            cerr << "\n[ERROR] Download failed at byte " << totalRead 
                 << " of " << fileSize << ": " << remotePath << endl;
            return false;
        }
        localFile.write(buffer, nread);
        totalRead += nread;
        auto now = steady_clock::now();
        if (fileSize > 0 && (now - lastUpdateTime >= minUpdateInterval || totalRead == fileSize)) 
            lastUpdateTime = now;
    }
    auto endTime = steady_clock::now();
    double duration = duration_cast<milliseconds>(endTime - startTime).count() / 1000.0;
    libssh2_sftp_close(sftpHandle);
    localFile.close();
    return true;
}

bool VASPMATE_SSH::SSH_operator::download_directory(const string& remoteDir, const string& localDir)
{
    string fullRemoteDir = make_remote_path(remoteDir);
    ensure_sftp_ready();
    LIBSSH2_SFTP_HANDLE* sftpDir = libssh2_sftp_opendir(_sftp_session, fullRemoteDir.c_str());
    if (!sftpDir)
    {
        cerr << "[ERROR] Failed to open remote directory: " << remoteDir << endl;
        handle_error("Directory opening failed");
        return false;
    }
    if (!create_local_path(localDir))
    {
        cerr << "[ERROR] Failed to create local directory: " << localDir << endl;
        libssh2_sftp_closedir(sftpDir);
        return false;
    }
    bool success = true;
    char buffer[512];
    LIBSSH2_SFTP_ATTRIBUTES attrs;
    while (success && (libssh2_sftp_readdir(sftpDir, buffer, sizeof(buffer), &attrs) > 0))
    {
        string entryName(buffer);
        if (entryName.empty() || entryName == "." || entryName == "..") continue;
        string remotePath = remoteDir + "/" + entryName;
        string localPath = localDir + "/" + entryName;
        if (attrs.permissions & LIBSSH2_SFTP_S_IFDIR)
        {
            if (!download_directory(remotePath, localPath))
            {
                cerr << "[WARN] Failed to download subdirectory: " << remotePath << endl;
                success = false;
            }
        }
        else
        {
            if (!download_file(remotePath, localPath))
            {
                cerr << "[WARN] Failed to download file: " << remotePath << endl;
                success = false;
            }
        }
    }
    libssh2_sftp_closedir(sftpDir);
    if (!success)
        cerr << "[ERROR] Partial errors occurred during folder download" << endl;
    return success;
}

bool VASPMATE_SSH::SSH_operator::create_local_path(const string& path)
{
    struct stat info;
    if (stat(path.c_str(), &info) != 0)
    {
#if defined(_WIN32)
        return _mkdir(path.c_str()) == 0;
#else
        return mkdir(path.c_str(), 0755) == 0;
#endif
    }
    return (info.st_mode & S_IFDIR) != 0;
}

bool VASPMATE_SSH::SSH_operator::upload_file(const string& localPath, const string& remotePath)
{
    string full_remote_path = make_remote_path(remotePath);
    ensure_sftp_ready();
    ifstream localFile(localPath, ios::binary | ios::ate);
    if (!localFile)
    {
        cerr << "[ERROR] Failed to open local file: " << localPath << endl;
        return false;
    }
    const long long fileSize = localFile.tellg();
    localFile.seekg(0);
    cout << "Uploading [" << localPath << "] (" << fileSize << " bytes)" << flush;
    size_t lastSlash = full_remote_path.find_last_of('/');
    if (lastSlash != string::npos)
    {
        string remoteDir = full_remote_path.substr(0, lastSlash);
        if (!create_remote_directory(remoteDir))
        {
            cerr << "[ERROR] Failed to create remote directory: " << remoteDir << endl;
            localFile.close();
            return false;
        }
    }
    LIBSSH2_SFTP_HANDLE* sftpHandle = libssh2_sftp_open(
        _sftp_session, full_remote_path.c_str(), 
        LIBSSH2_FXF_WRITE | LIBSSH2_FXF_CREAT | LIBSSH2_FXF_TRUNC,
        LIBSSH2_SFTP_S_IRUSR | LIBSSH2_SFTP_S_IWUSR);
    if (!sftpHandle)
    {
        cerr << "[ERROR] Failed to open remote file: " << remotePath << endl;
        localFile.close();
        return false;
    }
    using namespace chrono;
    auto startTime = steady_clock::now();
    auto lastUpdateTime = startTime;
    char buffer[16 * 1024];
    long long totalWritten = 0;
    const int barWidth = 50;
    const milliseconds minUpdateInterval(200);
    while (totalWritten < fileSize)
    {
        int readSize = min(static_cast<long long>(sizeof(buffer)), fileSize - totalWritten);
        localFile.read(buffer, readSize);
        ssize_t nwritten = libssh2_sftp_write(sftpHandle, buffer, readSize);
        if (nwritten < 0)
        {
            libssh2_sftp_close(sftpHandle);
            localFile.close();
            cerr << "\n[ERROR] File write failed at byte " << totalWritten 
                 << " of " << fileSize << endl;
            return false;
        }
        totalWritten += nwritten;
        auto now = steady_clock::now();
        if (fileSize > 0 && (now - lastUpdateTime >= minUpdateInterval || totalWritten == fileSize)) 
        {
            int progress = static_cast<int>(static_cast<float>(totalWritten) / fileSize * barWidth);
            int percentage = static_cast<int>(static_cast<float>(totalWritten) / fileSize * 100);
            cout << "\rUploading [" << localPath << "] ["
                 << string(progress, '=') << string(barWidth - progress, ' ') << "] "
                 << setw(3) << percentage << "%"
                 << flush;
                 
            lastUpdateTime = now;
        }
    }
    auto endTime = steady_clock::now();
    double duration = duration_cast<milliseconds>(endTime - startTime).count() / 1000.0;
    double speed = (duration > 0) ? (fileSize / duration / 1024) : 0;
    cout << "\rUploaded [" << localPath << "] ["
         << string(barWidth, '=') << "] 100% in "
         << fixed << setprecision(duration >= 0.1 ? 1 : 3) << duration << "s (" 
         << fixed << setprecision(speed > 0.1 ? 1 : 3) << speed << " KB/s)"
         << endl;
    libssh2_sftp_close(sftpHandle);
    localFile.close();
    return true;
}

bool VASPMATE_SSH::SSH_operator::upload_directory(const string& localDir, const string& remoteDir)
{
    struct stat localStat;
    if (stat(localDir.c_str(), &localStat) != 0)
    {
        cerr << "[ERROR] Cannot access local directory: " << localDir << endl;
        return false;
    }
#if defined(_WIN32)
    if (!(localStat.st_mode & S_IFDIR))
    {
#else
    if (!S_ISDIR(localStat.st_mode))
    {
#endif
        cerr << "[ERROR] Path is not a directory: " << localDir << endl;
        return false;
    }
    string fullRemoteDir = make_remote_path(remoteDir);
    ensure_sftp_ready();
    if (!create_remote_directory(fullRemoteDir))
    {
        cerr << "[ERROR] Failed to create remote directory: " << fullRemoteDir << endl;
        return false;
    }
    bool success = true;

#ifdef _WIN32
    string pattern = localDir + "\\*";
    WIN32_FIND_DATA findData;
    HANDLE hFind = FindFirstFile(pattern.c_str(), &findData);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        cerr << "[ERROR] Failed to open local directory: " << localDir << endl;
        return false;
    }
    do {
        string fileName = findData.cFileName;
        if (fileName == "." || fileName == "..") continue;
        string localPath = localDir + "\\" + fileName;
        string remotePath = remoteDir + "/" + fileName;
        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            if (!upload_directory(localPath, remotePath))
            {
                cerr << "[WARN] Failed to upload directory: " << localPath << endl;
                success = false;
            }
        }
        else
        {
            if (!upload_file(localPath, remotePath))
            {
                cerr << "[WARN] Failed to upload file: " << localPath << endl;
                success = false;
            }
        }
    } while (FindNextFile(hFind, &findData) != 0);
    FindClose(hFind);
#else
    DIR* dir = opendir(localDir.c_str());
    if (!dir)
    {
        cerr << "[ERROR] Failed to open local directory: " << localDir << endl;
        return false;
    }
    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr)
    {
        string fileName = entry->d_name;
        if (fileName == "." || fileName == "..") continue;
        string localPath = localDir + "/" + fileName;
        string remotePath = remoteDir + "/" + fileName;
        struct stat entryStat;
        if (stat(localPath.c_str(), &entryStat) != 0)
        {
            cerr << "[WARN] Cannot access path: " << localPath << endl;
            success = false;
            continue;
        }
        if (S_ISDIR(entryStat.st_mode))
        {
            if (!upload_directory(localPath, remotePath))
            {
                cerr << "[WARN] Failed to upload directory: " << localPath << endl;
                success = false;
            }
        }
        else if (S_ISREG(entryStat.st_mode))
        {
            if (!upload_file(localPath, remotePath))
            {
                cerr << "[WARN] Failed to upload file: " << localPath << endl;
                success = false;
            }
        }
        else
            cerr << "[WARN] Skipping unsupported file type: " << localPath << endl;
    }
    closedir(dir);
#endif
    if (success)
        cout << "[INFO] Successfully uploaded directory: " << localDir << endl;
    else
        cerr << "[WARNING] Partial errors occurred during directory upload" << endl;
    return success;
}

bool VASPMATE_SSH::SSH_operator::download_directory_structure(const string& remoteDir, const string& localTempDir)
{
    ensure_sftp_ready();
    if (mkdir(localTempDir.c_str(), 0700) != 0 && errno != EEXIST)
    {
        handle_error("Failed to create local directory: " + localTempDir);
        return false;
    }
    LIBSSH2_SFTP_HANDLE* sftp_handle = libssh2_sftp_opendir(_sftp_session, remoteDir.c_str());
    if (!sftp_handle)
    {
        handle_error("Failed to open remote directory: " + remoteDir);
        return false;
    }
    bool success = true;
    vector<char> buffer(1024 * 1024);
    while (success)
    {
        char filename[512];
        LIBSSH2_SFTP_ATTRIBUTES attrs;
        
        int rc = libssh2_sftp_readdir_ex(sftp_handle, filename, sizeof(filename),
                                        nullptr, 0, &attrs);
        if (rc <= 0) break;  
        string name(filename);
        if (name == "." || name == "..") continue;
        string remotePath = remoteDir + "/" + name;
        string localPath = localTempDir + "/" + name;
        if (LIBSSH2_SFTP_S_ISDIR(attrs.permissions))
        {
            if (!download_directory_structure(remotePath, localPath))
            {
                success = false;
            }
        }
        else
        {
            ofstream local_file(localPath, ios::binary);
            if (!local_file.is_open())
            {
                handle_error("Failed to create local file: " + localPath);
                success = false;
                break;
            }
            LIBSSH2_SFTP_HANDLE* file_handle = libssh2_sftp_open(
                _sftp_session, remotePath.c_str(), LIBSSH2_FXF_READ, 0);
            
            if (!file_handle)
            {
                handle_error("Failed to open remote file: " + remotePath);
                success = false;
                break;
            }
            ssize_t bytes_read;
            while (success && (bytes_read = libssh2_sftp_read(file_handle, buffer.data(), buffer.size())) > 0)
            {
                local_file.write(buffer.data(), bytes_read);
                if (!local_file.good())
                {
                    handle_error("Failed to write to local file: " + localPath);
                    success = false;
                }
            }
            libssh2_sftp_close(file_handle);
            local_file.close();
        }
    }
    libssh2_sftp_closedir(sftp_handle);
    if (!success)
    {
        string command = "rm -rf " + localTempDir;
        system(command.c_str());
    }
    
    return success;
}

bool VASPMATE_SSH::SSH_operator::process_remote_data(const string& remoteDir, const string& commandPattern)
{
    string tempdir = "vaspmate_temp_" + to_string(getpid());
    if (!download_directory_structure(remoteDir, tempdir))
        return false;
    int result = 0;
    string command;
#if defined(__CYGWIN__) || defined(_WIN32)
    try {
        Poco::Pipe outPipe;
        Poco::Pipe errPipe;
        vector<string> args =
        {
            "-NoProfile",
            "-Command",
            "cd '" + tempdir + "'; " + commandPattern
        };
        Poco::ProcessHandle ph = Poco::Process::launch(
            "powershell.exe",
            args,
            nullptr,
            &outPipe,
            &errPipe
        );
        Poco::PipeInputStream istr(outPipe);
        Poco::PipeInputStream estr(errPipe);
        ostringstream outBuf, errBuf;
        Poco::StreamCopier::copyStream(istr, outBuf);
        Poco::StreamCopier::copyStream(estr, errBuf);
        if (!outBuf.str().empty())
            cout << outBuf.str() << flush;
        if (!errBuf.str().empty())
            cerr << errBuf.str() << flush;
        result = ph.wait();
        if (result != 0)
        {
            handle_error("PowerShell command failed (code " + to_string(result) + "): " + errBuf.str());
            vector<string> cleanArgs =
            {
                "-NoProfile",
                "-Command",
                "Remove-Item -Recurse -Force '" + tempdir + "'"
            };
            Poco::Process::launch("powershell.exe", cleanArgs);
            return false;
        }
    }
    catch (const exception& e)
    {
        handle_error(string("Exception running PowerShell: ") + e.what());
        return false;
    }
    {
        vector<string> cleanArgs =
        {
            "-NoProfile",
            "-Command",
            "Remove-Item -Recurse -Force '" + tempdir + "'"
        };
        Poco::Process::launch("powershell.exe", cleanArgs);
    }
#else
    command = "cd " + tempdir + " ; " + commandPattern;
    result = system(command.c_str());
    string cleanup = "rm -rf " + tempdir;
    system(cleanup.c_str());
    if (result != 0)
    {
        handle_error("Shell command failed with code " + to_string(result) + ": " + command);
        return false;
    }
#endif

    return true;
}



string VASPMATE_SSH::SSH_operator::escape_shell_arg(const string& arg) const
{
    if (arg.empty()) return "''";
    bool need_quoting = false;
    for (char c : arg)
    {
        if (!isalnum(c) && c != '@' && c != '%' && c != '+' && c != '=' && c != ':' && c != '/' && c != '.' && c != '-' && c != '_')
        {
            need_quoting = true;
            break;
        }
    }
    if (!need_quoting)
        return arg;
    ostringstream escaped;
    escaped << '\'';
    for (char c : arg)
    {
        if (c == '\'')
            escaped << "'\"'\"'";
        else
            escaped << c;
    }
    escaped << '\'';
    return escaped.str();
}

LIBSSH2_CHANNEL* VASPMATE_SSH::SSH_operator::get_or_create_command_channel()
{
    if (!command_channel_)
    {
        command_channel_ = libssh2_channel_open_session(_session->get_session());
        if (!command_channel_)
        {
            handle_error("Failed to open command channel");
            return nullptr;
        }
        /*if (!_session->is_login_script_executed())
        {
            if (!_session->execute_login_script(command_channel_))
            {
                close_command_channel();
                return nullptr;
            }
            _session->set_login_script_executed(true);
        }*/
    }
    return command_channel_;
}
    
void VASPMATE_SSH::SSH_operator::close_command_channel()
{
    if (command_channel_)
    {
        libssh2_channel_close(command_channel_);
        libssh2_channel_free(command_channel_);
        command_channel_ = nullptr;
    }
}

bool VASPMATE_SSH::SSH_operator::remote_file_exists_and_nonempty(const string& remote_path)
{
    ensure_sftp_ready();
    LIBSSH2_SFTP_HANDLE* file_handle = libssh2_sftp_open(_sftp_session, remote_path.c_str(), LIBSSH2_FXF_READ, 0);
    if (!file_handle)
        return false;
    LIBSSH2_SFTP_ATTRIBUTES attrs;
    if (libssh2_sftp_fstat(file_handle, &attrs) != 0)
    {
        libssh2_sftp_close(file_handle);
        return false;
    }
    bool is_nonempty = (attrs.filesize > 0);
    libssh2_sftp_close(file_handle);
    return is_nonempty;
}

string VASPMATE_SSH::SSH_operator::execute_command(const string& command, bool printResult)
{
    //LIBSSH2_CHANNEL* channel = get_or_create_command_channel();
    LIBSSH2_CHANNEL* channel = libssh2_channel_open_session(_session->get_session());
    if (!channel)
    {
            if (printResult) cerr << "[ERROR] Command channel failed" << endl;
            return "[ERROR]: Channel open failed!";
    }
    string full_command;
    if (!_remote_base_path.empty())
    {
        string safe_path = escape_shell_arg(_remote_base_path);
        full_command = "cd " + safe_path + " && " + command;
    }
    else
    {
        full_command = command;
    }
    if (printResult)
    {
        cout << "Executing: " << command << endl;
    }
    int rc = libssh2_channel_exec(channel, full_command.c_str());
    if (rc != 0)
    {
        libssh2_channel_free(channel);
        handle_error("Command execution failed");
        if (printResult) cerr << "[ERROR] Command execution failed" << endl;
        return "[ERROR]: Command execution failed!";
    }
    string output; string error_output;
    char buffer[4096];
    while (true)
    {
        ssize_t nread = libssh2_channel_read(channel, buffer, sizeof(buffer) - 1);
        if (nread < 0)
        {
            if (nread == LIBSSH2_ERROR_EAGAIN) continue;
            break;
        }
        if (nread == 0) break;
        buffer[nread] = '\0';
        output += buffer;
    }
    while (true)
    {
        ssize_t nread = libssh2_channel_read_stderr(channel, buffer, sizeof(buffer) - 1);
        if (nread < 0)
        {
            if (nread == LIBSSH2_ERROR_EAGAIN) continue;
            break;
        }
        if (nread == 0) break;
        buffer[nread] = '\0';
        error_output += buffer;
    }
    while (libssh2_channel_eof(channel) == 0)
    {
        rc = libssh2_channel_close(channel);
        if (rc == 0) break;
        if (rc != LIBSSH2_ERROR_EAGAIN) break;
    }
    int exitCode = libssh2_channel_get_exit_status(channel);
    libssh2_channel_close(channel);
    libssh2_channel_free(channel);
    if (printResult)
    {
        if (exitCode == 0)
        {
            if (output.empty() && error_output.empty())
                cout << "✓ Command completed!" << endl;
            else if (output.find('\n') == string::npos && output.size() < 80 && error_output.empty())
                cout << "✓ Result: " << output << endl;
            else
            {
                if (!output.empty())
                {
                    cout << "✓ Output:\n" << output;
                    if (output.back() != '\n') cout << endl;
                }
                if (!error_output.empty())
                {
                    cout << "✓ Info (stderr):\n" << error_output;
                    if (error_output.back() != '\n') cout << endl;
                }
            }
        }
        else
        {
            cout << "✗ Command failed with code: " << exitCode << endl;
            if (!error_output.empty())
                cout << "Error details:\n" << error_output;
            else if (!output.empty())
                cout << "Output details:\n" << output;
        }
    }
    return output;
}

string VASPMATE_SSH::SSH_operator::read_file(const string& remote_path)
{
    ensure_sftp_ready();
    LIBSSH2_SFTP_HANDLE* sftp_handle = libssh2_sftp_open(_sftp_session, remote_path.c_str(), LIBSSH2_FXF_READ, 0);
    if (!sftp_handle)
    {
        string error_msg = "Failed to open remote file: " + remote_path;
        handle_error(error_msg);
        throw runtime_error(error_msg);
    }
    string content;
    char buffer[4096];
    int rc;
    try {
        while ((rc = libssh2_sftp_read(sftp_handle, buffer, sizeof(buffer))) > 0)
        {
            content.append(buffer, rc);
        }
        if (rc < 0)
        {
            string error_msg = "Error reading remote file: " + remote_path;
            handle_error(error_msg);
            throw runtime_error(error_msg);
        }
    } catch (...) {
        libssh2_sftp_close(sftp_handle);
        throw;
    }
    libssh2_sftp_close(sftp_handle);
    return content;
}

void VASPMATE_SSH::SSH_operator::run_interactive_session()
{
    // 1. Create session channel for SSH communication
    shell_channel_ = libssh2_channel_open_session(_session->get_session());
    if (!shell_channel_)
    {
        handle_error("Failed to open SSH channel");
        return;
    }
    // 2. Get initial terminal dimensions from local terminal
    int rows, cols;
    terminal_.get_window_size(rows, cols);
    // 3. Request pseudo terminal (PTY) for shell interaction
    if (libssh2_channel_request_pty(shell_channel_, "xterm"))
    {
        handle_error("Failed to request PTY");
        libssh2_channel_free(shell_channel_);
        shell_channel_ = nullptr;
        return;
    }
    // 4. Set initial PTY size (non-fatal if fails)
    if (libssh2_channel_request_pty_size(shell_channel_, cols, rows))
    {
        // Soft error - proceed even if size setting fails
    }
    libssh2_channel_flush(shell_channel_);
    // 5. Launch remote shell on the channel
    if (libssh2_channel_shell(shell_channel_))
    {
        handle_error("Failed to start shell");
        libssh2_channel_free(shell_channel_);
        shell_channel_ = nullptr;
        return;
    }
    if (!_session->is_login_script_executed())
    {
        bool login_script_success = _session->execute_login_script(shell_channel_);
        _session->set_login_script_executed(true);
    }
    cout << "Connected to remote host. Press Ctrl+] to return to local terminal.\n\n";
    char init_buf[1024];
    int attempts = 0;
    const int MAX_ATTEMPTS = 50;
    bool initial_data_received = false;
    while (attempts++ < MAX_ATTEMPTS && !initial_data_received)
    {
        ssize_t nread = libssh2_channel_read(shell_channel_, init_buf, sizeof(init_buf));
        if (nread > 0)
        {
            write(STDOUT_FILENO, init_buf, nread);
            initial_data_received = true;
        }
        else if (nread == LIBSSH2_ERROR_EAGAIN)
        {
            this_thread::sleep_for(chrono::milliseconds(10));
        }
        else if (nread < 0)
        {
            handle_error("Initial channel read error");
            break;
        }
    }
    // 6. Configure local terminal for raw input mode
    terminal_.set_raw_mode();
    // 7. Set non-blocking mode for SSH socket and STDIN
    libssh2_session_set_blocking(_session->get_session(), 0);
#if !defined(_WIN32) && !defined(__MINGW32__)
    fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK);
#else

#endif
    // 8. Main interaction loop variables
    socket_t sock = _session->get_socket_fd();
    fd_set readfds;                // File descriptor set for select()
    timeval timeout{0, 10000};     // 10ms select timeout
    bool exit_requested = false;   // Session termination flag
    char input_buf[1024];          // Local input buffer
    char output_buf[4096];         // Remote output buffer
    bool local_terminal_mode = false; // Toggles between remote/local mode
    // SSH session interaction loop
    while (!exit_requested)
    {
        FD_ZERO(&readfds);
        FD_SET(sock, &readfds);
#if !defined(_WIN32) && !defined(__MINGW32__)
        FD_SET(STDIN_FILENO, &readfds);
        int maxfd = (sock > STDIN_FILENO) ? sock : STDIN_FILENO;
#else
        int maxfd = (int)sock;
#endif
        int rc = select(maxfd + 1, &readfds, nullptr, nullptr, &timeout);
        // Handle terminal window size changes
        if (terminal_.window_changed())
        {
            terminal_.get_window_size(rows, cols);
            if (libssh2_channel_request_pty_size(shell_channel_, cols, rows) == 0)
            {
                libssh2_channel_flush(shell_channel_);
            }
        }
        // Process remote output when in remote mode
        if (!local_terminal_mode)
        {
            while (true)
            {
                ssize_t nread = libssh2_channel_read(shell_channel_, output_buf, sizeof(output_buf));
                if (nread > 0)
                {
                    // Forward remote output to local stdout
                    write(STDOUT_FILENO, output_buf, nread);
                }
                else if (nread == LIBSSH2_ERROR_EAGAIN)
                {
                    // No more data available
                    break;
                }
                else if (nread == 0)
                {
                    // Graceful channel closure
                    exit_requested = true;
                    break;
                }
                else
                {
                    // Critical read error
                    handle_error("Channel read error");
                    exit_requested = true;
                    break;
                }
            }
        }
        // Handle local keyboard input
        bool has_stdin_data = false;
#if !defined(_WIN32) && !defined(__MINGW32__)
        if (FD_ISSET(STDIN_FILENO, &readfds))
        {
            has_stdin_data = true;
        }
#else
        if (_kbhit())
        {
            has_stdin_data = true;
        }
#endif
if (has_stdin_data)
        {
#if !defined(_WIN32) && !defined(__MINGW32__)
            ssize_t count = read(STDIN_FILENO, input_buf, sizeof(input_buf));
#else
            input_buf[0] = _getch();
            ssize_t count = 1;
#endif
            if (count > 0)
            {
                // Check for toggle sequence (Ctrl+], ASCII 0x1D)
                if (count == 1 && input_buf[0] == 0x1D)
                {
                    exit_requested = true;
                }
                // Remote mode input processing
                else
                {
                    // Check for termination sequence (Ctrl+D)
                    if (count == 1 && input_buf[0] == 0x04)
                    {
                        exit_requested = true;
                    }
                    // Send input to remote in non-blocking manner
                    ssize_t nsent = 0;
                    while (nsent < count)
                    {
                        ssize_t n = libssh2_channel_write(shell_channel_, input_buf + nsent, count - nsent);
                        if (n > 0)
                            nsent += n;
                        else if (n == LIBSSH2_ERROR_EAGAIN)
                            this_thread::sleep_for(chrono::milliseconds(10));  // Yield briefly on congestion
                        else
                        {
                            handle_error("Channel write error");
                            exit_requested = true;
                            break;
                        }
                    }
                }
            }
#if !defined(_WIN32) && !defined(__MINGW32__)
            else if (count < 0 && errno != EAGAIN)
            {
                handle_error("STDIN read error");
                exit_requested = true;
            }
#endif
        }
        // Check remote channel closure
        if (!local_terminal_mode && libssh2_channel_eof(shell_channel_))
            exit_requested = true;
    }
    // 9. Resource cleanup sequence
    terminal_.restore_terminal();  // Reset terminal settings
    libssh2_session_set_blocking(_session->get_session(), 1); // Restore blocking mode
#if !defined(_WIN32) && !defined(__MINGW32__)
    fcntl(STDIN_FILENO, F_SETFL, fcntl(STDIN_FILENO, F_GETFL) & ~O_NONBLOCK);
#endif
    // Graceful channel shutdown
    if (shell_channel_)
    {
        libssh2_channel_send_eof(shell_channel_);
        libssh2_channel_close(shell_channel_);
        libssh2_channel_free(shell_channel_);
        shell_channel_ = nullptr;
    }
    cout << "SSH session closed.\n";
}