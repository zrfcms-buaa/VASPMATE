#include "../../include/Error_Recovery_include/RecoveryManager.h"
#include "../../include/Error_Recovery_include/ErrorHandler.h"
#include "../../include/ssh_include/operator.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <regex>
#include <set>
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
    std::string joinPath(const std::string& directory, const std::string& name)
    {
        if (directory.empty()) return name;
        const char last = directory[directory.size() - 1];
        if (last == '/' || last == '\\') return directory + name;
        return directory + "/" + name;
    }

    std::string parentPath(const std::string& path)
    {
        const std::size_t slash = path.find_last_of("/\\");
        if (slash == std::string::npos) return std::string();
        if (slash == 0) return path.substr(0, 1);
        return path.substr(0, slash);
    }

    std::string baseName(const std::string& path)
    {
        const std::size_t slash = path.find_last_of("/\\");
        return slash == std::string::npos ? path : path.substr(slash + 1);
    }

    std::string trim(const std::string& value)
    {
        const std::size_t first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return "";
        const std::size_t last = value.find_last_not_of(" \t\r\n");
        return value.substr(first, last - first + 1);
    }

    std::string lowerCopy(const std::string& value)
    {
        std::string result(value);
        std::transform(result.begin(), result.end(), result.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return result;
    }

    std::string upperCopy(const std::string& value)
    {
        std::string result(value);
        std::transform(result.begin(), result.end(), result.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return result;
    }

    std::vector<std::string> splitLines(const std::string& content)
    {
        std::vector<std::string> lines;
        std::istringstream input(content);
        std::string line;
        while (std::getline(input, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
        }
        return lines;
    }

    std::string joinLines(const std::vector<std::string>& lines)
    {
        std::ostringstream output;
        for (std::size_t i = 0; i < lines.size(); ++i) output << lines[i] << '\n';
        return output.str();
    }

    bool parseIncarLine(const std::string& line,
                        std::string* key,
                        std::string* value,
                        std::string* comment)
    {
        const std::size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#' || line[first] == '!') return false;
        std::size_t commentPos = line.find('#');
        const std::size_t bangPos = line.find('!');
        if (commentPos == std::string::npos || (bangPos != std::string::npos && bangPos < commentPos))
            commentPos = bangPos;
        const std::string body = commentPos == std::string::npos ? line : line.substr(0, commentPos);
        if (comment) *comment = commentPos == std::string::npos ? "" : line.substr(commentPos);
        const std::size_t equal = body.find('=');
        if (equal == std::string::npos) return false;
        const std::string parsedKey = trim(body.substr(0, equal));
        if (parsedKey.empty()) return false;
        if (key) *key = upperCopy(parsedKey);
        if (value) *value = trim(body.substr(equal + 1));
        return true;
    }

    std::string timestampString()
    {
        const std::time_t now = std::time(0);
        std::tm localTime;
#if defined(_WIN32) && !defined(__CYGWIN__)
        localtime_s(&localTime, &now);
#else
        localtime_r(&now, &localTime);
#endif
        char buffer[32];
        std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &localTime);
        return buffer;
    }

    std::string timestampForPath()
    {
        std::string value = timestampString();
        std::replace(value.begin(), value.end(), ':', '-');
        return value;
    }

    int processId()
    {
#if defined(_WIN32) && !defined(__CYGWIN__)
        return _getpid();
#else
        return static_cast<int>(getpid());
#endif
    }

    std::string uniqueLocalTemporaryPath()
    {
        static unsigned long counter = 0;
        const char* tempEnvironment = std::getenv("TMPDIR");
#if defined(_WIN32) && !defined(__CYGWIN__)
        if (!tempEnvironment || !*tempEnvironment) tempEnvironment = std::getenv("TEMP");
        if (!tempEnvironment || !*tempEnvironment) tempEnvironment = std::getenv("TMP");
#endif
        const std::string directory = (tempEnvironment && *tempEnvironment) ? tempEnvironment : ".";
        std::ostringstream name;
        name << ".vaspmate_recovery_" << processId() << "_"
             << static_cast<unsigned long>(std::time(0)) << "_" << ++counter << ".tmp";
        return joinPath(directory, name.str());
    }

    std::string shellQuote(const std::string& value)
    {
        std::string result("'");
        for (std::string::const_iterator it = value.begin(); it != value.end(); ++it)
        {
            if (*it == '\'') result += "'\\''";
            else result += *it;
        }
        result += "'";
        return result;
    }

    bool localPathExists(const std::string& path)
    {
        struct stat info;
        return stat(path.c_str(), &info) == 0;
    }

    bool localDirectoryExists(const std::string& path)
    {
        struct stat info;
        return stat(path.c_str(), &info) == 0 && (info.st_mode & S_IFDIR) != 0;
    }

    bool localMakeDirectories(const std::string& path)
    {
        if (path.empty() || localDirectoryExists(path)) return true;
        const std::string parent = parentPath(path);
        if (!parent.empty() && parent != path && !localMakeDirectories(parent)) return false;
#if defined(_WIN32) && !defined(__CYGWIN__)
        if (_mkdir(path.c_str()) == 0 || errno == EEXIST) return true;
#else
        if (mkdir(path.c_str(), 0755) == 0 || errno == EEXIST) return true;
#endif
        return localDirectoryExists(path);
    }

    class LocalRecoveryFileOps : public ERROR_RECOVERY::RecoveryFileOps
    {
    public:
        bool exists(const std::string& path) const override
        {
            return localPathExists(path);
        }

        bool readText(const std::string& path,
                      std::string* content,
                      std::size_t maxBytes,
                      std::string* errorMessage) const override
        {
            std::ifstream input(path.c_str(), std::ios::binary);
            if (!input.is_open())
            {
                if (errorMessage) *errorMessage = "Cannot read file: " + path;
                return false;
            }
            input.seekg(0, std::ios::end);
            const std::streamoff size = input.tellg();
            if (maxBytes > 0 && size > static_cast<std::streamoff>(maxBytes))
                input.seekg(size - static_cast<std::streamoff>(maxBytes), std::ios::beg);
            else
                input.seekg(0, std::ios::beg);
            std::ostringstream output;
            output << input.rdbuf();
            if (content) *content = output.str();
            return true;
        }

        bool writeTextAtomic(const std::string& path,
                             const std::string& content,
                             std::string* errorMessage) const override
        {
            const std::string parent = parentPath(path);
            if (!parent.empty() && !localMakeDirectories(parent))
            {
                if (errorMessage) *errorMessage = "Cannot create parent directory: " + parent;
                return false;
            }
            std::ostringstream temporaryName;
            temporaryName << path << ".vaspmate.tmp." << processId() << "." << std::time(0);
            const std::string temporary = temporaryName.str();
            std::ofstream output(temporary.c_str(), std::ios::binary | std::ios::trunc);
            if (!output.is_open())
            {
                if (errorMessage) *errorMessage = "Cannot create temporary file: " + temporary;
                return false;
            }
            output.write(content.data(), static_cast<std::streamsize>(content.size()));
            output.flush();
            if (!output.good())
            {
                output.close();
                std::remove(temporary.c_str());
                if (errorMessage) *errorMessage = "Failed while writing temporary file: " + temporary;
                return false;
            }
            output.close();
            struct stat info;
            if (stat(path.c_str(), &info) == 0) chmod(temporary.c_str(), info.st_mode);
#if defined(_WIN32) && !defined(__CYGWIN__)
            std::remove(path.c_str());
#endif
            if (std::rename(temporary.c_str(), path.c_str()) != 0)
            {
                std::remove(temporary.c_str());
                if (errorMessage) *errorMessage = "Atomic replacement failed for: " + path;
                return false;
            }
            return true;
        }

        bool createDirectories(const std::string& path,
                               std::string* errorMessage) const override
        {
            if (localMakeDirectories(path)) return true;
            if (errorMessage) *errorMessage = "Cannot create directory: " + path;
            return false;
        }

        bool copyFile(const std::string& source,
                      const std::string& destination,
                      std::string* errorMessage) const override
        {
            std::ifstream input(source.c_str(), std::ios::binary);
            if (!input.is_open())
            {
                if (errorMessage) *errorMessage = "Cannot open source file: " + source;
                return false;
            }
            const std::string parent = parentPath(destination);
            if (!parent.empty() && !localMakeDirectories(parent))
            {
                if (errorMessage) *errorMessage = "Cannot create destination directory: " + parent;
                return false;
            }
            std::ofstream output(destination.c_str(), std::ios::binary | std::ios::trunc);
            if (!output.is_open())
            {
                if (errorMessage) *errorMessage = "Cannot open destination file: " + destination;
                return false;
            }
            output << input.rdbuf();
            output.flush();
            if (!output.good())
            {
                if (errorMessage) *errorMessage = "Failed while copying file to: " + destination;
                return false;
            }
            struct stat info;
            if (stat(source.c_str(), &info) == 0) chmod(destination.c_str(), info.st_mode);
            return true;
        }

        bool moveFile(const std::string& source,
                      const std::string& destination,
                      std::string* errorMessage) const override
        {
            const std::string parent = parentPath(destination);
            if (!parent.empty() && !localMakeDirectories(parent))
            {
                if (errorMessage) *errorMessage = "Cannot create destination directory: " + parent;
                return false;
            }
            if (std::rename(source.c_str(), destination.c_str()) == 0) return true;
            if (!copyFile(source, destination, errorMessage)) return false;
            if (std::remove(source.c_str()) != 0)
            {
                if (errorMessage) *errorMessage = "Copied but could not remove source file: " + source;
                return false;
            }
            return true;
        }

        bool removeFile(const std::string& path,
                        std::string* errorMessage) const override
        {
            if (!exists(path)) return true;
            if (std::remove(path.c_str()) == 0) return true;
            if (errorMessage) *errorMessage = "Cannot remove file: " + path;
            return false;
        }

        bool appendText(const std::string& path,
                        const std::string& content,
                        std::string* errorMessage) const override
        {
            const std::string parent = parentPath(path);
            if (!parent.empty() && !localMakeDirectories(parent))
            {
                if (errorMessage) *errorMessage = "Cannot create parent directory: " + parent;
                return false;
            }
            std::ofstream output(path.c_str(), std::ios::binary | std::ios::app);
            if (!output.is_open())
            {
                if (errorMessage) *errorMessage = "Cannot append to file: " + path;
                return false;
            }
            output.write(content.data(), static_cast<std::streamsize>(content.size()));
            output.flush();
            if (!output.good())
            {
                if (errorMessage) *errorMessage = "Failed while appending to file: " + path;
                return false;
            }
            return true;
        }

        bool acquireLock(const std::string& lockDirectory,
                         std::string* errorMessage) const override
        {
            const std::string parent = parentPath(lockDirectory);
            if (!parent.empty() && !localMakeDirectories(parent))
            {
                if (errorMessage) *errorMessage = "Cannot create recovery directory: " + parent;
                return false;
            }
#if defined(_WIN32) && !defined(__CYGWIN__)
            if (_mkdir(lockDirectory.c_str()) == 0) return true;
#else
            if (mkdir(lockDirectory.c_str(), 0755) == 0) return true;
#endif
            if (errorMessage) *errorMessage = "Recovery lock already exists: " + lockDirectory;
            return false;
        }

        void releaseLock(const std::string& lockDirectory) const override
        {
#if defined(_WIN32) && !defined(__CYGWIN__)
            _rmdir(lockDirectory.c_str());
#else
            rmdir(lockDirectory.c_str());
#endif
        }
    };

    class SSHRecoveryFileOps : public ERROR_RECOVERY::RecoveryFileOps
    {
    public:
        explicit SSHRecoveryFileOps(
            const std::shared_ptr<VASPMATE_SSH::SSH_operator>& sshOperator)
            : sshOperator_(sshOperator) {}

        bool exists(const std::string& path) const override
        {
            if (!sshOperator_) return false;
            try
            {
                const std::string command =
                    "if [ -e " + shellQuote(path) + " ]; then printf '__VASPMATE_YES__'; "
                    "else printf '__VASPMATE_NO__'; fi";
                return sshOperator_->execute_command(command, false).find("__VASPMATE_YES__") != std::string::npos;
            }
            catch (...) { return false; }
        }

        bool readText(const std::string& path,
                      std::string* content,
                      std::size_t maxBytes,
                      std::string* errorMessage) const override
        {
            if (!sshOperator_)
            {
                if (errorMessage) *errorMessage = "SSH operator is not initialized.";
                return false;
            }
            try
            {
                if (maxBytes == 0)
                {
                    if (content) *content = sshOperator_->read_file(path);
                }
                else
                {
                    const std::string command =
                        "tail -c " + std::to_string(maxBytes) + " " + shellQuote(path) + " 2>/dev/null";
                    if (content) *content = sshOperator_->execute_command(command, false);
                }
                return true;
            }
            catch (const std::exception& exception)
            {
                if (errorMessage) *errorMessage = "Cannot read remote file " + path + ": " + exception.what();
                return false;
            }
        }

        bool writeTextAtomic(const std::string& path,
                             const std::string& content,
                             std::string* errorMessage) const override
        {
            if (!sshOperator_)
            {
                if (errorMessage) *errorMessage = "SSH operator is not initialized.";
                return false;
            }
            const std::string localTemporary = uniqueLocalTemporaryPath();
            const std::string remoteTemporary = path + ".vaspmate.tmp." +
                std::to_string(processId()) + "." + std::to_string(static_cast<long long>(std::time(0)));
            {
                std::ofstream output(localTemporary.c_str(), std::ios::binary | std::ios::trunc);
                if (!output.is_open())
                {
                    if (errorMessage) *errorMessage = "Cannot create local upload file: " + localTemporary;
                    return false;
                }
                output.write(content.data(), static_cast<std::streamsize>(content.size()));
                output.flush();
                if (!output.good())
                {
                    std::remove(localTemporary.c_str());
                    if (errorMessage) *errorMessage = "Cannot write local upload file: " + localTemporary;
                    return false;
                }
            }
            try
            {
                const std::string parent = parentPath(path);
                if (!parent.empty() && !createDirectories(parent, errorMessage))
                {
                    std::remove(localTemporary.c_str());
                    return false;
                }
                sshOperator_->upload_file(localTemporary, remoteTemporary);
                std::remove(localTemporary.c_str());
                const std::string command =
                    "if [ -e " + shellQuote(path) + " ]; then chmod --reference=" + shellQuote(path) + " " +
                    shellQuote(remoteTemporary) + " 2>/dev/null || true; fi; "
                    "mv -f " + shellQuote(remoteTemporary) + " " + shellQuote(path);
                return executeOk(command, errorMessage);
            }
            catch (const std::exception& exception)
            {
                std::remove(localTemporary.c_str());
                if (errorMessage) *errorMessage = "Cannot upload remote file " + path + ": " + exception.what();
                return false;
            }
        }

        bool createDirectories(const std::string& path,
                               std::string* errorMessage) const override
        {
            if (path.empty()) return true;
            return executeOk("mkdir -p " + shellQuote(path), errorMessage);
        }

        bool copyFile(const std::string& source,
                      const std::string& destination,
                      std::string* errorMessage) const override
        {
            const std::string parent = parentPath(destination);
            if (!parent.empty() && !createDirectories(parent, errorMessage)) return false;
            return executeOk("cp -p " + shellQuote(source) + " " + shellQuote(destination), errorMessage);
        }

        bool moveFile(const std::string& source,
                      const std::string& destination,
                      std::string* errorMessage) const override
        {
            const std::string parent = parentPath(destination);
            if (!parent.empty() && !createDirectories(parent, errorMessage)) return false;
            return executeOk("mv -f " + shellQuote(source) + " " + shellQuote(destination), errorMessage);
        }

        bool removeFile(const std::string& path,
                        std::string* errorMessage) const override
        {
            return executeOk("rm -f " + shellQuote(path), errorMessage);
        }

        bool appendText(const std::string& path,
                        const std::string& content,
                        std::string* errorMessage) const override
        {
            if (!sshOperator_)
            {
                if (errorMessage) *errorMessage = "SSH operator is not initialized.";
                return false;
            }
            const std::string localTemporary = uniqueLocalTemporaryPath();
            const std::string remoteTemporary = path + ".append.tmp." +
                std::to_string(processId()) + "." + std::to_string(static_cast<long long>(std::time(0)));
            {
                std::ofstream output(localTemporary.c_str(), std::ios::binary | std::ios::trunc);
                if (!output.is_open())
                {
                    if (errorMessage) *errorMessage = "Cannot create local append file: " + localTemporary;
                    return false;
                }
                output.write(content.data(), static_cast<std::streamsize>(content.size()));
            }
            try
            {
                const std::string parent = parentPath(path);
                if (!parent.empty() && !createDirectories(parent, errorMessage))
                {
                    std::remove(localTemporary.c_str());
                    return false;
                }
                sshOperator_->upload_file(localTemporary, remoteTemporary);
                std::remove(localTemporary.c_str());
                const std::string command =
                    "cat " + shellQuote(remoteTemporary) + " >> " + shellQuote(path) +
                    " && rm -f " + shellQuote(remoteTemporary);
                return executeOk(command, errorMessage);
            }
            catch (const std::exception& exception)
            {
                std::remove(localTemporary.c_str());
                if (errorMessage) *errorMessage = "Cannot append remote file " + path + ": " + exception.what();
                return false;
            }
        }

        bool acquireLock(const std::string& lockDirectory,
                         std::string* errorMessage) const override
        {
            const std::string parent = parentPath(lockDirectory);
            if (!parent.empty() && !createDirectories(parent, errorMessage)) return false;
            if (!sshOperator_)
            {
                if (errorMessage) *errorMessage = "SSH operator is not initialized.";
                return false;
            }
            try
            {
                const std::string command =
                    "if mkdir " + shellQuote(lockDirectory) + " 2>/dev/null; "
                    "then printf '__VASPMATE_LOCKED__'; else printf '__VASPMATE_BUSY__'; fi";
                const std::string output = sshOperator_->execute_command(command, false);
                if (output.find("__VASPMATE_LOCKED__") != std::string::npos) return true;
                if (errorMessage) *errorMessage = "Remote recovery lock already exists: " + lockDirectory;
                return false;
            }
            catch (const std::exception& exception)
            {
                if (errorMessage) *errorMessage = "Cannot acquire remote recovery lock: " + std::string(exception.what());
                return false;
            }
        }

        void releaseLock(const std::string& lockDirectory) const override
        {
            if (!sshOperator_) return;
            try { sshOperator_->execute_command("rmdir " + shellQuote(lockDirectory) + " 2>/dev/null || true", false); }
            catch (...) {}
        }

    private:
        bool executeOk(const std::string& command, std::string* errorMessage) const
        {
            if (!sshOperator_)
            {
                if (errorMessage) *errorMessage = "SSH operator is not initialized.";
                return false;
            }
            try
            {
                const std::string wrapped =
                    "if " + command + "; then printf '__VASPMATE_OK__'; else printf '__VASPMATE_FAIL__'; fi";
                const std::string output = sshOperator_->execute_command(wrapped, false);
                if (output.find("__VASPMATE_OK__") != std::string::npos) return true;
                if (errorMessage) *errorMessage = "Remote command failed: " + command;
                return false;
            }
            catch (const std::exception& exception)
            {
                if (errorMessage) *errorMessage = "Remote command exception: " + std::string(exception.what());
                return false;
            }
        }

        std::shared_ptr<VASPMATE_SSH::SSH_operator> sshOperator_;
    };

    bool readIncar(const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
                   const std::string& path,
                   std::vector<std::string>* lines,
                   std::string* errorMessage)
    {
        std::string content;
        if (!fileOps->readText(path, &content, 0, errorMessage)) return false;
        *lines = splitLines(content);
        return true;
    }

    bool getIncarValue(const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
                       const std::string& incarPath,
                       const std::string& requestedKey,
                       std::string* value)
    {
        std::vector<std::string> lines;
        std::string errorMessage;
        if (!readIncar(fileOps, incarPath, &lines, &errorMessage)) return false;
        const std::string keyUpper = upperCopy(requestedKey);
        bool found = false;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            std::string key, parsedValue;
            if (parseIncarLine(lines[i], &key, &parsedValue, 0) && key == keyUpper)
            {
                if (value) *value = parsedValue;
                found = true;
            }
        }
        return found;
    }

    bool setIncarValue(const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
                       const std::string& incarPath,
                       const std::string& requestedKey,
                       const std::string& requestedValue,
                       std::string* oldValue,
                       std::string* errorMessage)
    {
        std::vector<std::string> lines;
        if (!readIncar(fileOps, incarPath, &lines, errorMessage)) return false;
        const std::string keyUpper = upperCopy(requestedKey);
        bool found = false;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            std::string key, value, comment;
            if (!parseIncarLine(lines[i], &key, &value, &comment) || key != keyUpper) continue;
            if (!found && oldValue) *oldValue = value;
            lines[i] = keyUpper + " = " + requestedValue + (comment.empty() ? "" : " " + comment);
            found = true;
        }
        if (!found)
        {
            if (oldValue) *oldValue = "<unset>";
            lines.push_back(keyUpper + " = " + requestedValue);
        }
        return fileOps->writeTextAtomic(incarPath, joinLines(lines), errorMessage);
    }

    bool unsetIncarValue(const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
                         const std::string& incarPath,
                         const std::string& requestedKey,
                         std::string* oldValue,
                         bool* found,
                         std::string* errorMessage)
    {
        std::vector<std::string> lines;
        if (!readIncar(fileOps, incarPath, &lines, errorMessage)) return false;
        const std::string keyUpper = upperCopy(requestedKey);
        std::vector<std::string> output;
        bool removed = false;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            std::string key, value;
            if (parseIncarLine(lines[i], &key, &value, 0) && key == keyUpper)
            {
                if (!removed && oldValue) *oldValue = value;
                removed = true;
                continue;
            }
            output.push_back(lines[i]);
        }
        if (found) *found = removed;
        if (!removed) return true;
        return fileOps->writeTextAtomic(incarPath, joinLines(output), errorMessage);
    }

    bool extractNbandsFromFile(const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
                               const std::string& path,
                               int* nbands)
    {
        std::string content;
        std::string errorMessage;
        if (!fileOps->readText(path, &content, 2U * 1024U * 1024U, &errorMessage)) return false;
        const std::regex expression("NBANDS\\s*=\\s*([0-9]+)", std::regex_constants::icase);
        std::sregex_iterator current(content.begin(), content.end(), expression);
        const std::sregex_iterator end;
        bool found = false;
        for (; current != end; ++current)
        {
            *nbands = std::atoi((*current)[1].str().c_str());
            found = *nbands > 0;
        }
        return found;
    }

    bool getNbands(const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
                   const std::string& taskDirectory,
                   int* nbands)
    {
        std::string value;
        if (getIncarValue(fileOps, joinPath(taskDirectory, "INCAR"), "NBANDS", &value))
        {
            const int parsed = std::atoi(value.c_str());
            if (parsed > 0) { *nbands = parsed; return true; }
        }
        const char* files[] = { "OUTCAR", "vasp.out", "stdout" };
        for (std::size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
            if (extractNbandsFromFile(fileOps, joinPath(taskDirectory, files[i]), nbands)) return true;
        return false;
    }

    std::string safePathComponent(const std::string& value)
    {
        std::string result;
        for (std::string::const_iterator it = value.begin(); it != value.end(); ++it)
        {
            const unsigned char c = static_cast<unsigned char>(*it);
            if (std::isalnum(c) || *it == '-' || *it == '_' || *it == '.') result += *it;
            else result += '_';
        }
        return result.empty() ? "unknown" : result;
    }

    bool parseDurationSeconds(const std::string& text, long long* seconds)
    {
        const std::string value = trim(text);
        if (value.empty()) return false;
        std::string dayPart;
        std::string clockPart = value;
        const std::size_t dash = value.find('-');
        long long days = 0;
        if (dash != std::string::npos)
        {
            dayPart = value.substr(0, dash);
            clockPart = value.substr(dash + 1);
            days = std::atoll(dayPart.c_str());
        }
        std::vector<long long> fields;
        std::stringstream stream(clockPart);
        std::string field;
        while (std::getline(stream, field, ':')) fields.push_back(std::atoll(field.c_str()));
        if (fields.empty() || fields.size() > 3) return false;
        long long hours = 0, minutes = 0, secs = 0;
        if (fields.size() == 3) { hours = fields[0]; minutes = fields[1]; secs = fields[2]; }
        else if (fields.size() == 2) { minutes = fields[0]; secs = fields[1]; }
        else { minutes = fields[0]; }
        *seconds = days * 86400LL + hours * 3600LL + minutes * 60LL + secs;
        return *seconds > 0;
    }

    std::string formatDuration(long long seconds, bool useDays)
    {
        if (seconds < 1) seconds = 1;
        const long long days = seconds / 86400LL;
        seconds %= 86400LL;
        const long long hours = seconds / 3600LL;
        seconds %= 3600LL;
        const long long minutes = seconds / 60LL;
        const long long secs = seconds % 60LL;
        std::ostringstream output;
        output << std::setfill('0');
        if (useDays || days > 0)
            output << days << '-' << std::setw(2) << hours << ':' << std::setw(2) << minutes << ':' << std::setw(2) << secs;
        else
            output << std::setw(2) << hours << ':' << std::setw(2) << minutes << ':' << std::setw(2) << secs;
        return output.str();
    }

    bool parseMemory(const std::string& text, double* number, std::string* unit)
    {
        const std::regex expression("^\\s*([0-9]+(?:\\.[0-9]+)?)\\s*([A-Za-z]*)\\s*$");
        std::smatch match;
        if (!std::regex_match(text, match, expression)) return false;
        *number = std::atof(match[1].str().c_str());
        *unit = match[2].str();
        return *number > 0.0;
    }

    std::string formatMemory(double number, const std::string& unit)
    {
        const long long rounded = static_cast<long long>(std::ceil(number - 1e-9));
        return std::to_string(rounded) + unit;
    }

    bool replaceRegexValue(std::string* line,
                           const std::regex& expression,
                           double factor,
                           bool duration,
                           bool durationMinutesOnly,
                           std::string* oldValue,
                           std::string* newValue)
    {
        std::smatch match;
        if (!std::regex_search(*line, match, expression)) return false;
        const std::string oldText = match[2].str();
        std::string replacement;
        if (durationMinutesOnly)
        {
            const long long oldMinutes = std::atoll(oldText.c_str());
            if (oldMinutes <= 0) return false;
            replacement = std::to_string(static_cast<long long>(std::ceil(oldMinutes * factor - 1e-9)));
        }
        else if (duration)
        {
            long long oldSeconds = 0;
            if (!parseDurationSeconds(oldText, &oldSeconds)) return false;
            const bool useDays = oldText.find('-') != std::string::npos;
            replacement = formatDuration(static_cast<long long>(std::ceil(oldSeconds * factor - 1e-9)), useDays);
        }
        else
        {
            double number = 0.0;
            std::string unit;
            if (!parseMemory(oldText, &number, &unit)) return false;
            replacement = formatMemory(number * factor, unit);
        }
        *line = match.prefix().str() + match[1].str() + replacement + match[3].str() + match.suffix().str();
        if (oldValue) *oldValue = oldText;
        if (newValue) *newValue = replacement;
        return true;
    }
}

namespace ERROR_RECOVERY
{
    std::shared_ptr<RecoveryFileOps> createLocalRecoveryFileOps()
    {
        return std::shared_ptr<RecoveryFileOps>(new LocalRecoveryFileOps());
    }

    std::shared_ptr<RecoveryFileOps> createSSHRecoveryFileOps(
        const std::shared_ptr<VASPMATE_SSH::SSH_operator>& sshOperator)
    {
        return std::shared_ptr<RecoveryFileOps>(new SSHRecoveryFileOps(sshOperator));
    }

    ScriptResourceAdapter::ScriptResourceAdapter(
        const std::shared_ptr<RecoveryFileOps>& fileOps,
        const std::string& schedulerType)
        : fileOps_(fileOps ? fileOps : createLocalRecoveryFileOps()),
          schedulerType_(lowerCopy(schedulerType)) {}

    bool ScriptResourceAdapter::increaseWalltime(const std::string& submitScript,
                                                 double factor,
                                                 std::string* oldValue,
                                                 std::string* newValue,
                                                 std::string* errorMessage)
    {
        std::string content;
        if (!fileOps_->readText(submitScript, &content, 0, errorMessage)) return false;
        std::vector<std::string> lines = splitLines(content);
        bool changed = false;
        for (std::size_t i = 0; i < lines.size() && !changed; ++i)
        {
            if (schedulerType_ == "slurm" || schedulerType_ == "unknown")
            {
                const std::regex expression("^(\\s*#SBATCH\\s+(?:--time(?:=|\\s+)|-t\\s+))(\\S+)(.*)$", std::regex_constants::icase);
                changed = replaceRegexValue(&lines[i], expression, factor, true, false, oldValue, newValue);
            }
            if (!changed && (schedulerType_ == "pbs" || schedulerType_ == "torque" || schedulerType_ == "qpbs" || schedulerType_ == "unknown"))
            {
                const std::regex expression("^(.*\\bwalltime\\s*=\\s*)([^,\\s]+)(.*)$", std::regex_constants::icase);
                changed = replaceRegexValue(&lines[i], expression, factor, true, false, oldValue, newValue);
            }
            if (!changed && (schedulerType_ == "lsf" || schedulerType_ == "unknown"))
            {
                const std::regex bsubClock("^(\\s*#BSUB\\s+-W\\s+)([0-9]+:[0-9]+)(.*)$", std::regex_constants::icase);
                changed = replaceRegexValue(&lines[i], bsubClock, factor, true, false, oldValue, newValue);
                if (!changed)
                {
                    const std::regex bsubMinutes("^(\\s*#BSUB\\s+-W\\s+)([0-9]+)(.*)$", std::regex_constants::icase);
                    changed = replaceRegexValue(&lines[i], bsubMinutes, factor, false, true, oldValue, newValue);
                }
                if (!changed)
                {
                    const std::regex loadLeveler("^(\\s*#\\s*@\\s*wall_clock_limit\\s*=\\s*)(\\S+)(.*)$", std::regex_constants::icase);
                    changed = replaceRegexValue(&lines[i], loadLeveler, factor, true, false, oldValue, newValue);
                }
            }
        }
        if (!changed)
        {
            if (errorMessage) *errorMessage =
                "No recognized walltime directive was found; submission script was left unchanged.";
            return false;
        }
        return fileOps_->writeTextAtomic(submitScript, joinLines(lines), errorMessage);
    }

    bool ScriptResourceAdapter::increaseMemory(const std::string& submitScript,
                                               double factor,
                                               std::string* oldValue,
                                               std::string* newValue,
                                               std::string* errorMessage)
    {
        std::string content;
        if (!fileOps_->readText(submitScript, &content, 0, errorMessage)) return false;
        std::vector<std::string> lines = splitLines(content);
        bool changed = false;
        for (std::size_t i = 0; i < lines.size() && !changed; ++i)
        {
            if (schedulerType_ == "slurm" || schedulerType_ == "unknown")
            {
                const std::regex expression("^(\\s*#SBATCH\\s+--mem(?:-per-cpu)?(?:=|\\s+))([^\\s]+)(.*)$", std::regex_constants::icase);
                changed = replaceRegexValue(&lines[i], expression, factor, false, false, oldValue, newValue);
            }
            if (!changed && (schedulerType_ == "pbs" || schedulerType_ == "torque" || schedulerType_ == "qpbs" || schedulerType_ == "unknown"))
            {
                const std::regex expression("^(.*(?:^|[,\\s])mem\\s*=\\s*)([^,\\s]+)(.*)$", std::regex_constants::icase);
                changed = replaceRegexValue(&lines[i], expression, factor, false, false, oldValue, newValue);
            }
            if (!changed && (schedulerType_ == "lsf" || schedulerType_ == "unknown"))
            {
                const std::regex bsubM("^(\\s*#BSUB\\s+-M\\s+)([^\\s]+)(.*)$", std::regex_constants::icase);
                changed = replaceRegexValue(&lines[i], bsubM, factor, false, false, oldValue, newValue);
                if (!changed)
                {
                    const std::regex rusage("^(.*rusage\\s*\\[\\s*mem\\s*=\\s*)([^]\\s]+)(.*)$", std::regex_constants::icase);
                    changed = replaceRegexValue(&lines[i], rusage, factor, false, false, oldValue, newValue);
                }
            }
        }
        if (!changed)
        {
            if (errorMessage) *errorMessage =
                "No recognized memory directive was found; submission script was left unchanged.";
            return false;
        }
        return fileOps_->writeTextAtomic(submitScript, joinLines(lines), errorMessage);
    }

    RecoveryManager::RecoveryManager(const std::string& taskDirectory,
                                     const std::string& submitScript,
                                     ResourceRecoveryAdapter* resourceAdapter,
                                     int maxTotalRetries)
        : RecoveryManager(taskDirectory, submitScript, createLocalRecoveryFileOps(),
                          resourceAdapter, maxTotalRetries) {}

    RecoveryManager::RecoveryManager(const std::string& taskDirectory,
                                     const std::string& submitScript,
                                     const std::shared_ptr<RecoveryFileOps>& fileOps,
                                     ResourceRecoveryAdapter* resourceAdapter,
                                     int maxTotalRetries)
        : taskDirectory_(taskDirectory), submitScript_(submitScript),
          fileOps_(fileOps ? fileOps : createLocalRecoveryFileOps()),
          resourceAdapter_(resourceAdapter), recorder_(taskDirectory, fileOps_),
          maxTotalRetries_(maxTotalRetries),
          lockDirectory_(joinPath(joinPath(taskDirectory, "recovery"), ".lock")),
          lockHeld_(false), lastSchedulerReason_(SchedulerFailureReason::Unknown),
          lastErrorAttempt_(0), lastTotalAttempt_(0) {}

    RecoveryManager::~RecoveryManager() { releaseLock(); }

    bool RecoveryManager::acquireLock()
    {
        std::string errorMessage;
        lockHeld_ = fileOps_->acquireLock(lockDirectory_, &errorMessage);
        return lockHeld_;
    }

    void RecoveryManager::releaseLock()
    {
        if (!lockHeld_) return;
        fileOps_->releaseLock(lockDirectory_);
        lockHeld_ = false;
    }

    RecoveryPlan RecoveryManager::buildPlan(const DetectedError& error) const
    {
        RecoveryPlan plan;
        plan.error = error;
        if (!error.matched) { plan.message = "No error was detected."; return plan; }
        if (error.action == RecoveryAction::DetectOnly || error.action == RecoveryAction::Abort)
        { plan.message = "The detected error is configured for manual action."; return plan; }

        if (error.code == ErrorCode::Eddrmm)
        {
            std::string algo;
            if (!getIncarValue(fileOps_, joinPath(taskDirectory_, "INCAR"), "ALGO", &algo))
            { plan.message = "EDDRMM was detected, but ALGO is unset; no safe automatic change applies."; return plan; }
            const std::string normalized = upperCopy(trim(algo));
            if (normalized != "FAST" && normalized != "VERYFAST")
            { plan.message = "EDDRMM was detected, but ALGO is not Fast or VeryFast."; return plan; }
        }

        RecoveryStep step = { error.action, error.target, error.value };
        plan.steps.push_back(step);
        if (error.code == ErrorCode::DfptNcore)
        {
            plan.steps.clear();
            RecoveryStep ncore = { RecoveryAction::UnsetIncar, "NCORE", "" };
            RecoveryStep npar = { RecoveryAction::UnsetIncar, "NPAR", "" };
            plan.steps.push_back(ncore); plan.steps.push_back(npar);
        }
        else if (error.code == ErrorCode::WavecarReadError)
        {
            RecoveryStep istart = { RecoveryAction::SetIncar, "ISTART", "0" };
            plan.steps.push_back(istart);
        }
        plan.requiresBackup = error.action != RecoveryAction::RetryUnchanged;
        plan.allowed = true;
        plan.message = "A recovery plan was generated.";
        return plan;
    }

    bool RecoveryManager::createBackup(const RecoveryPlan& plan,
                                       std::string* backupDirectory,
                                       std::string* errorMessage) const
    {
        if (lastArtifacts_.originalRunDirectory.empty())
        {
            if (errorMessage) *errorMessage = "Recovery attempt directory was not initialized.";
            return false;
        }
        std::set<std::string> files;
        for (std::size_t i = 0; i < plan.steps.size(); ++i)
        {
            switch (plan.steps[i].action)
            {
                case RecoveryAction::SetIncar:
                case RecoveryAction::UnsetIncar:
                case RecoveryAction::IncreaseNbands: files.insert(joinPath(taskDirectory_, "INCAR")); break;
                case RecoveryAction::MoveFile: files.insert(joinPath(taskDirectory_, plan.steps[i].target)); break;
                case RecoveryAction::IncreaseWalltime:
                case RecoveryAction::IncreaseMemory: files.insert(submitScript_); break;
                default: break;
            }
        }
        for (std::set<std::string>::const_iterator it = files.begin(); it != files.end(); ++it)
        {
            if (it->empty()) { if (errorMessage) *errorMessage = "Required file path is empty."; return false; }
            if (!fileOps_->exists(*it))
            {
                if (baseName(*it) == "WAVECAR") continue;
                if (errorMessage) *errorMessage = "Required file does not exist: " + *it;
                return false;
            }
            const std::string destination = joinPath(lastArtifacts_.originalRunDirectory, baseName(*it));
            if (!fileOps_->exists(destination) && !fileOps_->copyFile(*it, destination, errorMessage)) return false;
        }
        if (backupDirectory) *backupDirectory = lastArtifacts_.originalRunDirectory;
        return true;
    }

    bool RecoveryManager::applyPlan(const RecoveryPlan& plan,
                                    const std::string& backupDirectory,
                                    std::vector<FileModification>* modifications,
                                    std::string* errorMessage) const
    {
        const std::string incarPath = joinPath(taskDirectory_, "INCAR");
        bool anyChange = false;
        for (std::size_t i = 0; i < plan.steps.size(); ++i)
        {
            const RecoveryStep& step = plan.steps[i];
            FileModification modification;
            switch (step.action)
            {
                case RecoveryAction::RetryUnchanged: anyChange = true; break;
                case RecoveryAction::SetIncar:
                {
                    std::string oldValue;
                    if (!setIncarValue(fileOps_, incarPath, step.target, step.value, &oldValue, errorMessage)) return false;
                    modification.file = incarPath; modification.key = step.target;
                    modification.oldValue = oldValue; modification.newValue = step.value;
                    modifications->push_back(modification); anyChange = true; break;
                }
                case RecoveryAction::UnsetIncar:
                {
                    std::string oldValue; bool found = false;
                    if (!unsetIncarValue(fileOps_, incarPath, step.target, &oldValue, &found, errorMessage)) return false;
                    if (found)
                    {
                        modification.file = incarPath; modification.key = step.target;
                        modification.oldValue = oldValue; modification.newValue = "<unset>";
                        modifications->push_back(modification); anyChange = true;
                    }
                    break;
                }
                case RecoveryAction::IncreaseNbands:
                {
                    int oldBands = 0;
                    if (!getNbands(fileOps_, taskDirectory_, &oldBands))
                    { if (errorMessage) *errorMessage = "NBANDS is absent from INCAR and could not be extracted from VASP output."; return false; }
                    const double factor = std::atof(step.value.c_str());
                    int newBands = static_cast<int>(std::ceil(oldBands * factor - 1e-9));
                    if (newBands <= oldBands) newBands = oldBands + 1;
                    std::string oldValue;
                    if (!setIncarValue(fileOps_, incarPath, "NBANDS", std::to_string(newBands), &oldValue, errorMessage)) return false;
                    modification.file = incarPath; modification.key = "NBANDS";
                    modification.oldValue = std::to_string(oldBands); modification.newValue = std::to_string(newBands);
                    modifications->push_back(modification); anyChange = true; break;
                }
                case RecoveryAction::MoveFile:
                {
                    const std::string source = joinPath(taskDirectory_, step.target);
                    if (!fileOps_->exists(source)) break;
                    const std::string destination = joinPath(backupDirectory, baseName(source));
                    if (!fileOps_->exists(destination) && !fileOps_->moveFile(source, destination, errorMessage)) return false;
                    else if (fileOps_->exists(destination) && !fileOps_->removeFile(source, errorMessage)) return false;
                    modification.file = source; modification.key = step.target;
                    modification.oldValue = "present"; modification.newValue = "archived in original_failed_run";
                    modifications->push_back(modification); anyChange = true; break;
                }
                case RecoveryAction::IncreaseWalltime:
                {
                    if (!resourceAdapter_) { if (errorMessage) *errorMessage = "No resource adapter was supplied for TIMEOUT recovery."; return false; }
                    std::string oldValue, newValue, adapterError;
                    if (!resourceAdapter_->increaseWalltime(submitScript_, std::atof(step.value.c_str()), &oldValue, &newValue, &adapterError))
                    { if (errorMessage) *errorMessage = adapterError; return false; }
                    modification.file = submitScript_; modification.key = "walltime";
                    modification.oldValue = oldValue; modification.newValue = newValue;
                    modifications->push_back(modification); anyChange = true; break;
                }
                case RecoveryAction::IncreaseMemory:
                {
                    if (!resourceAdapter_) { if (errorMessage) *errorMessage = "No resource adapter was supplied for OOM recovery."; return false; }
                    std::string oldValue, newValue, adapterError;
                    if (!resourceAdapter_->increaseMemory(submitScript_, std::atof(step.value.c_str()), &oldValue, &newValue, &adapterError))
                    { if (errorMessage) *errorMessage = adapterError; return false; }
                    modification.file = submitScript_; modification.key = "memory";
                    modification.oldValue = oldValue; modification.newValue = newValue;
                    modifications->push_back(modification); anyChange = true; break;
                }
                default: if (errorMessage) *errorMessage = "Unsupported recovery action."; return false;
            }
        }
        if (!anyChange) { if (errorMessage) *errorMessage = "The recovery plan did not change any file or resource."; return false; }
        return true;
    }

    bool RecoveryManager::rollback(const RecoveryPlan& plan,
                                   const std::string& backupDirectory,
                                   std::string* errorMessage) const
    {
        bool success = true;
        std::set<std::string> files;
        for (std::size_t i = 0; i < plan.steps.size(); ++i)
        {
            if (plan.steps[i].action == RecoveryAction::SetIncar || plan.steps[i].action == RecoveryAction::UnsetIncar || plan.steps[i].action == RecoveryAction::IncreaseNbands)
                files.insert(joinPath(taskDirectory_, "INCAR"));
            else if (plan.steps[i].action == RecoveryAction::IncreaseWalltime || plan.steps[i].action == RecoveryAction::IncreaseMemory)
                files.insert(submitScript_);
        }
        for (std::set<std::string>::const_iterator it = files.begin(); it != files.end(); ++it)
        {
            const std::string backup = joinPath(backupDirectory, baseName(*it));
            std::string copyError;
            if (fileOps_->exists(backup) && !fileOps_->copyFile(backup, *it, &copyError)) success = false;
        }
        if (!success && errorMessage) *errorMessage = "At least one file could not be restored from backup.";
        return success;
    }

    bool RecoveryManager::writeRecord(const DetectedError& error,
                                      SchedulerFailureReason schedulerReason,
                                      RecoveryStatus status,
                                      bool attempted,
                                      int errorAttempt,
                                      int totalAttempt,
                                      const std::string& oldTaskId,
                                      const std::string& newTaskId,
                                      const std::string& backupDirectory,
                                      const std::vector<FileModification>& modifications,
                                      const std::string& message) const
    {
        RecoveryRecord record;
        record.timestamp = timestampString(); record.taskDirectory = taskDirectory_;
        record.schedulerReason = toString(schedulerReason); record.errorCode = error.code;
        record.errorSource = error.source; record.matchedKeyword = error.keyword;
        record.matchedText = error.context; record.matchedFile = error.file; record.matchedLine = error.lineNumber;
        record.status = status; record.attempted = attempted; record.errorAttempt = errorAttempt; record.totalAttempt = totalAttempt;
        record.backupDirectory = backupDirectory; record.artifacts = lastArtifacts_; record.modifications = modifications;
        record.oldTaskId = oldTaskId; record.newTaskId = newTaskId; record.message = message;
        if (status == RecoveryStatus::ManualActionRequired) record.finalSchedulerState = "MANUAL_ACTION_REQUIRED";
        return recorder_.append(record, 0);
    }

    RecoveryResult RecoveryManager::recover(SchedulerFailureReason schedulerReason,
                                            const std::string& oldTaskId)
    {
        RecoveryResult result; result.historyPath = recorder_.historyPath();
        if (!acquireLock()) { result.status = RecoveryStatus::Busy; result.message = "Another recovery process holds the task lock."; return result; }

        ErrorHandler handler(taskDirectory_, fileOps_);
        const DetectedError error = handler.detectPrimary(schedulerReason);
        lastError_ = error; lastSchedulerReason_ = schedulerReason; result.errorCode = error.code;
        if (!error.matched) { result.status = RecoveryStatus::NoError; result.message = "No known VASP or scheduler error was detected."; return result; }
        if (recorder_.hasFinalRecord(error.code, oldTaskId))
        { result.status = RecoveryStatus::DetectedOnly; result.alreadyProcessed = true; result.message = "This scheduler task has already been processed by error recovery."; return result; }

        std::string artifactError;
        if (!recorder_.createAttempt(error, oldTaskId, &lastArtifacts_, &artifactError) ||
            !recorder_.archiveOriginalInputs(lastArtifacts_, submitScript_, &artifactError))
        {
            result.status = RecoveryStatus::BackupFailed; result.message = artifactError; return result;
        }
        result.artifacts = lastArtifacts_;
        recorder_.appendProcessLog(lastArtifacts_, "Scheduler task " + oldTaskId + " entered a failed state.", 0);
        recorder_.appendProcessLog(lastArtifacts_, "Detected " + toString(error.code) + " in " + error.file + " line " + std::to_string(error.lineNumber) + ".", 0);

        const int previousErrorAttempts = recorder_.countAttempts(error.code);
        const int previousTotalAttempts = recorder_.countTotalAttempts();
        lastErrorAttempt_ = previousErrorAttempts + 1; lastTotalAttempt_ = previousTotalAttempts + 1;

        if (error.action == RecoveryAction::DetectOnly || error.action == RecoveryAction::Abort || error.maxRetries <= 0)
        {
            result.status = RecoveryStatus::ManualActionRequired;
            result.message = "Detected " + toString(error.code) + "; manual action is required.";
            recorder_.archiveOriginalOutputs(lastArtifacts_, error.code, false, 0);
            recorder_.writeErrorReport(lastArtifacts_, error, schedulerReason, oldTaskId, false, result.message, 0);
            recorder_.writeManualAction(lastArtifacts_, error, oldTaskId, 0);
            recorder_.appendProcessLog(lastArtifacts_, "Automatic recovery is disabled; manual_action.txt was written.", 0);
            writeRecord(error, schedulerReason, result.status, false, previousErrorAttempts, previousTotalAttempts,
                        oldTaskId, "", lastArtifacts_.originalRunDirectory, result.modifications, result.message);
            return result;
        }

        if (previousErrorAttempts >= error.maxRetries || previousTotalAttempts >= maxTotalRetries_)
        {
            result.status = RecoveryStatus::RetryLimitReached; result.message = "Recovery retry limit reached for " + toString(error.code) + ".";
            recorder_.archiveOriginalOutputs(lastArtifacts_, error.code, false, 0);
            recorder_.writeErrorReport(lastArtifacts_, error, schedulerReason, oldTaskId, false, result.message, 0);
            recorder_.writeManualAction(lastArtifacts_, error, oldTaskId, 0);
            recorder_.appendProcessLog(lastArtifacts_, result.message, 0);
            writeRecord(error, schedulerReason, result.status, false, previousErrorAttempts, previousTotalAttempts,
                        oldTaskId, "", lastArtifacts_.originalRunDirectory, result.modifications, result.message);
            return result;
        }

        const RecoveryPlan plan = buildPlan(error);
        const bool resourceAction = error.action == RecoveryAction::IncreaseWalltime || error.action == RecoveryAction::IncreaseMemory;
        if ((resourceAction && !resourceAdapter_) || (resourceAction && submitScript_.empty()) || !plan.allowed)
        {
            result.status = RecoveryStatus::ManualActionRequired;
            result.message = !plan.allowed ? plan.message : "No safe submission-script adapter is available.";
            recorder_.archiveOriginalOutputs(lastArtifacts_, error.code, false, 0);
            recorder_.writeErrorReport(lastArtifacts_, error, schedulerReason, oldTaskId, false, result.message, 0);
            recorder_.writeManualAction(lastArtifacts_, error, oldTaskId, 0);
            recorder_.appendProcessLog(lastArtifacts_, result.message, 0);
            writeRecord(error, schedulerReason, result.status, false, previousErrorAttempts, previousTotalAttempts,
                        oldTaskId, "", lastArtifacts_.originalRunDirectory, result.modifications, result.message);
            return result;
        }

        recorder_.writeErrorReport(lastArtifacts_, error, schedulerReason, oldTaskId, true, automaticActionDescription(error.code), 0);
        std::string backupDirectory, errorMessage;
        if (plan.requiresBackup && !createBackup(plan, &backupDirectory, &errorMessage))
        {
            result.status = RecoveryStatus::BackupFailed; result.message = errorMessage;
            recorder_.appendProcessLog(lastArtifacts_, "Backup failed: " + errorMessage, 0);
            writeRecord(error, schedulerReason, result.status, true, lastErrorAttempt_, lastTotalAttempt_, oldTaskId, "",
                        backupDirectory, result.modifications, result.message); return result;
        }
        result.backupDirectory = backupDirectory;
        if (!applyPlan(plan, backupDirectory, &result.modifications, &errorMessage))
        {
            std::string rollbackMessage; if (plan.requiresBackup) rollback(plan, backupDirectory, &rollbackMessage);
            result.status = RecoveryStatus::ModificationFailed; result.message = errorMessage;
            recorder_.appendProcessLog(lastArtifacts_, "Modification failed: " + result.message, 0);
            writeRecord(error, schedulerReason, result.status, true, lastErrorAttempt_, lastTotalAttempt_, oldTaskId, "",
                        backupDirectory, result.modifications, result.message); return result;
        }
        for (std::size_t i = 0; i < result.modifications.size(); ++i)
            recorder_.appendProcessLog(lastArtifacts_, "Modified " + result.modifications[i].key + ": " + result.modifications[i].oldValue + " -> " + result.modifications[i].newValue + ".", 0);
        result.status = RecoveryStatus::ReadyToResubmit;
        result.message = "Recovery changes were applied; task is ready for resubmission.";
        writeRecord(error, schedulerReason, result.status, true, lastErrorAttempt_, lastTotalAttempt_, oldTaskId, "",
                    backupDirectory, result.modifications, result.message);
        return result;
    }

    void RecoveryManager::recordSubmission(RecoveryResult& result,
                                           const std::string& oldTaskId,
                                           const std::string& newTaskId,
                                           bool success,
                                           const std::string& message)
    {
        result.status = success ? RecoveryStatus::Resubmitted : RecoveryStatus::ResubmitFailed;
        result.message = message; result.artifacts = lastArtifacts_;
        recorder_.appendProcessLog(lastArtifacts_, success
            ? "Resubmitted scheduler task " + oldTaskId + " as " + newTaskId + "."
            : "Task resubmission failed.", 0);
        if (!success) recorder_.writeManualAction(lastArtifacts_, lastError_, oldTaskId, 0);
        writeRecord(lastError_, lastSchedulerReason_, result.status, false, lastErrorAttempt_, lastTotalAttempt_,
                    oldTaskId, newTaskId, result.backupDirectory, result.modifications, message);
    }

    bool RecoveryManager::archiveOutputs(const std::string& oldTaskId,
                                         std::string* archiveDirectory,
                                         std::string* errorMessage) const
    {
        (void)oldTaskId;
        if (lastArtifacts_.originalRunDirectory.empty())
        { if (errorMessage) *errorMessage = "Recovery attempt directory is unavailable."; return false; }
        const bool ok = recorder_.archiveOriginalOutputs(lastArtifacts_, lastError_.code, true, errorMessage);
        if (ok) recorder_.appendProcessLog(lastArtifacts_, "Archived the original failed output files before resubmission.", 0);
        if (archiveDirectory) *archiveDirectory = lastArtifacts_.originalRunDirectory;
        return ok;
    }

    bool RecoveryManager::finalizeRecoveredRun(const std::string& newTaskId,
                                            const std::string& finalSchedulerState,
                                            RecoveryResult* result)
{
    if (!result) return false;

    result->historyPath = recorder_.historyPath();

    if (recorder_.hasRecoveryCompleted(newTaskId))
    {
        result->alreadyProcessed = true;
        result->status = RecoveryStatus::RecoveryCompleted;
        return false;
    }

    RecoveryRecord previous;
    if (!recorder_.findResubmittedAttempt(newTaskId, &previous))
        return false;

    recorder_.appendProcessLog(
        previous.artifacts,
        "Recovery task " + newTaskId + " entered " + finalSchedulerState + ".",
        0
    );

    std::string archiveError;
    const bool archiveOk =
        recorder_.archiveRecoveredRun(previous.artifacts, &archiveError);

    if (archiveOk)
    {
        recorder_.appendProcessLog(
            previous.artifacts,
            "Archived the recovered run files.",
            0
        );
    }
    else
    {
        recorder_.appendProcessLog(
            previous.artifacts,
            "Warning: recovered-run artifact archiving was incomplete: " + archiveError,
            0
        );
    }

    RecoveryRecord complete = previous;
    complete.timestamp = timestampString();
    complete.status = RecoveryStatus::RecoveryCompleted;
    complete.finalSchedulerState = finalSchedulerState;
    complete.artifacts = previous.artifacts;

    if (archiveOk)
    {
        complete.message =
            "Recovery completed successfully; original and recovered runs are both available.";
    }
    else
    {
        complete.message =
            "Recovery completed successfully; recovered-run artifact archiving was incomplete: "
            + archiveError;
    }

    recorder_.append(complete, 0);

    result->status = complete.status;
    result->errorCode = complete.errorCode;
    result->message = complete.message;
    result->artifacts = complete.artifacts;

    return true;
}


    bool RecoveryManager::diagnoseCompletedRun(const std::string& taskId,
                                                RecoveryResult* result)
    {
        if (!result) return false;
        result->historyPath = recorder_.historyPath();
        ErrorHandler handler(taskDirectory_, fileOps_);
        const DetectedError error = handler.detectPrimary(SchedulerFailureReason::None);
        if (!error.matched) return false;
        result->errorCode = error.code;
        if (recorder_.hasFinalRecord(error.code, taskId))
        {
            result->alreadyProcessed = true;
            result->status = RecoveryStatus::DetectedOnly;
            return false;
        }
        std::string errorMessage;
        if (!recorder_.createAttempt(error, taskId, &lastArtifacts_, &errorMessage) ||
            !recorder_.archiveOriginalInputs(lastArtifacts_, submitScript_, &errorMessage) ||
            !recorder_.archiveOriginalOutputs(lastArtifacts_, error.code, false, &errorMessage))
        {
            result->status = RecoveryStatus::BackupFailed;
            result->message = errorMessage;
            return true;
        }
        result->artifacts = lastArtifacts_;
        result->status = RecoveryStatus::DetectedOnly;
        result->message = "The completed VASP run contains " + toString(error.code) +
            "; files were archived and no automatic resubmission was performed.";
        recorder_.writeErrorReport(lastArtifacts_, error, SchedulerFailureReason::None,
                                   taskId, false, result->message, 0);
        recorder_.writeManualAction(lastArtifacts_, error, taskId, 0);
        recorder_.appendProcessLog(lastArtifacts_, "The scheduler task completed, but VASP output matched " +
                                   toString(error.code) + ".", 0);
        recorder_.appendProcessLog(lastArtifacts_, "No automatic resubmission was performed for a completed task.", 0);
        lastArtifacts_ = result->artifacts;
        lastError_ = error;
        lastSchedulerReason_ = SchedulerFailureReason::None;
        writeRecord(error, SchedulerFailureReason::None, result->status, false, 0, 0,
                    taskId, "", lastArtifacts_.originalRunDirectory,
                    result->modifications, result->message);
        return true;
    }

}
