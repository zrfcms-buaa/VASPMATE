#include "../../include/Error_Recovery_include/RecoveryManager.h"
#include "../../include/Error_Recovery_include/ErrorHandler.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <regex>
#include <sstream>

namespace
{
    std::string trim(const std::string& value)
    {
        const std::size_t first =
            value.find_first_not_of(" \t\r\n");

        if (first == std::string::npos)
            return "";

        const std::size_t last =
            value.find_last_not_of(" \t\r\n");

        return value.substr(
            first,
            last - first + 1);
    }

    std::string upperCopy(const std::string& value)
    {
        std::string result(value);

        std::transform(
            result.begin(),
            result.end(),
            result.begin(),
            [](unsigned char character)
            {
                return static_cast<char>(
                    std::toupper(character));
            });

        return result;
    }

    std::string currentTimestamp()
    {
        const std::time_t now = std::time(0);
        std::tm localTime;

#if defined(_WIN32) && !defined(__CYGWIN__)
        localtime_s(&localTime, &now);
#else
        localtime_r(&now, &localTime);
#endif

        std::ostringstream output;
        output << std::put_time(
            &localTime,
            "%Y-%m-%dT%H:%M:%S");
        return output.str();
    }

    std::string fileTimestamp()
    {
        const std::time_t now = std::time(0);
        std::tm localTime;

#if defined(_WIN32) && !defined(__CYGWIN__)
        localtime_s(&localTime, &now);
#else
        localtime_r(&now, &localTime);
#endif

        std::ostringstream output;
        output << std::put_time(
            &localTime,
            "%Y%m%d_%H%M%S");
        return output.str();
    }

    std::vector<std::string> splitLines(
        const std::string& content)
    {
        std::vector<std::string> lines;
        std::istringstream input(content);
        std::string line;

        while (std::getline(input, line))
            lines.push_back(line);

        return lines;
    }

    std::string joinLines(
        const std::vector<std::string>& lines)
    {
        std::ostringstream output;

        for (std::size_t index = 0;
             index < lines.size();
             ++index)
            output << lines[index] << '\n';

        return output.str();
    }

    bool parseIncarLine(
        const std::string& line,
        std::string* key,
        std::string* value,
        std::string* comment)
    {
        const std::size_t first =
            line.find_first_not_of(" \t");

        if (first == std::string::npos ||
            line[first] == '#' ||
            line[first] == '!')
            return false;

        std::size_t commentPosition =
            line.find('#');

        const std::size_t bangPosition =
            line.find('!');

        if (commentPosition == std::string::npos ||
            (bangPosition != std::string::npos &&
             bangPosition < commentPosition))
            commentPosition = bangPosition;

        const std::string body =
            commentPosition == std::string::npos
                ? line
                : line.substr(0, commentPosition);

        if (comment)
        {
            *comment =
                commentPosition == std::string::npos
                    ? ""
                    : line.substr(commentPosition);
        }

        const std::size_t equal =
            body.find('=');

        if (equal == std::string::npos)
            return false;

        const std::string parsedKey =
            trim(body.substr(0, equal));

        if (parsedKey.empty())
            return false;

        if (key)
            *key = upperCopy(parsedKey);

        if (value)
            *value = trim(body.substr(equal + 1));

        return true;
    }

    bool getIncarValue(
        const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
        const std::string& incarPath,
        const std::string& requestedKey,
        std::string* value)
    {
        std::string content;
        std::string errorMessage;

        if (!fileOps->readText(
                incarPath,
                content,
                &errorMessage))
            return false;

        const std::string keyUpper =
            upperCopy(requestedKey);

        bool found = false;

        const std::vector<std::string> lines =
            splitLines(content);

        for (std::size_t index = 0;
             index < lines.size();
             ++index)
        {
            std::string key;
            std::string parsedValue;

            if (parseIncarLine(
                    lines[index],
                    &key,
                    &parsedValue,
                    0) &&
                key == keyUpper)
            {
                if (value)
                    *value = parsedValue;
                found = true;
            }
        }

        return found;
    }

    bool setIncarValue(
        const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
        const std::string& incarPath,
        const std::string& requestedKey,
        const std::string& requestedValue,
        std::string* oldValue,
        std::string* errorMessage)
    {
        std::string content;

        if (!fileOps->readText(
                incarPath,
                content,
                errorMessage))
            return false;

        std::vector<std::string> lines =
            splitLines(content);

        const std::string keyUpper =
            upperCopy(requestedKey);

        bool found = false;

        for (std::size_t index = 0;
             index < lines.size();
             ++index)
        {
            std::string key;
            std::string value;
            std::string comment;

            if (!parseIncarLine(
                    lines[index],
                    &key,
                    &value,
                    &comment) ||
                key != keyUpper)
                continue;

            if (!found && oldValue)
                *oldValue = value;

            lines[index] =
                keyUpper +
                " = " +
                requestedValue +
                (comment.empty()
                     ? ""
                     : " " + comment);

            found = true;
        }

        if (!found)
        {
            if (oldValue)
                *oldValue = "<unset>";

            lines.push_back(
                keyUpper +
                " = " +
                requestedValue);
        }

        return fileOps->writeTextAtomic(
            incarPath,
            joinLines(lines),
            errorMessage);
    }

    bool unsetIncarValue(
        const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
        const std::string& incarPath,
        const std::string& requestedKey,
        std::string* oldValue,
        bool* found,
        std::string* errorMessage)
    {
        std::string content;

        if (!fileOps->readText(
                incarPath,
                content,
                errorMessage))
            return false;

        const std::vector<std::string> lines =
            splitLines(content);

        std::vector<std::string> output;
        const std::string keyUpper =
            upperCopy(requestedKey);

        bool removed = false;

        for (std::size_t index = 0;
             index < lines.size();
             ++index)
        {
            std::string key;
            std::string value;

            if (parseIncarLine(
                    lines[index],
                    &key,
                    &value,
                    0) &&
                key == keyUpper)
            {
                if (!removed && oldValue)
                    *oldValue = value;

                removed = true;
                continue;
            }

            output.push_back(lines[index]);
        }

        if (found)
            *found = removed;

        if (!removed)
            return true;

        return fileOps->writeTextAtomic(
            incarPath,
            joinLines(output),
            errorMessage);
    }

    bool parseNbandsFromContent(
        const std::string& content,
        int* bands)
    {
        const std::regex expression(
            "NBANDS\\s*=\\s*([0-9]+)",
            std::regex_constants::icase);

        std::istringstream input(content);
        std::string line;
        std::smatch match;
        bool found = false;

        while (std::getline(input, line))
        {
            if (!std::regex_search(
                    line,
                    match,
                    expression))
                continue;

            const int parsed =
                std::atoi(
                    match[1].str().c_str());

            if (parsed > 0)
            {
                *bands = parsed;
                found = true;
            }
        }

        return found;
    }

    bool getNbands(
        const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
        const std::string& taskDirectory,
        int* bands)
    {
        const std::string incarPath =
            ERROR_RECOVERY::joinRecoveryPath(
                taskDirectory,
                "INCAR");

        std::string value;

        if (getIncarValue(
                fileOps,
                incarPath,
                "NBANDS",
                &value))
        {
            const int parsed =
                std::atoi(value.c_str());

            if (parsed > 0)
            {
                *bands = parsed;
                return true;
            }
        }

        const char* names[] =
        {
            "OUTCAR",
            "vasp.out",
            "stdout"
        };

        for (std::size_t index = 0;
             index < sizeof(names) / sizeof(names[0]);
             ++index)
        {
            const std::string path =
                ERROR_RECOVERY::joinRecoveryPath(
                    taskDirectory,
                    names[index]);

            if (!fileOps->exists(path))
                continue;

            std::string content;
            std::string errorMessage;

            if (fileOps->readText(
                    path,
                    content,
                    &errorMessage) &&
                parseNbandsFromContent(
                    content,
                    bands))
                return true;
        }

        return false;
    }

    bool parseDurationSeconds(
        const std::string& raw,
        long long* seconds)
    {
        std::string value = trim(raw);

        if (value.empty())
            return false;

        long long days = 0;
        const std::size_t dash =
            value.find('-');

        if (dash != std::string::npos)
        {
            days =
                std::atoll(
                    value.substr(0, dash).c_str());
            value = value.substr(dash + 1);
        }

        std::vector<long long> parts;
        std::stringstream stream(value);
        std::string token;

        while (std::getline(stream, token, ':'))
        {
            if (token.empty())
                return false;

            for (std::size_t index = 0;
                 index < token.size();
                 ++index)
            {
                if (!std::isdigit(
                        static_cast<unsigned char>(
                            token[index])))
                    return false;
            }

            parts.push_back(
                std::atoll(token.c_str()));
        }

        long long total =
            days * 86400;

        if (parts.size() == 3)
            total +=
                parts[0] * 3600 +
                parts[1] * 60 +
                parts[2];
        else if (parts.size() == 2)
            total +=
                parts[0] * 3600 +
                parts[1] * 60;
        else if (parts.size() == 1)
            total +=
                parts[0] * 60;
        else
            return false;

        if (total <= 0)
            return false;

        *seconds = total;
        return true;
    }

    std::string formatDuration(
        long long seconds,
        bool useDays,
        bool omitSeconds)
    {
        if (seconds < 60)
            seconds = 60;

        seconds =
            ((seconds + 59) / 60) * 60;

        std::ostringstream output;

        if (useDays)
        {
            const long long days =
                seconds / 86400;
            seconds %= 86400;
            output << days << '-';
        }

        const long long hours =
            seconds / 3600;
        const long long minutes =
            (seconds % 3600) / 60;
        const long long remainingSeconds =
            seconds % 60;

        output
            << std::setfill('0')
            << std::setw(2)
            << hours
            << ':'
            << std::setw(2)
            << minutes;

        if (!omitSeconds)
        {
            output
                << ':'
                << std::setw(2)
                << remainingSeconds;
        }

        return output.str();
    }

    bool increaseDuration(
        const std::string& oldValue,
        double factor,
        std::string* newValue,
        bool lsfStyle)
    {
        if (factor <= 1.0)
            return false;

        const std::string value =
            trim(oldValue);

        if (lsfStyle &&
            value.find(':') == std::string::npos)
        {
            for (std::size_t index = 0;
                 index < value.size();
                 ++index)
            {
                if (!std::isdigit(
                        static_cast<unsigned char>(
                            value[index])))
                    return false;
            }

            const long long minutes =
                std::atoll(value.c_str());

            if (minutes <= 0)
                return false;

            *newValue =
                std::to_string(
                    static_cast<long long>(
                        std::ceil(
                            minutes * factor)));
            return true;
        }

        long long seconds = 0;

        if (!parseDurationSeconds(
                value,
                &seconds))
            return false;

        const long long increased =
            static_cast<long long>(
                std::ceil(
                    seconds * factor));

        *newValue =
            formatDuration(
                increased,
                value.find('-') != std::string::npos,
                lsfStyle &&
                    value.find(':') != std::string::npos &&
                    std::count(
                        value.begin(),
                        value.end(),
                        ':') == 1);

        return true;
    }

    bool increaseNumericValue(
        const std::string& oldValue,
        double factor,
        std::string* newValue)
    {
        const std::string value =
            trim(oldValue);

        if (value.empty() ||
            factor <= 1.0)
            return false;

        std::size_t split = 0;
        bool dotSeen = false;

        while (split < value.size())
        {
            const char character =
                value[split];

            if (std::isdigit(
                    static_cast<unsigned char>(
                        character)))
            {
                ++split;
                continue;
            }

            if (character == '.' &&
                !dotSeen)
            {
                dotSeen = true;
                ++split;
                continue;
            }

            break;
        }

        if (split == 0)
            return false;

        const double number =
            std::atof(
                value.substr(0, split).c_str());

        if (number <= 0)
            return false;

        *newValue =
            std::to_string(
                static_cast<long long>(
                    std::ceil(
                        number * factor))) +
            value.substr(split);

        return true;
    }

    bool replaceByRegex(
        std::vector<std::string>& lines,
        const std::regex& expression,
        double factor,
        bool duration,
        bool lsfStyle,
        std::string& oldValue,
        std::string& newValue)
    {
        for (std::size_t index = 0;
             index < lines.size();
             ++index)
        {
            std::smatch match;

            if (!std::regex_match(
                    lines[index],
                    match,
                    expression))
                continue;

            oldValue = match[2].str();

            const bool increased =
                duration
                    ? increaseDuration(
                          oldValue,
                          factor,
                          &newValue,
                          lsfStyle)
                    : increaseNumericValue(
                          oldValue,
                          factor,
                          &newValue);

            if (!increased)
                return false;

            lines[index] =
                match[1].str() +
                newValue +
                match[3].str();

            return true;
        }

        return false;
    }

    bool increaseScriptResource(
        const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
        const std::string& scriptPath,
        bool walltime,
        double factor,
        std::string& oldValue,
        std::string& newValue,
        std::string* errorMessage)
    {
        std::string content;

        if (!fileOps->readText(
                scriptPath,
                content,
                errorMessage))
            return false;

        std::vector<std::string> lines =
            splitLines(content);

        bool changed = false;

        if (walltime)
        {
            const std::regex slurm(
                "^(\\s*#SBATCH\\s+(?:--time|-t)(?:\\s*=\\s*|\\s+))([^\\s#]+)(.*)$",
                std::regex_constants::icase);

            const std::regex pbs(
                "^(\\s*#PBS\\s+-l\\s+[^#\\n]*?walltime\\s*=\\s*)([^,\\s#]+)(.*)$",
                std::regex_constants::icase);

            const std::regex lsf(
                "^(\\s*#BSUB\\s+-W\\s+)([^\\s#]+)(.*)$",
                std::regex_constants::icase);

            changed =
                replaceByRegex(
                    lines,
                    slurm,
                    factor,
                    true,
                    false,
                    oldValue,
                    newValue) ||
                replaceByRegex(
                    lines,
                    pbs,
                    factor,
                    true,
                    false,
                    oldValue,
                    newValue) ||
                replaceByRegex(
                    lines,
                    lsf,
                    factor,
                    true,
                    true,
                    oldValue,
                    newValue);
        }
        else
        {
            const std::regex slurm(
                "^(\\s*#SBATCH\\s+(?:--mem(?:-per-cpu)?)(?:\\s*=\\s*|\\s+))([^\\s#]+)(.*)$",
                std::regex_constants::icase);

            const std::regex pbs(
                "^(\\s*#PBS\\s+-l\\s+[^#\\n]*?(?:mem|pmem)\\s*=\\s*)([^,\\s#]+)(.*)$",
                std::regex_constants::icase);

            const std::regex lsf(
                "^(\\s*#BSUB\\s+-M\\s+)([^\\s#]+)(.*)$",
                std::regex_constants::icase);

            changed =
                replaceByRegex(
                    lines,
                    slurm,
                    factor,
                    false,
                    false,
                    oldValue,
                    newValue) ||
                replaceByRegex(
                    lines,
                    pbs,
                    factor,
                    false,
                    false,
                    oldValue,
                    newValue) ||
                replaceByRegex(
                    lines,
                    lsf,
                    factor,
                    false,
                    true,
                    oldValue,
                    newValue);
        }

        if (!changed)
        {
            if (errorMessage)
            {
                *errorMessage =
                    walltime
                        ? "No supported walltime directive found in submission script"
                        : "No supported memory directive found in submission script";
            }
            return false;
        }

        return fileOps->writeTextAtomic(
            scriptPath,
            joinLines(lines),
            errorMessage);
    }
}

namespace ERROR_RECOVERY
{
    RecoveryManager::RecoveryManager(
        const std::string& taskDirectory,
        const std::string& submitScript,
        const std::shared_ptr<RecoveryFileOps>& fileOps,
        int maxTotalRetries)
        : taskDirectory_(taskDirectory),
          submitScript_(submitScript),
          recoveryDirectory_(
              joinRecoveryPath(
                  joinRecoveryPath(
                      taskDirectory,
                      ".vaspmate"),
                  "recovery")),
          backupsDirectory_(
              joinRecoveryPath(
                  recoveryDirectory_,
                  "backups")),
          lockPath_(
              joinRecoveryPath(
                  recoveryDirectory_,
                  "recovery.lock")),
          fileOps_(fileOps),
          recorder_(taskDirectory, fileOps),
          maxTotalRetries_(maxTotalRetries),
          lockHeld_(false)
    {
    }

    RecoveryManager::~RecoveryManager()
    {
        releaseLock();
    }

    bool RecoveryManager::acquireLock(
        std::string* errorMessage)
    {
        if (lockHeld_)
            return true;

        if (!fileOps_)
        {
            if (errorMessage)
                *errorMessage =
                    "Recovery file operations are unavailable";
            return false;
        }

        if (!fileOps_->createDirectories(
                recoveryDirectory_,
                errorMessage))
            return false;

        if (!fileOps_->acquireLock(
                lockPath_,
                errorMessage))
            return false;

        lockHeld_ = true;
        return true;
    }

    void RecoveryManager::releaseLock()
    {
        if (!lockHeld_ || !fileOps_)
            return;

        fileOps_->releaseLock(lockPath_);
        lockHeld_ = false;
    }

    bool RecoveryManager::createBackup(
        const DetectedError& detected,
        std::string& backupDirectory,
        std::vector<std::string>& backedUpFiles,
        std::string* errorMessage)
    {
        backedUpFiles.clear();

        if (detected.action == RecoveryAction::RetryUnchanged ||
            detected.action == RecoveryAction::DetectOnly)
        {
            backupDirectory.clear();
            return true;
        }

        backupDirectory =
            joinRecoveryPath(
                backupsDirectory_,
                fileTimestamp() +
                    "_" +
                    toString(detected.code));

        if (!fileOps_->createDirectories(
                backupDirectory,
                errorMessage))
            return false;

        std::vector<std::string> required;

        if (detected.action == RecoveryAction::SetIncar ||
            detected.action == RecoveryAction::UnsetIncar ||
            detected.action == RecoveryAction::IncreaseNbands)
        {
            required.push_back(
                joinRecoveryPath(
                    taskDirectory_,
                    "INCAR"));
        }
        else if (detected.action == RecoveryAction::MoveFile)
        {
            required.push_back(
                joinRecoveryPath(
                    taskDirectory_,
                    "INCAR"));

            required.push_back(
                joinRecoveryPath(
                    taskDirectory_,
                    "WAVECAR"));
        }
        else if (detected.action == RecoveryAction::IncreaseWalltime ||
                 detected.action == RecoveryAction::IncreaseMemory)
        {
            required.push_back(submitScript_);
        }

        for (std::size_t index = 0;
             index < required.size();
             ++index)
        {
            const std::string source =
                required[index];

            if (!fileOps_->exists(source))
            {
                if (detected.action == RecoveryAction::MoveFile &&
                    recoveryBaseName(source) == "WAVECAR")
                    continue;

                if (errorMessage)
                    *errorMessage =
                        "Required file does not exist: " +
                        source;
                return false;
            }

            const std::string destination =
                joinRecoveryPath(
                    backupDirectory,
                    recoveryBaseName(source));

            if (!fileOps_->copyFile(
                    source,
                    destination,
                    errorMessage))
                return false;

            backedUpFiles.push_back(source);
        }

        return true;
    }

    void RecoveryManager::rollback(
        const std::string& backupDirectory,
        const std::vector<std::string>& backedUpFiles)
    {
        if (backupDirectory.empty())
            return;

        for (std::size_t index = 0;
             index < backedUpFiles.size();
             ++index)
        {
            const std::string source =
                joinRecoveryPath(
                    backupDirectory,
                    recoveryBaseName(
                        backedUpFiles[index]));

            if (!fileOps_->exists(source))
                continue;

            std::string ignored;
            fileOps_->copyFile(
                source,
                backedUpFiles[index],
                &ignored);
        }
    }

    bool RecoveryManager::applyRecovery(
        const DetectedError& detected,
        const std::string& backupDirectory,
        std::vector<FileModification>& modifications,
        RecoveryStatus& status,
        std::string* errorMessage)
    {
        modifications.clear();
        status = RecoveryStatus::ReadyToResubmit;

        const std::string incarPath =
            joinRecoveryPath(
                taskDirectory_,
                "INCAR");

        if (detected.action == RecoveryAction::RetryUnchanged)
            return true;

        if (detected.action == RecoveryAction::IncreaseNbands)
        {
            int oldBands = 0;

            if (!getNbands(
                    fileOps_,
                    taskDirectory_,
                    &oldBands))
            {
                if (errorMessage)
                    *errorMessage =
                        "NBANDS was not found in INCAR, OUTCAR, vasp.out, or stdout";
                return false;
            }

            const double factor =
                std::atof(
                    detected.value.c_str());

            int newBands =
                static_cast<int>(
                    std::ceil(
                        oldBands * factor - 1.0e-9));

            if (newBands <= oldBands)
                newBands = oldBands + 1;

            std::string oldValue;

            if (!setIncarValue(
                    fileOps_,
                    incarPath,
                    "NBANDS",
                    std::to_string(newBands),
                    &oldValue,
                    errorMessage))
                return false;

            FileModification item;
            item.file = incarPath;
            item.key = "NBANDS";
            item.oldValue =
                std::to_string(oldBands);
            item.newValue =
                std::to_string(newBands);
            modifications.push_back(item);
            return true;
        }

        if (detected.action == RecoveryAction::SetIncar)
        {
            if (detected.code == ErrorCode::Eddrmm)
            {
                std::string currentAlgo;

                if (!getIncarValue(
                        fileOps_,
                        incarPath,
                        "ALGO",
                        &currentAlgo))
                {
                    status = RecoveryStatus::DetectedOnly;
                    if (errorMessage)
                        *errorMessage =
                            "EDDRMM detected, but ALGO is not explicitly set to Fast or VeryFast";
                    return true;
                }

                const std::string upperAlgo =
                    upperCopy(currentAlgo);

                if (upperAlgo != "FAST" &&
                    upperAlgo != "VERYFAST")
                {
                    status = RecoveryStatus::DetectedOnly;
                    if (errorMessage)
                        *errorMessage =
                            "EDDRMM detected, but ALGO is not Fast or VeryFast";
                    return true;
                }
            }

            std::string oldValue;

            if (!setIncarValue(
                    fileOps_,
                    incarPath,
                    detected.target,
                    detected.value,
                    &oldValue,
                    errorMessage))
                return false;

            FileModification item;
            item.file = incarPath;
            item.key = detected.target;
            item.oldValue = oldValue;
            item.newValue = detected.value;
            modifications.push_back(item);
            return true;
        }

        if (detected.action == RecoveryAction::UnsetIncar)
        {
            const char* keys[] =
            {
                "NCORE",
                "NPAR"
            };

            for (std::size_t index = 0;
                 index < sizeof(keys) / sizeof(keys[0]);
                 ++index)
            {
                std::string oldValue;
                bool found = false;

                if (!unsetIncarValue(
                        fileOps_,
                        incarPath,
                        keys[index],
                        &oldValue,
                        &found,
                        errorMessage))
                    return false;

                if (found)
                {
                    FileModification item;
                    item.file = incarPath;
                    item.key = keys[index];
                    item.oldValue = oldValue;
                    item.newValue = "<unset>";
                    modifications.push_back(item);
                }
            }

            return true;
        }

        if (detected.action == RecoveryAction::MoveFile)
        {
            const std::string wavecarPath =
                joinRecoveryPath(
                    taskDirectory_,
                    "WAVECAR");

            if (fileOps_->exists(wavecarPath))
            {
                if (!fileOps_->removeFile(
                        wavecarPath,
                        errorMessage))
                    return false;

                FileModification wavecar;
                wavecar.file = wavecarPath;
                wavecar.key = "WAVECAR";
                wavecar.oldValue = "present";
                wavecar.newValue =
                    "removed; backup=" +
                    joinRecoveryPath(
                        backupDirectory,
                        "WAVECAR");
                modifications.push_back(wavecar);
            }

            std::string oldValue;

            if (!setIncarValue(
                    fileOps_,
                    incarPath,
                    "ISTART",
                    "0",
                    &oldValue,
                    errorMessage))
                return false;

            FileModification incar;
            incar.file = incarPath;
            incar.key = "ISTART";
            incar.oldValue = oldValue;
            incar.newValue = "0";
            modifications.push_back(incar);
            return true;
        }

        if (detected.action == RecoveryAction::IncreaseWalltime ||
            detected.action == RecoveryAction::IncreaseMemory)
        {
            const bool walltime =
                detected.action ==
                RecoveryAction::IncreaseWalltime;

            std::string oldValue;
            std::string newValue;

            if (!increaseScriptResource(
                    fileOps_,
                    submitScript_,
                    walltime,
                    std::atof(
                        detected.value.c_str()),
                    oldValue,
                    newValue,
                    errorMessage))
                return false;

            FileModification item;
            item.file = submitScript_;
            item.key =
                walltime
                    ? "walltime"
                    : "memory";
            item.oldValue = oldValue;
            item.newValue = newValue;
            modifications.push_back(item);
            return true;
        }

        if (errorMessage)
            *errorMessage =
                "Recovery action is not implemented";
        status = RecoveryStatus::Unsupported;
        return false;
    }

    RecoveryResult RecoveryManager::finishAndRecord(
        const DetectedError& detected,
        SchedulerFailureReason schedulerReason,
        const std::string& oldTaskId,
        RecoveryStatus status,
        bool attempted,
        int errorAttempt,
        int totalAttempt,
        const std::string& backupDirectory,
        const std::vector<FileModification>& modifications,
        const std::string& message)
    {
        RecoveryRecord record;
        record.timestamp = currentTimestamp();
        record.taskDirectory = taskDirectory_;
        record.schedulerReason =
            toString(schedulerReason);
        record.errorCode = detected.code;
        record.errorSource = detected.source;
        record.matchedKeyword = detected.keyword;
        record.matchedFile = detected.file;
        record.matchedLine = detected.lineNumber;
        record.status = status;
        record.attempted = attempted;
        record.errorAttempt = errorAttempt;
        record.totalAttempt = totalAttempt;
        record.backupDirectory = backupDirectory;
        record.modifications = modifications;
        record.oldTaskId = oldTaskId;
        record.message = message;

        std::string recordError;
        recorder_.append(
            record,
            &recordError);

        RecoveryResult result;
        result.status = status;
        result.errorCode = detected.code;
        result.message =
            recordError.empty()
                ? message
                : message +
                    "; history warning: " +
                    recordError;
        result.backupDirectory =
            backupDirectory;
        result.modifications =
            modifications;
        result.historyPath =
            recorder_.historyPath();

        return result;
    }

    RecoveryResult RecoveryManager::recover(
        SchedulerFailureReason schedulerReason,
        const std::string& oldTaskId)
    {
        std::string errorMessage;

        if (!acquireLock(&errorMessage))
        {
            RecoveryResult busy;
            busy.status = RecoveryStatus::Busy;
            busy.errorCode = ErrorCode::UnknownError;
            busy.message = errorMessage;
            busy.historyPath =
                recorder_.historyPath();
            return busy;
        }

        ErrorHandler handler(
            taskDirectory_,
            fileOps_);

        const DetectedError detected =
            handler.detectPrimary(
                schedulerReason);

        if (!detected.matched)
        {
            RecoveryResult result;
            result.status = RecoveryStatus::NoError;
            result.errorCode = ErrorCode::None;
            result.message =
                "No recoverable failure was detected";
            result.historyPath =
                recorder_.historyPath();
            return result;
        }

        const int existingErrorAttempts =
            recorder_.countAttempts(
                detected.code);

        const int existingTotalAttempts =
            recorder_.countTotalAttempts();

        if (recorder_.hasRecordForTask(
                detected.code,
                oldTaskId))
        {
            RecoveryResult handled;
            handled.status = RecoveryStatus::DetectedOnly;
            handled.errorCode = detected.code;
            handled.message =
                "This scheduler task ID has already been processed by error recovery";
            handled.historyPath =
                recorder_.historyPath();
            return handled;
        }

        if (detected.action == RecoveryAction::DetectOnly ||
            detected.action == RecoveryAction::Abort ||
            detected.maxRetries <= 0)
        {
            return finishAndRecord(
                detected,
                schedulerReason,
                oldTaskId,
                RecoveryStatus::DetectedOnly,
                false,
                existingErrorAttempts,
                existingTotalAttempts,
                "",
                std::vector<FileModification>(),
                "Error detected; automatic modification is disabled for this rule");
        }

        if (existingErrorAttempts >= detected.maxRetries ||
            existingTotalAttempts >= maxTotalRetries_)
        {
            return finishAndRecord(
                detected,
                schedulerReason,
                oldTaskId,
                RecoveryStatus::RetryLimitReached,
                false,
                existingErrorAttempts,
                existingTotalAttempts,
                "",
                std::vector<FileModification>(),
                "Recovery retry limit reached");
        }

        std::string backupDirectory;
        std::vector<std::string> backedUpFiles;

        if (!createBackup(
                detected,
                backupDirectory,
                backedUpFiles,
                &errorMessage))
        {
            return finishAndRecord(
                detected,
                schedulerReason,
                oldTaskId,
                RecoveryStatus::BackupFailed,
                false,
                existingErrorAttempts,
                existingTotalAttempts,
                backupDirectory,
                std::vector<FileModification>(),
                errorMessage);
        }

        std::vector<FileModification> modifications;
        RecoveryStatus appliedStatus =
            RecoveryStatus::ReadyToResubmit;

        if (!applyRecovery(
                detected,
                backupDirectory,
                modifications,
                appliedStatus,
                &errorMessage))
        {
            rollback(
                backupDirectory,
                backedUpFiles);

            return finishAndRecord(
                detected,
                schedulerReason,
                oldTaskId,
                appliedStatus == RecoveryStatus::Unsupported
                    ? RecoveryStatus::Unsupported
                    : RecoveryStatus::ModificationFailed,
                false,
                existingErrorAttempts,
                existingTotalAttempts,
                backupDirectory,
                modifications,
                errorMessage);
        }

        if (appliedStatus == RecoveryStatus::DetectedOnly)
        {
            return finishAndRecord(
                detected,
                schedulerReason,
                oldTaskId,
                RecoveryStatus::DetectedOnly,
                false,
                existingErrorAttempts,
                existingTotalAttempts,
                backupDirectory,
                modifications,
                errorMessage);
        }

        return finishAndRecord(
            detected,
            schedulerReason,
            oldTaskId,
            RecoveryStatus::ReadyToResubmit,
            true,
            existingErrorAttempts + 1,
            existingTotalAttempts + 1,
            backupDirectory,
            modifications,
            "Recovery modification completed; task is ready to resubmit");
    }

    bool RecoveryManager::recordSubmission(
        const RecoveryResult& recovery,
        const std::string& oldTaskId,
        const std::string& newTaskId,
        bool submitted,
        const std::string& message)
    {
        RecoveryRecord record;
        record.timestamp = currentTimestamp();
        record.taskDirectory = taskDirectory_;
        record.schedulerReason = "Submission";
        record.errorCode = recovery.errorCode;
        record.errorSource = ErrorSource::Scheduler;
        record.status =
            submitted
                ? RecoveryStatus::Resubmitted
                : RecoveryStatus::ResubmitFailed;
        record.attempted = false;
        record.errorAttempt =
            recorder_.countAttempts(
                recovery.errorCode);
        record.totalAttempt =
            recorder_.countTotalAttempts();
        record.backupDirectory =
            recovery.backupDirectory;
        record.modifications =
            recovery.modifications;
        record.oldTaskId = oldTaskId;
        record.newTaskId = newTaskId;
        record.message = message;

        std::string errorMessage;
        return recorder_.append(
            record,
            &errorMessage);
    }
}
