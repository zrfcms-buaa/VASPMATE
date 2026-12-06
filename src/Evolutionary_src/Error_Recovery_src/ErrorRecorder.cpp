#include "../../include/Error_Recovery_include/ErrorRecorder.h"

#include <sstream>

namespace
{
    std::string jsonEscape(const std::string& value)
    {
        std::ostringstream output;

        for (std::size_t index = 0;
             index < value.size();
             ++index)
        {
            const unsigned char character =
                static_cast<unsigned char>(value[index]);

            switch (character)
            {
                case '\\':
                    output << "\\\\";
                    break;

                case '"':
                    output << "\\\"";
                    break;

                case '\n':
                    output << "\\n";
                    break;

                case '\r':
                    output << "\\r";
                    break;

                case '\t':
                    output << "\\t";
                    break;

                default:
                    if (character < 0x20)
                        output << '?';
                    else
                        output << value[index];
                    break;
            }
        }

        return output.str();
    }

    int countOccurrences(
        const std::string& text,
        const std::string& requiredA,
        const std::string& requiredB)
    {
        std::istringstream input(text);
        std::string line;
        int count = 0;

        while (std::getline(input, line))
        {
            if (line.find(requiredA) != std::string::npos &&
                line.find(requiredB) != std::string::npos)
                ++count;
        }

        return count;
    }
}

namespace ERROR_RECOVERY
{
    ErrorRecorder::ErrorRecorder(
        const std::string& taskDirectory,
        const std::shared_ptr<RecoveryFileOps>& fileOps)
        : taskDirectory_(taskDirectory),
          recoveryDirectory_(
              joinRecoveryPath(
                  joinRecoveryPath(
                      taskDirectory,
                      ".vaspmate"),
                  "recovery")),
          historyPath_(
              joinRecoveryPath(
                  recoveryDirectory_,
                  "history.jsonl")),
          fileOps_(fileOps)
    {
    }

    int ErrorRecorder::countAttempts(
        ErrorCode code) const
    {
        if (!fileOps_ ||
            !fileOps_->exists(historyPath_))
            return 0;

        std::string history;
        std::string errorMessage;

        if (!fileOps_->readText(
                historyPath_,
                history,
                &errorMessage))
            return 0;

        return countOccurrences(
            history,
            "\"error_code\":\"" +
                toString(code) + "\"",
            "\"attempted\":true");
    }

    int ErrorRecorder::countTotalAttempts() const
    {
        if (!fileOps_ ||
            !fileOps_->exists(historyPath_))
            return 0;

        std::string history;
        std::string errorMessage;

        if (!fileOps_->readText(
                historyPath_,
                history,
                &errorMessage))
            return 0;

        std::istringstream input(history);
        std::string line;
        int count = 0;

        while (std::getline(input, line))
        {
            if (line.find("\"attempted\":true") !=
                std::string::npos)
                ++count;
        }

        return count;
    }


    bool ErrorRecorder::hasRecordForTask(
        ErrorCode code,
        const std::string& taskId) const
    {
        if (taskId.empty() ||
            !fileOps_ ||
            !fileOps_->exists(historyPath_))
            return false;

        std::string history;
        std::string errorMessage;

        if (!fileOps_->readText(
                historyPath_,
                history,
                &errorMessage))
            return false;

        const std::string codeToken =
            "\"error_code\":\"" +
            toString(code) +
            "\"";

        const std::string taskToken =
            "\"old_task_id\":\"" +
            jsonEscape(taskId) +
            "\"";

        std::istringstream input(history);
        std::string line;

        while (std::getline(input, line))
        {
            if (line.find(codeToken) != std::string::npos &&
                line.find(taskToken) != std::string::npos)
                return true;
        }

        return false;
    }

    bool ErrorRecorder::append(
        const RecoveryRecord& record,
        std::string* errorMessage) const
    {
        if (!fileOps_)
        {
            if (errorMessage)
                *errorMessage =
                    "Recovery file operations are not available";
            return false;
        }

        if (!fileOps_->createDirectories(
                recoveryDirectory_,
                errorMessage))
            return false;

        std::ostringstream output;

        output
            << "{"
            << "\"timestamp\":\""
            << jsonEscape(record.timestamp)
            << "\","
            << "\"task_directory\":\""
            << jsonEscape(record.taskDirectory)
            << "\","
            << "\"scheduler_reason\":\""
            << jsonEscape(record.schedulerReason)
            << "\","
            << "\"error_code\":\""
            << jsonEscape(toString(record.errorCode))
            << "\","
            << "\"error_source\":\""
            << jsonEscape(toString(record.errorSource))
            << "\","
            << "\"matched_keyword\":\""
            << jsonEscape(record.matchedKeyword)
            << "\","
            << "\"matched_file\":\""
            << jsonEscape(record.matchedFile)
            << "\","
            << "\"matched_line\":"
            << record.matchedLine
            << ","
            << "\"status\":\""
            << jsonEscape(toString(record.status))
            << "\","
            << "\"attempted\":"
            << (record.attempted ? "true" : "false")
            << ","
            << "\"error_attempt\":"
            << record.errorAttempt
            << ","
            << "\"total_attempt\":"
            << record.totalAttempt
            << ","
            << "\"backup_directory\":\""
            << jsonEscape(record.backupDirectory)
            << "\","
            << "\"old_task_id\":\""
            << jsonEscape(record.oldTaskId)
            << "\","
            << "\"new_task_id\":\""
            << jsonEscape(record.newTaskId)
            << "\","
            << "\"message\":\""
            << jsonEscape(record.message)
            << "\","
            << "\"modifications\":[";

        for (std::size_t index = 0;
             index < record.modifications.size();
             ++index)
        {
            if (index != 0)
                output << ",";

            const FileModification& item =
                record.modifications[index];

            output
                << "{"
                << "\"file\":\""
                << jsonEscape(item.file)
                << "\","
                << "\"key\":\""
                << jsonEscape(item.key)
                << "\","
                << "\"old_value\":\""
                << jsonEscape(item.oldValue)
                << "\","
                << "\"new_value\":\""
                << jsonEscape(item.newValue)
                << "\""
                << "}";
        }

        output << "]}\n";

        return fileOps_->appendText(
            historyPath_,
            output.str(),
            errorMessage);
    }
}
