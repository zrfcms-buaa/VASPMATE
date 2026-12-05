#include "../../include/Error_Recovery_include/ErrorHandler.h"
#include "../../include/Error_Recovery_include/ErrorCatalog.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace
{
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

    ERROR_RECOVERY::ErrorSource sourceForName(
        const std::string& name)
    {
        if (name == "vasp.err" || name == "stderr")
            return ERROR_RECOVERY::ErrorSource::VaspStderr;

        if (name == "OUTCAR")
            return ERROR_RECOVERY::ErrorSource::Outcar;

        return ERROR_RECOVERY::ErrorSource::VaspStdout;
    }
}

namespace ERROR_RECOVERY
{
    ErrorHandler::ErrorHandler(
        const std::string& taskDirectory,
        const std::shared_ptr<RecoveryFileOps>& fileOps)
        : taskDirectory_(taskDirectory),
          fileOps_(fileOps)
    {
    }

    std::vector<DetectedError> ErrorHandler::scanFile(
        const std::string& path,
        ErrorSource source) const
    {
        std::vector<DetectedError> detected;

        if (!fileOps_ || !fileOps_->exists(path))
            return detected;

        std::string content;
        std::string errorMessage;

        if (!fileOps_->readText(
                path,
                content,
                &errorMessage))
            return detected;

        const std::vector<ErrorRule>& rules =
            ErrorCatalog::rules();

        std::istringstream input(content);
        std::string line;
        int lineNumber = 0;

        while (std::getline(input, line))
        {
            ++lineNumber;

            const std::string upperLine =
                upperCopy(line);

            for (std::vector<ErrorRule>::const_iterator rule =
                     rules.begin();
                 rule != rules.end();
                 ++rule)
            {
                if (rule->source == ErrorSource::Scheduler)
                    continue;

                for (std::vector<std::string>::const_iterator keyword =
                         rule->keywords.begin();
                     keyword != rule->keywords.end();
                     ++keyword)
                {
                    if (upperLine.find(
                            upperCopy(*keyword)) ==
                        std::string::npos)
                        continue;

                    DetectedError match;
                    match.matched = true;
                    match.code = rule->code;
                    match.category = rule->category;
                    match.source = source;
                    match.keyword = *keyword;
                    match.file = path;
                    match.lineNumber = lineNumber;
                    match.context = line;
                    match.action = rule->action;
                    match.target = rule->target;
                    match.value = rule->value;
                    match.priority = rule->priority;
                    match.maxRetries = rule->maxRetries;

                    detected.push_back(match);
                }
            }
        }

        return detected;
    }

    DetectedError ErrorHandler::schedulerError(
        SchedulerFailureReason reason) const
    {
        ErrorCode code = ErrorCode::None;

        switch (reason)
        {
            case SchedulerFailureReason::NodeFailure:
                code = ErrorCode::NodeFailure;
                break;

            case SchedulerFailureReason::Preempted:
                code = ErrorCode::Preempted;
                break;

            case SchedulerFailureReason::Timeout:
                code = ErrorCode::Timeout;
                break;

            case SchedulerFailureReason::OutOfMemory:
                code = ErrorCode::OutOfMemory;
                break;

            case SchedulerFailureReason::Cancelled:
                code = ErrorCode::UnknownError;
                break;

            default:
                return DetectedError();
        }

        if (code == ErrorCode::UnknownError)
        {
            DetectedError cancelled;
            cancelled.matched = true;
            cancelled.code = ErrorCode::UnknownError;
            cancelled.category = ErrorCategory::Scheduler;
            cancelled.source = ErrorSource::Scheduler;
            cancelled.keyword = "CANCELLED";
            cancelled.file = "scheduler";
            cancelled.lineNumber = 0;
            cancelled.context = "Scheduler reports a cancelled task";
            cancelled.action = RecoveryAction::DetectOnly;
            cancelled.priority = 76;
            cancelled.maxRetries = 0;
            return cancelled;
        }

        const ErrorRule* rule =
            ErrorCatalog::find(code);

        if (!rule)
            return DetectedError();

        DetectedError detected;
        detected.matched = true;
        detected.code = rule->code;
        detected.category = rule->category;
        detected.source = ErrorSource::Scheduler;
        detected.keyword =
            rule->keywords.empty()
                ? toString(reason)
                : rule->keywords.front();
        detected.file = "scheduler";
        detected.lineNumber = 0;
        detected.context = toString(reason);
        detected.action = rule->action;
        detected.target = rule->target;
        detected.value = rule->value;
        detected.priority = rule->priority;
        detected.maxRetries = rule->maxRetries;

        return detected;
    }

    std::vector<DetectedError> ErrorHandler::detectAll(
        SchedulerFailureReason schedulerReason) const
    {
        std::vector<DetectedError> detected;

        const char* names[] =
        {
            "vasp.out",
            "vasp.err",
            "OUTCAR",
            "stdout",
            "stderr"
        };

        for (std::size_t index = 0;
             index < sizeof(names) / sizeof(names[0]);
             ++index)
        {
            const std::string name(names[index]);
            const std::string path =
                joinRecoveryPath(
                    taskDirectory_,
                    name);

            std::vector<DetectedError> fileErrors =
                scanFile(
                    path,
                    sourceForName(name));

            detected.insert(
                detected.end(),
                fileErrors.begin(),
                fileErrors.end());
        }

        const DetectedError scheduler =
            schedulerError(schedulerReason);

        if (scheduler.matched)
            detected.push_back(scheduler);

        std::sort(
            detected.begin(),
            detected.end(),
            [](const DetectedError& left,
               const DetectedError& right)
            {
                if (left.priority != right.priority)
                    return left.priority > right.priority;

                return left.lineNumber > right.lineNumber;
            });

        return detected;
    }

    DetectedError ErrorHandler::detectPrimary(
        SchedulerFailureReason schedulerReason) const
    {
        const std::vector<DetectedError> detected =
            detectAll(schedulerReason);

        if (!detected.empty())
            return detected.front();

        if (schedulerReason == SchedulerFailureReason::None)
            return DetectedError();

        DetectedError unknown;
        unknown.matched = true;
        unknown.code = ErrorCode::UnknownError;
        unknown.category = ErrorCategory::Unknown;
        unknown.source =
            schedulerReason == SchedulerFailureReason::GenericFailure
                ? ErrorSource::Scheduler
                : ErrorSource::Unknown;
        unknown.keyword = "UNKNOWN";
        unknown.file = "scheduler/output";
        unknown.lineNumber = 0;
        unknown.context =
            "No configured recovery rule matched this failure";
        unknown.action = RecoveryAction::DetectOnly;
        unknown.priority = 0;
        unknown.maxRetries = 0;

        return unknown;
    }
}
