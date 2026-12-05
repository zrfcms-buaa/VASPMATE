#include "../../include/Error_Recovery_include/RecoveryFileOps.h"
#include "../../include/ssh_include/operator.h"

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

#if defined(_WIN32) && !defined(__CYGWIN__)
#include <direct.h>
#include <process.h>
#else
#include <unistd.h>
#endif

namespace
{
    bool localDirectoryExists(const std::string& path)
    {
        struct stat info;
        return stat(path.c_str(), &info) == 0 &&
               (info.st_mode & S_IFDIR) != 0;
    }

    bool localMakeDirectories(const std::string& path)
    {
        if (path.empty() || localDirectoryExists(path))
            return true;

        const std::size_t slash = path.find_last_of("/\\");
        if (slash != std::string::npos && slash > 0)
        {
            if (!localMakeDirectories(path.substr(0, slash)))
                return false;
        }

#if defined(_WIN32) && !defined(__CYGWIN__)
        if (_mkdir(path.c_str()) == 0 || errno == EEXIST)
            return true;
#else
        if (mkdir(path.c_str(), 0755) == 0 || errno == EEXIST)
            return true;
#endif

        return localDirectoryExists(path);
    }

    std::string localTemporaryPath(const std::string& base)
    {
        static std::atomic<unsigned long> counter(0);

#if defined(_WIN32) && !defined(__CYGWIN__)
        const int pid = _getpid();
#else
        const int pid = static_cast<int>(getpid());
#endif

        std::ostringstream output;
        output << base
               << ".vaspmate.tmp."
               << pid
               << "."
               << std::time(0)
               << "."
               << ++counter;
        return output.str();
    }

    std::string shellQuote(const std::string& value)
    {
        std::string result("'");
        for (std::size_t i = 0; i < value.size(); ++i)
        {
            if (value[i] == '\'')
                result += "'\\''";
            else
                result += value[i];
        }
        result += "'";
        return result;
    }

    bool hasSuccessMarker(const std::string& output)
    {
        return output.find("__VASPMATE_RECOVERY_OK__") !=
               std::string::npos;
    }
}

namespace ERROR_RECOVERY
{
    std::string joinRecoveryPath(
        const std::string& directory,
        const std::string& name)
    {
        if (directory.empty())
            return name;

        const char last = directory[directory.size() - 1];
        if (last == '/' || last == '\\')
            return directory + name;

        return directory + "/" + name;
    }

    std::string recoveryBaseName(const std::string& path)
    {
        const std::size_t slash = path.find_last_of("/\\");
        if (slash == std::string::npos)
            return path;
        return path.substr(slash + 1);
    }

    bool LocalRecoveryFileOps::exists(
        const std::string& path) const
    {
        struct stat info;
        return stat(path.c_str(), &info) == 0;
    }

    bool LocalRecoveryFileOps::readText(
        const std::string& path,
        std::string& content,
        std::string* errorMessage) const
    {
        std::ifstream input(path.c_str(), std::ios::binary);
        if (!input.is_open())
        {
            if (errorMessage)
                *errorMessage = "Cannot open file: " + path;
            return false;
        }

        std::ostringstream buffer;
        buffer << input.rdbuf();

        if (!input.good() && !input.eof())
        {
            if (errorMessage)
                *errorMessage = "Cannot read file: " + path;
            return false;
        }

        content = buffer.str();
        return true;
    }

    bool LocalRecoveryFileOps::writeTextAtomic(
        const std::string& path,
        const std::string& content,
        std::string* errorMessage) const
    {
        const std::string temporary = localTemporaryPath(path);

        std::ofstream output(
            temporary.c_str(),
            std::ios::binary | std::ios::trunc);

        if (!output.is_open())
        {
            if (errorMessage)
                *errorMessage =
                    "Cannot create temporary file: " + temporary;
            return false;
        }

        output.write(
            content.data(),
            static_cast<std::streamsize>(content.size()));
        output.flush();

        if (!output.good())
        {
            output.close();
            std::remove(temporary.c_str());

            if (errorMessage)
                *errorMessage =
                    "Cannot write temporary file: " + temporary;
            return false;
        }

        output.close();

        struct stat info;
        if (stat(path.c_str(), &info) == 0)
            chmod(temporary.c_str(), info.st_mode);

#if defined(_WIN32) && !defined(__CYGWIN__)
        std::remove(path.c_str());
#endif

        if (std::rename(
                temporary.c_str(),
                path.c_str()) != 0)
        {
            std::remove(temporary.c_str());

            if (errorMessage)
                *errorMessage =
                    "Cannot replace file atomically: " + path;
            return false;
        }

        return true;
    }

    bool LocalRecoveryFileOps::appendText(
        const std::string& path,
        const std::string& content,
        std::string* errorMessage) const
    {
        std::ofstream output(
            path.c_str(),
            std::ios::binary | std::ios::app);

        if (!output.is_open())
        {
            if (errorMessage)
                *errorMessage = "Cannot append file: " + path;
            return false;
        }

        output.write(
            content.data(),
            static_cast<std::streamsize>(content.size()));
        output.flush();

        if (!output.good())
        {
            if (errorMessage)
                *errorMessage =
                    "Cannot finish appending file: " + path;
            return false;
        }

        return true;
    }

    bool LocalRecoveryFileOps::createDirectories(
        const std::string& path,
        std::string* errorMessage) const
    {
        if (localMakeDirectories(path))
            return true;

        if (errorMessage)
            *errorMessage =
                "Cannot create directory: " + path;
        return false;
    }

    bool LocalRecoveryFileOps::copyFile(
        const std::string& source,
        const std::string& destination,
        std::string* errorMessage) const
    {
        std::ifstream input(source.c_str(), std::ios::binary);
        if (!input.is_open())
        {
            if (errorMessage)
                *errorMessage = "Cannot read file: " + source;
            return false;
        }

        std::ofstream output(
            destination.c_str(),
            std::ios::binary | std::ios::trunc);

        if (!output.is_open())
        {
            if (errorMessage)
                *errorMessage =
                    "Cannot create backup file: " + destination;
            return false;
        }

        output << input.rdbuf();
        output.flush();

        if (!output.good())
        {
            if (errorMessage)
                *errorMessage =
                    "Cannot copy file to: " + destination;
            return false;
        }

        struct stat info;
        if (stat(source.c_str(), &info) == 0)
            chmod(destination.c_str(), info.st_mode);

        return true;
    }

    bool LocalRecoveryFileOps::moveFile(
        const std::string& source,
        const std::string& destination,
        std::string* errorMessage) const
    {
#if defined(_WIN32) && !defined(__CYGWIN__)
        std::remove(destination.c_str());
#endif

        if (std::rename(
                source.c_str(),
                destination.c_str()) == 0)
            return true;

        if (copyFile(source, destination, errorMessage) &&
            removeFile(source, errorMessage))
            return true;

        if (errorMessage && errorMessage->empty())
            *errorMessage =
                "Cannot move file: " + source +
                " -> " + destination;
        return false;
    }

    bool LocalRecoveryFileOps::removeFile(
        const std::string& path,
        std::string* errorMessage) const
    {
        if (!exists(path))
            return true;

        if (std::remove(path.c_str()) == 0)
            return true;

        if (errorMessage)
            *errorMessage = "Cannot remove file: " + path;
        return false;
    }

    bool LocalRecoveryFileOps::acquireLock(
        const std::string& lockPath,
        std::string* errorMessage) const
    {
#if defined(_WIN32) && !defined(__CYGWIN__)
        if (_mkdir(lockPath.c_str()) == 0)
            return true;
#else
        if (mkdir(lockPath.c_str(), 0755) == 0)
            return true;
#endif

        if (errorMessage)
            *errorMessage =
                "Recovery lock already exists: " + lockPath;
        return false;
    }

    void LocalRecoveryFileOps::releaseLock(
        const std::string& lockPath) const
    {
#if defined(_WIN32) && !defined(__CYGWIN__)
        _rmdir(lockPath.c_str());
#else
        rmdir(lockPath.c_str());
#endif
    }

    SSHRecoveryFileOps::SSHRecoveryFileOps(
        const std::shared_ptr<VASPMATE_SSH::SSH_operator>& sshOps)
        : sshOps_(sshOps)
    {
    }

    bool SSHRecoveryFileOps::runMarkedCommand(
        const std::string& command,
        std::string* output,
        std::string* errorMessage) const
    {
        if (!sshOps_)
        {
            if (errorMessage)
                *errorMessage = "SSH operator is not initialized";
            return false;
        }

        try
        {
            const std::string marked =
                command +
                " && printf '\\n__VASPMATE_RECOVERY_OK__\\n'"
                " || printf '\\n__VASPMATE_RECOVERY_FAIL__\\n'";

            const std::string result =
                sshOps_->execute_command(marked, false);

            if (output)
                *output = result;

            if (hasSuccessMarker(result))
                return true;

            if (errorMessage)
                *errorMessage =
                    "Remote command failed: " + result;
            return false;
        }
        catch (const std::exception& error)
        {
            if (errorMessage)
                *errorMessage =
                    "SSH command failed: " +
                    std::string(error.what());
            return false;
        }
    }

    bool SSHRecoveryFileOps::exists(
        const std::string& path) const
    {
        std::string output;
        std::string error;
        return runMarkedCommand(
            "test -e " + shellQuote(path),
            &output,
            &error);
    }

    bool SSHRecoveryFileOps::readText(
        const std::string& path,
        std::string& content,
        std::string* errorMessage) const
    {
        if (!sshOps_)
        {
            if (errorMessage)
                *errorMessage = "SSH operator is not initialized";
            return false;
        }

        try
        {
            const std::string command =
                "cat -- " + shellQuote(path);

            content =
                sshOps_->execute_command(command, false);

            if (content.size() >= 5 &&
                content.substr(0, 5) == "-ERR_")
            {
                if (errorMessage)
                    *errorMessage =
                        "Cannot read remote file: " + content;
                return false;
            }

            return true;
        }
        catch (const std::exception& error)
        {
            if (errorMessage)
                *errorMessage =
                    "Cannot read remote file: " +
                    std::string(error.what());
            return false;
        }
    }

    bool SSHRecoveryFileOps::writeTextAtomic(
        const std::string& path,
        const std::string& content,
        std::string* errorMessage) const
    {
        if (!sshOps_)
        {
            if (errorMessage)
                *errorMessage = "SSH operator is not initialized";
            return false;
        }

        const std::string localTemporary =
            localTemporaryPath("vaspmate_recovery_upload");
        const std::string remoteTemporary =
            localTemporaryPath(path);

        {
            std::ofstream output(
                localTemporary.c_str(),
                std::ios::binary | std::ios::trunc);

            if (!output.is_open())
            {
                if (errorMessage)
                    *errorMessage =
                        "Cannot create local upload file: " +
                        localTemporary;
                return false;
            }

            output.write(
                content.data(),
                static_cast<std::streamsize>(content.size()));
            output.flush();

            if (!output.good())
            {
                std::remove(localTemporary.c_str());

                if (errorMessage)
                    *errorMessage =
                        "Cannot write local upload file: " +
                        localTemporary;
                return false;
            }
        }

        try
        {
            sshOps_->upload_file(
                localTemporary,
                remoteTemporary);
        }
        catch (const std::exception& error)
        {
            std::remove(localTemporary.c_str());

            if (errorMessage)
                *errorMessage =
                    "Cannot upload remote temporary file: " +
                    std::string(error.what());
            return false;
        }

        std::remove(localTemporary.c_str());

        std::string output;
        const std::string command =
            "if test -e " + shellQuote(path) +
            "; then chmod --reference=" + shellQuote(path) +
            " " + shellQuote(remoteTemporary) +
            " 2>/dev/null || true; fi; "
            "mv -f -- " + shellQuote(remoteTemporary) +
            " " + shellQuote(path);

        if (!runMarkedCommand(
                command,
                &output,
                errorMessage))
        {
            std::string ignored;
            runMarkedCommand(
                "rm -f -- " + shellQuote(remoteTemporary),
                &output,
                &ignored);
            return false;
        }

        return true;
    }

    bool SSHRecoveryFileOps::appendText(
        const std::string& path,
        const std::string& content,
        std::string* errorMessage) const
    {
        std::string previous;
        if (exists(path))
        {
            if (!readText(path, previous, errorMessage))
                return false;
        }

        previous += content;
        return writeTextAtomic(
            path,
            previous,
            errorMessage);
    }

    bool SSHRecoveryFileOps::createDirectories(
        const std::string& path,
        std::string* errorMessage) const
    {
        std::string output;
        return runMarkedCommand(
            "mkdir -p -- " + shellQuote(path),
            &output,
            errorMessage);
    }

    bool SSHRecoveryFileOps::copyFile(
        const std::string& source,
        const std::string& destination,
        std::string* errorMessage) const
    {
        std::string output;
        return runMarkedCommand(
            "cp -p -- " + shellQuote(source) +
            " " + shellQuote(destination),
            &output,
            errorMessage);
    }

    bool SSHRecoveryFileOps::moveFile(
        const std::string& source,
        const std::string& destination,
        std::string* errorMessage) const
    {
        std::string output;
        return runMarkedCommand(
            "mv -f -- " + shellQuote(source) +
            " " + shellQuote(destination),
            &output,
            errorMessage);
    }

    bool SSHRecoveryFileOps::removeFile(
        const std::string& path,
        std::string* errorMessage) const
    {
        std::string output;
        return runMarkedCommand(
            "rm -f -- " + shellQuote(path),
            &output,
            errorMessage);
    }

    bool SSHRecoveryFileOps::acquireLock(
        const std::string& lockPath,
        std::string* errorMessage) const
    {
        std::string output;
        return runMarkedCommand(
            "mkdir -- " + shellQuote(lockPath),
            &output,
            errorMessage);
    }

    void SSHRecoveryFileOps::releaseLock(
        const std::string& lockPath) const
    {
        std::string output;
        std::string ignored;
        runMarkedCommand(
            "rmdir -- " + shellQuote(lockPath),
            &output,
            &ignored);
    }
}
