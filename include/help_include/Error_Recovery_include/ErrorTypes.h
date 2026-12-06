#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_ERROR_TYPES_H
#define VASPMATE_ERROR_RECOVERY_ERROR_TYPES_H

#include <string>
#include <vector>

namespace ERROR_RECOVERY
{
    enum class ErrorCode
    {
        None,
        TooFewBands,
        NbandsNotSufficient,
        Eddrmm,
        Pssyevx,
        AlgoTet,
        ElfKpar,
        DfptNcore,
        WavecarReadError,
        NodeFailure,
        Preempted,
        Timeout,
        OutOfMemory,
        Edddav,
        Brmix,
        Zpotrf,
        InputReadError,
        UnknownError
    };

    enum class ErrorCategory
    {
        Electronic,
        Parallelization,
        RestartFile,
        Scheduler,
        Input,
        Numerical,
        Unknown
    };

    enum class ErrorSource
    {
        VaspStdout,
        VaspStderr,
        Outcar,
        Scheduler,
        Unknown
    };

    enum class SchedulerFailureReason
    {
        None,
        GenericFailure,
        Cancelled,
        Timeout,
        NodeFailure,
        OutOfMemory,
        Preempted,
        Unknown
    };

    enum class RecoveryAction
    {
        DetectOnly,
        RetryUnchanged,
        SetIncar,
        UnsetIncar,
        IncreaseNbands,
        MoveFile,
        IncreaseWalltime,
        IncreaseMemory,
        Abort
    };

    enum class RecoveryStatus
    {
        NoError,
        Busy,
        DetectedOnly,
        RetryLimitReached,
        BackupFailed,
        ModificationFailed,
        ReadyToResubmit,
        Resubmitted,
        ResubmitFailed,
        Unsupported
    };

    struct ErrorRule
    {
        ErrorCode code;
        ErrorCategory category;
        ErrorSource source;
        std::vector<std::string> keywords;
        RecoveryAction action;
        std::string target;
        std::string value;
        int priority;
        int maxRetries;
    };

    struct DetectedError
    {
        bool matched;
        ErrorCode code;
        ErrorCategory category;
        ErrorSource source;
        std::string keyword;
        std::string file;
        int lineNumber;
        std::string context;
        RecoveryAction action;
        std::string target;
        std::string value;
        int priority;
        int maxRetries;

        DetectedError()
            : matched(false), code(ErrorCode::None), category(ErrorCategory::Unknown),
              source(ErrorSource::Unknown), lineNumber(0),
              action(RecoveryAction::DetectOnly), priority(-1), maxRetries(0) {}
    };

    struct FileModification
    {
        std::string file;
        std::string key;
        std::string oldValue;
        std::string newValue;
    };

    struct RecoveryRecord
    {
        std::string timestamp;
        std::string taskDirectory;
        std::string schedulerReason;
        ErrorCode errorCode;
        ErrorSource errorSource;
        std::string matchedKeyword;
        std::string matchedFile;
        int matchedLine;
        RecoveryStatus status;
        bool attempted;
        int errorAttempt;
        int totalAttempt;
        std::string backupDirectory;
        std::vector<FileModification> modifications;
        std::string oldTaskId;
        std::string newTaskId;
        std::string message;

        RecoveryRecord()
            : errorCode(ErrorCode::None), errorSource(ErrorSource::Unknown),
              matchedLine(0), status(RecoveryStatus::NoError), attempted(false),
              errorAttempt(0), totalAttempt(0) {}
    };

    struct RecoveryResult
    {
        RecoveryStatus status;
        ErrorCode errorCode;
        std::string message;
        std::string backupDirectory;
        std::vector<FileModification> modifications;
        std::string historyPath;

        RecoveryResult() : status(RecoveryStatus::NoError), errorCode(ErrorCode::None) {}

        bool shouldResubmit() const
        {
            return status == RecoveryStatus::ReadyToResubmit;
        }
    };

    inline std::string toString(ErrorCode code)
    {
        switch (code)
        {
            case ErrorCode::None: return "None";
            case ErrorCode::TooFewBands: return "TooFewBands";
            case ErrorCode::NbandsNotSufficient: return "NbandsNotSufficient";
            case ErrorCode::Eddrmm: return "Eddrmm";
            case ErrorCode::Pssyevx: return "Pssyevx";
            case ErrorCode::AlgoTet: return "AlgoTet";
            case ErrorCode::ElfKpar: return "ElfKpar";
            case ErrorCode::DfptNcore: return "DfptNcore";
            case ErrorCode::WavecarReadError: return "WavecarReadError";
            case ErrorCode::NodeFailure: return "NodeFailure";
            case ErrorCode::Preempted: return "Preempted";
            case ErrorCode::Timeout: return "Timeout";
            case ErrorCode::OutOfMemory: return "OutOfMemory";
            case ErrorCode::Edddav: return "Edddav";
            case ErrorCode::Brmix: return "Brmix";
            case ErrorCode::Zpotrf: return "Zpotrf";
            case ErrorCode::InputReadError: return "InputReadError";
            default: return "UnknownError";
        }
    }

    inline std::string toString(ErrorSource source)
    {
        switch (source)
        {
            case ErrorSource::VaspStdout: return "VaspStdout";
            case ErrorSource::VaspStderr: return "VaspStderr";
            case ErrorSource::Outcar: return "Outcar";
            case ErrorSource::Scheduler: return "Scheduler";
            default: return "Unknown";
        }
    }

    inline std::string toString(SchedulerFailureReason reason)
    {
        switch (reason)
        {
            case SchedulerFailureReason::None: return "None";
            case SchedulerFailureReason::GenericFailure: return "GenericFailure";
            case SchedulerFailureReason::Cancelled: return "Cancelled";
            case SchedulerFailureReason::Timeout: return "Timeout";
            case SchedulerFailureReason::NodeFailure: return "NodeFailure";
            case SchedulerFailureReason::OutOfMemory: return "OutOfMemory";
            case SchedulerFailureReason::Preempted: return "Preempted";
            default: return "Unknown";
        }
    }

    inline std::string toString(RecoveryStatus status)
    {
        switch (status)
        {
            case RecoveryStatus::NoError: return "NoError";
            case RecoveryStatus::Busy: return "Busy";
            case RecoveryStatus::DetectedOnly: return "DetectedOnly";
            case RecoveryStatus::RetryLimitReached: return "RetryLimitReached";
            case RecoveryStatus::BackupFailed: return "BackupFailed";
            case RecoveryStatus::ModificationFailed: return "ModificationFailed";
            case RecoveryStatus::ReadyToResubmit: return "ReadyToResubmit";
            case RecoveryStatus::Resubmitted: return "Resubmitted";
            case RecoveryStatus::ResubmitFailed: return "ResubmitFailed";
            default: return "Unsupported";
        }
    }
}

#endif
