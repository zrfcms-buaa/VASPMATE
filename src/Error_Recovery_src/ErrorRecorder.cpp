#include "../../include/Error_Recovery_include/ErrorRecorder.h"

#include <algorithm>
#include <ctime>
#include <sstream>
#include <vector>

namespace
{
    std::string joinPath(const std::string& directory, const std::string& name)
    {
        if (directory.empty()) return name;
        const char last = directory[directory.size() - 1];
        if (last == '/' || last == '\\') return directory + name;
        return directory + "/" + name;
    }

    std::string baseName(const std::string& path)
    {
        const std::size_t slash = path.find_last_of("/\\");
        return slash == std::string::npos ? path : path.substr(slash + 1);
    }

    std::string jsonEscape(const std::string& text)
    {
        std::ostringstream out;
        for (std::string::const_iterator it = text.begin(); it != text.end(); ++it)
        {
            switch (*it)
            {
                case '\\': out << "\\\\"; break;
                case '"': out << "\\\""; break;
                case '\n': out << "\\n"; break;
                case '\r': out << "\\r"; break;
                case '\t': out << "\\t"; break;
                default: out << *it; break;
            }
        }
        return out.str();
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
        const std::time_t now = std::time(0);
        std::tm localTime;
#if defined(_WIN32) && !defined(__CYGWIN__)
        localtime_s(&localTime, &now);
#else
        localtime_r(&now, &localTime);
#endif
        char buffer[32];
        std::strftime(buffer, sizeof(buffer), "%Y%m%d_%H%M%S", &localTime);
        return buffer;
    }

    std::string safePathComponent(const std::string& value)
    {
        std::string result(value.empty() ? "unknown" : value);
        for (std::size_t i = 0; i < result.size(); ++i)
            if (!(std::isalnum(static_cast<unsigned char>(result[i])) || result[i] == '-' || result[i] == '_'))
                result[i] = '_';
        return result;
    }

    std::string extractJsonString(const std::string& line, const std::string& key)
    {
        const std::string token = "\"" + key + "\":\"";
        std::size_t pos = line.find(token);
        if (pos == std::string::npos) return std::string();
        pos += token.size();
        std::string value;
        bool escaped = false;
        for (; pos < line.size(); ++pos)
        {
            const char c = line[pos];
            if (escaped)
            {
                if (c == 'n') value += '\n';
                else if (c == 'r') value += '\r';
                else if (c == 't') value += '\t';
                else value += c;
                escaped = false;
            }
            else if (c == '\\') escaped = true;
            else if (c == '"') break;
            else value += c;
        }
        return value;
    }

    ERROR_RECOVERY::ErrorCode errorCodeFromString(const std::string& value)
    {
        using namespace ERROR_RECOVERY;
        for (int i = static_cast<int>(ErrorCode::None); i <= static_cast<int>(ErrorCode::UnknownError); ++i)
        {
            const ErrorCode code = static_cast<ErrorCode>(i);
            if (toString(code) == value) return code;
        }
        return ErrorCode::UnknownError;
    }

    bool copyKnownFiles(const std::shared_ptr<ERROR_RECOVERY::RecoveryFileOps>& fileOps,
                        const std::string& sourceDirectory,
                        const std::string& destinationDirectory,
                        const std::vector<std::string>& files,
                        bool moveFiles,
                        std::string* errorMessage)
    {
        if (!fileOps->createDirectories(destinationDirectory, errorMessage)) return false;
        for (std::size_t i = 0; i < files.size(); ++i)
        {
            const std::string source = joinPath(sourceDirectory, files[i]);
            if (!fileOps->exists(source)) continue;
            const std::string destination = joinPath(destinationDirectory, files[i]);
            const bool ok = moveFiles
                ? fileOps->moveFile(source, destination, errorMessage)
                : fileOps->copyFile(source, destination, errorMessage);
            if (!ok) return false;
        }
        return true;
    }
}

namespace ERROR_RECOVERY
{
    ErrorRecorder::ErrorRecorder(const std::string& taskDirectory,
                                 const std::shared_ptr<RecoveryFileOps>& fileOps)
        : taskDirectory_(taskDirectory),
          recoveryDirectory_(joinPath(taskDirectory, "recovery")),
          historyPath_(joinPath(recoveryDirectory_, "history.jsonl")),
          legacyHistoryPath_(joinPath(joinPath(joinPath(taskDirectory, ".vaspmate"), "recovery"), "history.jsonl")),
          fileOps_(fileOps ? fileOps : createLocalRecoveryFileOps()) {}

    std::string ErrorRecorder::readHistory() const
    {
        std::string content, legacy, errorMessage;
        fileOps_->readText(historyPath_, &content, 0, &errorMessage);
        errorMessage.clear();
        if (fileOps_->readText(legacyHistoryPath_, &legacy, 0, &errorMessage) && !legacy.empty())
        {
            if (!content.empty() && content[content.size() - 1] != '\n') content += '\n';
            content += legacy;
        }
        return content;
    }

    int ErrorRecorder::countAttempts(ErrorCode code) const
    {
        const std::string content = readHistory();
        const std::string codeToken = "\"error_code\":\"" + toString(code) + "\"";
        int count = 0; std::istringstream input(content); std::string line;
        while (std::getline(input, line))
            if (line.find(codeToken) != std::string::npos && line.find("\"attempted\":true") != std::string::npos) ++count;
        return count;
    }

    int ErrorRecorder::countTotalAttempts() const
    {
        const std::string content = readHistory();
        int count = 0; std::istringstream input(content); std::string line;
        while (std::getline(input, line)) if (line.find("\"attempted\":true") != std::string::npos) ++count;
        return count;
    }

    bool ErrorRecorder::hasFinalRecord(ErrorCode code, const std::string& taskId) const
    {
        if (taskId.empty()) return false;
        const std::string content = readHistory();
        const std::string codeToken = "\"error_code\":\"" + toString(code) + "\"";
        const std::string idToken = "\"old_task_id\":\"" + taskId + "\"";
        const char* statuses[] = { "ManualActionRequired", "DetectedOnly", "RetryLimitReached", "BackupFailed", "ModificationFailed", "ResubmitFailed", "Unsupported", "Resubmitted", "RecoveryCompleted" };
        std::istringstream input(content); std::string line;
        while (std::getline(input, line))
        {
            if (line.find(codeToken) == std::string::npos || line.find(idToken) == std::string::npos) continue;
            for (std::size_t i = 0; i < sizeof(statuses)/sizeof(statuses[0]); ++i)
                if (line.find("\"status\":\"" + std::string(statuses[i]) + "\"") != std::string::npos) return true;
        }
        return false;
    }

    bool ErrorRecorder::hasRecoveryCompleted(const std::string& newTaskId) const
    {
        const std::string content = readHistory();
        const std::string idToken = "\"new_task_id\":\"" + newTaskId + "\"";
        std::istringstream input(content);
        std::string line;
        while (std::getline(input, line))
            if (line.find(idToken) != std::string::npos &&
                line.find("\"status\":\"RecoveryCompleted\"") != std::string::npos) return true;
        return false;
    }

    bool ErrorRecorder::createAttempt(const DetectedError& error,
                                      const std::string& oldTaskId,
                                      RecoveryArtifacts* artifacts,
                                      std::string* errorMessage) const
    {
        if (!artifacts) return false;
        const std::string attemptsRoot = joinPath(recoveryDirectory_, "attempts");
        if (!fileOps_->createDirectories(attemptsRoot, errorMessage)) return false;
        const std::string base = joinPath(attemptsRoot, timestampForPath() + "_" + safePathComponent(oldTaskId) + "_" + toString(error.code));
        std::string attempt = base; int suffix = 1;
        while (fileOps_->exists(attempt)) attempt = base + "_" + std::to_string(suffix++);
        artifacts->attemptDirectory = attempt;
        artifacts->originalRunDirectory = joinPath(attempt, "original_failed_run");
        artifacts->recoveredRunDirectory = joinPath(attempt, "recovered_run");
        artifacts->errorReportFile = joinPath(attempt, "error_report.txt");
        artifacts->manualActionFile = joinPath(attempt, "manual_action.txt");
        artifacts->processLogFile = joinPath(attempt, "recovery_process.log");
        artifacts->attemptJsonFile = joinPath(attempt, "attempt.json");
        artifacts->latestRecoveryFile = joinPath(recoveryDirectory_, "latest_recovery.txt");
        return fileOps_->createDirectories(artifacts->originalRunDirectory, errorMessage) &&
               fileOps_->createDirectories(artifacts->recoveredRunDirectory, errorMessage);
    }

    bool ErrorRecorder::archiveOriginalInputs(const RecoveryArtifacts& artifacts,
                                              const std::string& submitScript,
                                              std::string* errorMessage) const
    {
        const char* names[] = { "INCAR", "POSCAR", "KPOINTS", "POTCAR" };
        for (std::size_t i = 0; i < sizeof(names)/sizeof(names[0]); ++i)
        {
            const std::string source = joinPath(taskDirectory_, names[i]);
            if (fileOps_->exists(source) && !fileOps_->copyFile(source, joinPath(artifacts.originalRunDirectory, names[i]), errorMessage)) return false;
        }
        if (!submitScript.empty() && fileOps_->exists(submitScript))
            if (!fileOps_->copyFile(submitScript, joinPath(artifacts.originalRunDirectory, baseName(submitScript)), errorMessage)) return false;
        return true;
    }

    bool ErrorRecorder::archiveOriginalOutputs(const RecoveryArtifacts& artifacts,
                                               ErrorCode code,
                                               bool moveFiles,
                                               std::string* errorMessage) const
    {
        std::vector<std::string> files;
        const char* names[] = { "OUTCAR", "OSZICAR", "vasprun.xml", "vasp.out", "vasp.err", "stdout", "stderr", "REPORT", "CONTCAR", "EIGENVAL", "IBZKPT", "XDATCAR", "DYNMAT", "DOSCAR", "PCDAT" };
        files.assign(names, names + sizeof(names)/sizeof(names[0]));
        if (code == ErrorCode::WavecarReadError) files.push_back("WAVECAR");
        return copyKnownFiles(fileOps_, taskDirectory_, artifacts.originalRunDirectory, files, moveFiles, errorMessage);
    }

    bool ErrorRecorder::archiveRecoveredRun(const RecoveryArtifacts& artifacts,
                                            std::string* errorMessage) const
    {
        const char* names[] = { "INCAR", "POSCAR", "KPOINTS", "OUTCAR", "OSZICAR", "vasprun.xml", "vasp.out", "vasp.err", "REPORT", "CONTCAR", "EIGENVAL", "IBZKPT", "XDATCAR", "DYNMAT", "DOSCAR", "PCDAT" };
        const std::vector<std::string> files(names, names + sizeof(names)/sizeof(names[0]));
        return copyKnownFiles(fileOps_, taskDirectory_, artifacts.recoveredRunDirectory, files, false, errorMessage);
    }

    bool ErrorRecorder::writeErrorReport(const RecoveryArtifacts& artifacts,
                                         const DetectedError& error,
                                         SchedulerFailureReason schedulerReason,
                                         const std::string& oldTaskId,
                                         bool automaticRecovery,
                                         const std::string& decisionMessage,
                                         std::string* errorMessage) const
    {
        std::ostringstream out;
        out << "VASPMATE ERROR REPORT\n\n"
            << "Task directory:\n" << taskDirectory_ << "\n\n"
            << "Failed scheduler task ID:\n" << oldTaskId << "\n\n"
            << "Scheduler reason:\n" << toString(schedulerReason) << "\n\n"
            << "Detected error:\n" << toString(error.code) << "\n\n"
            << "Probable cause:\n" << probableCause(error.code) << "\n\n"
            << "Matched file:\n" << error.file << "\n\n"
            << "Matched line:\n" << error.lineNumber << "\n\n"
            << "Matched keyword:\n" << error.keyword << "\n\n"
            << "Matched text:\n" << error.context << "\n\n"
            << "Automatic recovery:\n" << (automaticRecovery ? "Enabled" : "Disabled") << "\n\n"
            << "Decision:\n" << decisionMessage << "\n\n";
        if (automaticRecovery) out << "Planned action:\n" << automaticActionDescription(error.code) << "\n\n";
        else out << "Suggested action:\n" << suggestedAction(error.code) << "\n\n";
        out << "Original failed run:\n" << artifacts.originalRunDirectory << "\n\n"
            << "Recovery process log:\n" << artifacts.processLogFile << "\n";
        return fileOps_->writeTextAtomic(artifacts.errorReportFile, out.str(), errorMessage);
    }

    bool ErrorRecorder::writeManualAction(const RecoveryArtifacts& artifacts,
                                          const DetectedError& error,
                                          const std::string& oldTaskId,
                                          std::string* errorMessage) const
    {
        std::ostringstream out;
        out << "VASPMATE MANUAL ACTION REQUIRED\n\n"
            << "Task ID:\n" << oldTaskId << "\n\n"
            << "Error:\n" << toString(error.code) << "\n\n"
            << "File:\n" << error.file << "\n\n"
            << "Line:\n" << error.lineNumber << "\n\n"
            << "Matched text:\n" << error.context << "\n\n"
            << "Why the task stopped:\n" << probableCause(error.code) << "\n\n"
            << "Suggested action:\n" << suggestedAction(error.code) << "\n\n"
            << "Automatic modification:\nNot performed\n\n"
            << "Automatic resubmission:\nNot performed\n\n"
            << "Original failed run:\n" << artifacts.originalRunDirectory << "\n";
        return fileOps_->writeTextAtomic(artifacts.manualActionFile, out.str(), errorMessage);
    }

    bool ErrorRecorder::appendProcessLog(const RecoveryArtifacts& artifacts,
                                         const std::string& message,
                                         std::string* errorMessage) const
    {
        return fileOps_->appendText(artifacts.processLogFile, "[" + timestampString() + "] " + message + "\n", errorMessage);
    }

    bool ErrorRecorder::writeAttemptJson(const RecoveryArtifacts& artifacts,
                                         const RecoveryRecord& record,
                                         std::string* errorMessage) const
    {
        std::ostringstream out;
        out << "{\n"
            << "  \"timestamp\": \"" << jsonEscape(record.timestamp) << "\",\n"
            << "  \"task_directory\": \"" << jsonEscape(record.taskDirectory) << "\",\n"
            << "  \"error_code\": \"" << toString(record.errorCode) << "\",\n"
            << "  \"status\": \"" << toString(record.status) << "\",\n"
            << "  \"old_task_id\": \"" << jsonEscape(record.oldTaskId) << "\",\n"
            << "  \"new_task_id\": \"" << jsonEscape(record.newTaskId) << "\",\n"
            << "  \"final_scheduler_state\": \"" << jsonEscape(record.finalSchedulerState) << "\",\n"
            << "  \"original_failed_run\": \"" << jsonEscape(artifacts.originalRunDirectory) << "\",\n"
            << "  \"recovered_run\": \"" << jsonEscape(artifacts.recoveredRunDirectory) << "\",\n"
            << "  \"error_report\": \"" << jsonEscape(artifacts.errorReportFile) << "\",\n"
            << "  \"manual_action\": \"" << jsonEscape(fileOps_->exists(artifacts.manualActionFile) ? artifacts.manualActionFile : std::string()) << "\",\n"
            << "  \"recovery_process\": \"" << jsonEscape(artifacts.processLogFile) << "\",\n"
            << "  \"message\": \"" << jsonEscape(record.message) << "\"\n"
            << "}\n";
        return fileOps_->writeTextAtomic(artifacts.attemptJsonFile, out.str(), errorMessage);
    }

    bool ErrorRecorder::writeLatestRecovery(const RecoveryArtifacts& artifacts,
                                            const RecoveryRecord& record,
                                            std::string* errorMessage) const
    {
        std::ostringstream out;
        out << "Latest recovery attempt:\n" << artifacts.attemptDirectory << "\n\n"
            << "Error:\n" << toString(record.errorCode) << "\n\n"
            << "Old scheduler task:\n" << record.oldTaskId << "\n\n"
            << "New scheduler task:\n" << record.newTaskId << "\n\n"
            << "Status:\n" << toString(record.status) << "\n\n"
            << "Final scheduler state:\n" << record.finalSchedulerState << "\n\n"
            << "Original failed run:\n" << artifacts.originalRunDirectory << "\n\n"
            << "Recovered run:\n" << artifacts.recoveredRunDirectory << "\n\n"
            << "Error report:\n" << artifacts.errorReportFile << "\n\n"
            << "Manual action:\n" << (fileOps_->exists(artifacts.manualActionFile) ? artifacts.manualActionFile : "Not required") << "\n\n"
            << "Recovery process:\n" << artifacts.processLogFile << "\n";
        return fileOps_->writeTextAtomic(artifacts.latestRecoveryFile, out.str(), errorMessage);
    }

    bool ErrorRecorder::append(const RecoveryRecord& record, std::string* errorMessage) const
    {
        if (!fileOps_->createDirectories(recoveryDirectory_, errorMessage)) return false;
        std::ostringstream output;
        output << "{"
               << "\"timestamp\":\"" << jsonEscape(record.timestamp) << "\","
               << "\"task_directory\":\"" << jsonEscape(record.taskDirectory) << "\","
               << "\"scheduler_reason\":\"" << jsonEscape(record.schedulerReason) << "\","
               << "\"error_code\":\"" << toString(record.errorCode) << "\","
               << "\"error_source\":\"" << toString(record.errorSource) << "\","
               << "\"matched_keyword\":\"" << jsonEscape(record.matchedKeyword) << "\","
               << "\"matched_text\":\"" << jsonEscape(record.matchedText) << "\","
               << "\"matched_file\":\"" << jsonEscape(record.matchedFile) << "\","
               << "\"matched_line\":" << record.matchedLine << ","
               << "\"status\":\"" << toString(record.status) << "\","
               << "\"attempted\":" << (record.attempted ? "true" : "false") << ","
               << "\"error_attempt\":" << record.errorAttempt << ","
               << "\"total_attempt\":" << record.totalAttempt << ","
               << "\"backup_directory\":\"" << jsonEscape(record.backupDirectory) << "\","
               << "\"attempt_directory\":\"" << jsonEscape(record.artifacts.attemptDirectory) << "\","
               << "\"original_run_directory\":\"" << jsonEscape(record.artifacts.originalRunDirectory) << "\","
               << "\"recovered_run_directory\":\"" << jsonEscape(record.artifacts.recoveredRunDirectory) << "\","
               << "\"error_report_file\":\"" << jsonEscape(record.artifacts.errorReportFile) << "\","
               << "\"manual_action_file\":\"" << jsonEscape(record.artifacts.manualActionFile) << "\","
               << "\"process_log_file\":\"" << jsonEscape(record.artifacts.processLogFile) << "\","
               << "\"final_scheduler_state\":\"" << jsonEscape(record.finalSchedulerState) << "\","
               << "\"old_task_id\":\"" << jsonEscape(record.oldTaskId) << "\","
               << "\"new_task_id\":\"" << jsonEscape(record.newTaskId) << "\","
               << "\"message\":\"" << jsonEscape(record.message) << "\","
               << "\"modifications\":[";
        for (std::size_t i = 0; i < record.modifications.size(); ++i)
        {
            if (i) output << ',';
            const FileModification& m = record.modifications[i];
            output << "{\"file\":\"" << jsonEscape(m.file) << "\",\"key\":\"" << jsonEscape(m.key)
                   << "\",\"old_value\":\"" << jsonEscape(m.oldValue) << "\",\"new_value\":\"" << jsonEscape(m.newValue) << "\"}";
        }
        output << "]}\n";
        const bool ok = fileOps_->appendText(historyPath_, output.str(), errorMessage);
        if (ok && !record.artifacts.attemptDirectory.empty())
        {
            writeAttemptJson(record.artifacts, record, 0);
            writeLatestRecovery(record.artifacts, record, 0);
        }
        return ok;
    }

    bool ErrorRecorder::findResubmittedAttempt(const std::string& newTaskId,
                                               RecoveryRecord* record) const
    {
        if (!record || newTaskId.empty()) return false;
        const std::string content = readHistory();
        const std::string idToken = "\"new_task_id\":\"" + newTaskId + "\"";
        std::istringstream input(content); std::string line, found;
        while (std::getline(input, line))
            if (line.find(idToken) != std::string::npos && line.find("\"status\":\"Resubmitted\"") != std::string::npos) found = line;
        if (found.empty()) return false;
        record->timestamp = extractJsonString(found, "timestamp");
        record->taskDirectory = extractJsonString(found, "task_directory");
        record->schedulerReason = extractJsonString(found, "scheduler_reason");
        record->errorCode = errorCodeFromString(extractJsonString(found, "error_code"));
        record->oldTaskId = extractJsonString(found, "old_task_id");
        record->newTaskId = newTaskId;
        record->backupDirectory = extractJsonString(found, "backup_directory");
        record->artifacts.attemptDirectory = extractJsonString(found, "attempt_directory");
        record->artifacts.originalRunDirectory = extractJsonString(found, "original_run_directory");
        record->artifacts.recoveredRunDirectory = extractJsonString(found, "recovered_run_directory");
        record->artifacts.errorReportFile = extractJsonString(found, "error_report_file");
        record->artifacts.manualActionFile = extractJsonString(found, "manual_action_file");
        record->artifacts.processLogFile = extractJsonString(found, "process_log_file");
        record->artifacts.attemptJsonFile = joinPath(record->artifacts.attemptDirectory, "attempt.json");
        record->artifacts.latestRecoveryFile = joinPath(recoveryDirectory_, "latest_recovery.txt");
        return !record->artifacts.attemptDirectory.empty();
    }
}
