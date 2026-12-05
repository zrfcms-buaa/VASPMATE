#include "../../include/Error_Recovery_include/ErrorHandler.h"
#include "../../include/Error_Recovery_include/ErrorCatalog.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace
{
    std::string joinPath(const std::string& directory, const std::string& name)
    {
        if (directory.empty()) return name;
        const char last = directory[directory.size() - 1];
        if (last == '/' || last == '\\') return directory + name;
        return directory + "/" + name;
    }

    std::string lowerCopy(const std::string& value)
    {
        std::string result(value);
        std::transform(result.begin(), result.end(), result.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return result;
    }

    bool containsInsensitive(const std::string& text, const std::string& pattern)
    {
        return lowerCopy(text).find(lowerCopy(pattern)) != std::string::npos;
    }

    bool isDefinitiveSchedulerReason(ERROR_RECOVERY::SchedulerFailureReason reason)
    {
        using ERROR_RECOVERY::SchedulerFailureReason;
        return reason == SchedulerFailureReason::NodeFailure ||
               reason == SchedulerFailureReason::Preempted ||
               reason == SchedulerFailureReason::Timeout ||
               reason == SchedulerFailureReason::OutOfMemory ||
               reason == SchedulerFailureReason::Cancelled;
    }
}

namespace ERROR_RECOVERY
{
    ErrorHandler::ErrorHandler(const std::string& taskDirectory,
                               const std::shared_ptr<RecoveryFileOps>& fileOps)
        : taskDirectory_(taskDirectory),
          fileOps_(fileOps ? fileOps : createLocalRecoveryFileOps()) {}

    std::vector<DetectedError> ErrorHandler::scanFile(const std::string& path, ErrorSource source) const
    {
        std::vector<DetectedError> result;
        std::string content;
        std::string errorMessage;
        const std::size_t maxScanBytes = 2U * 1024U * 1024U;
        if (!fileOps_->readText(path, &content, maxScanBytes, &errorMessage)) return result;

        std::istringstream input(content);
        std::string line;
        int lineNumber = 0;
        const std::vector<ErrorRule>& catalog = ErrorCatalog::rules();
        while (std::getline(input, line))
        {
            ++lineNumber;
            for (std::vector<ErrorRule>::const_iterator rule = catalog.begin(); rule != catalog.end(); ++rule)
            {
                if (rule->source == ErrorSource::Scheduler) continue;
                for (std::vector<std::string>::const_iterator keyword = rule->keywords.begin();
                     keyword != rule->keywords.end(); ++keyword)
                {
                    if (!containsInsensitive(line, *keyword)) continue;
                    DetectedError detected;
                    detected.matched = true;
                    detected.code = rule->code;
                    detected.category = rule->category;
                    detected.source = source;
                    detected.keyword = *keyword;
                    detected.file = path;
                    detected.lineNumber = lineNumber;
                    detected.context = line;
                    detected.action = rule->action;
                    detected.target = rule->target;
                    detected.value = rule->value;
                    detected.priority = rule->priority;
                    detected.maxRetries = rule->maxRetries;
                    result.push_back(detected);
                    break;
                }
            }
        }
        return result;
    }

    DetectedError ErrorHandler::schedulerError(SchedulerFailureReason reason) const
    {
        ErrorCode code = ErrorCode::None;
        std::string keyword;
        switch (reason)
        {
            case SchedulerFailureReason::NodeFailure: code = ErrorCode::NodeFailure; keyword = "NODE_FAIL"; break;
            case SchedulerFailureReason::Preempted: code = ErrorCode::Preempted; keyword = "PREEMPTED"; break;
            case SchedulerFailureReason::Timeout: code = ErrorCode::Timeout; keyword = "TIMEOUT"; break;
            case SchedulerFailureReason::OutOfMemory: code = ErrorCode::OutOfMemory; keyword = "OUT_OF_MEMORY"; break;
            case SchedulerFailureReason::Cancelled:
            case SchedulerFailureReason::GenericFailure:
            case SchedulerFailureReason::Unknown:
                code = ErrorCode::UnknownError; keyword = toString(reason); break;
            default: return DetectedError();
        }

        DetectedError detected;
        detected.matched = true;
        detected.code = code;
        detected.category = ErrorCategory::Scheduler;
        detected.source = ErrorSource::Scheduler;
        detected.keyword = keyword;
        detected.file = "scheduler";
        detected.context = toString(reason);

        const ErrorRule* rule = ErrorCatalog::find(code);
        if (rule)
        {
            detected.category = rule->category;
            detected.action = rule->action;
            detected.target = rule->target;
            detected.value = rule->value;
            detected.priority = rule->priority;
            detected.maxRetries = rule->maxRetries;
        }
        else
        {
            detected.action = RecoveryAction::DetectOnly;
            detected.priority = 1;
            detected.maxRetries = 0;
        }
        return detected;
    }

    std::vector<DetectedError> ErrorHandler::detectAll(SchedulerFailureReason schedulerReason) const
    {
        std::vector<DetectedError> detected;
        const DetectedError schedulerDetected = schedulerError(schedulerReason);

        // Keep scheduler errors as candidates, but do not suppress
        // deterministic VASP errors found in output files.
        if (schedulerDetected.matched)
        {
            detected.push_back(schedulerDetected);
        }

        const struct { const char* name; ErrorSource source; } files[] = {
            { "vasp.out", ErrorSource::VaspStdout },
            { "vasp.err", ErrorSource::VaspStderr },
            { "OUTCAR", ErrorSource::Outcar },
            { "stdout", ErrorSource::VaspStdout },
            { "stderr", ErrorSource::VaspStderr }
        };

        for (std::size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
        {
            std::vector<DetectedError> fileDetected =
                scanFile(joinPath(taskDirectory_, files[i].name), files[i].source);
            detected.insert(detected.end(), fileDetected.begin(), fileDetected.end());
        }

        std::sort(detected.begin(), detected.end(), [](const DetectedError& left, const DetectedError& right) {
            if (left.priority != right.priority) return left.priority > right.priority;
            if (left.source != right.source) return left.source != ErrorSource::Scheduler;
            return left.lineNumber > right.lineNumber;
        });
        return detected;
    }

    DetectedError ErrorHandler::detectPrimary(SchedulerFailureReason schedulerReason) const
    {
        const std::vector<DetectedError> detected = detectAll(schedulerReason);
        if (detected.empty()) return DetectedError();
        return detected.front();
    }
}
