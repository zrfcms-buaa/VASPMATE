#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_ERROR_TYPES_H
#define VASPMATE_ERROR_RECOVERY_ERROR_TYPES_H

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace VASPMATE_SSH
{
    class SSH_operator;
}

namespace ERROR_RECOVERY
{
    class RecoveryFileOps
    {
    public:
        virtual ~RecoveryFileOps() {}

        virtual bool exists(const std::string& path) const = 0;
        virtual bool readText(const std::string& path,
                              std::string* content,
                              std::size_t maxBytes,
                              std::string* errorMessage) const = 0;
        virtual bool writeTextAtomic(const std::string& path,
                                     const std::string& content,
                                     std::string* errorMessage) const = 0;
        virtual bool createDirectories(const std::string& path,
                                       std::string* errorMessage) const = 0;
        virtual bool copyFile(const std::string& source,
                              const std::string& destination,
                              std::string* errorMessage) const = 0;
        virtual bool moveFile(const std::string& source,
                              const std::string& destination,
                              std::string* errorMessage) const = 0;
        virtual bool removeFile(const std::string& path,
                                std::string* errorMessage) const = 0;
        virtual bool appendText(const std::string& path,
                                const std::string& content,
                                std::string* errorMessage) const = 0;
        virtual bool acquireLock(const std::string& lockDirectory,
                                 std::string* errorMessage) const = 0;
        virtual void releaseLock(const std::string& lockDirectory) const = 0;
    };

    std::shared_ptr<RecoveryFileOps> createLocalRecoveryFileOps();
    std::shared_ptr<RecoveryFileOps> createSSHRecoveryFileOps(
        const std::shared_ptr<VASPMATE_SSH::SSH_operator>& sshOperator);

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
        Unsupported,
        ManualActionRequired,
        RecoveryCompleted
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

    struct RecoveryStep
    {
        RecoveryAction action;
        std::string target;
        std::string value;
    };

    struct RecoveryPlan
    {
        DetectedError error;
        std::vector<RecoveryStep> steps;
        bool requiresBackup;
        bool allowed;
        std::string message;

        RecoveryPlan() : requiresBackup(false), allowed(false) {}
    };

    struct FileModification
    {
        std::string file;
        std::string key;
        std::string oldValue;
        std::string newValue;
    };

    struct RecoveryArtifacts
    {
        std::string attemptDirectory;
        std::string originalRunDirectory;
        std::string recoveredRunDirectory;
        std::string errorReportFile;
        std::string manualActionFile;
        std::string processLogFile;
        std::string attemptJsonFile;
        std::string latestRecoveryFile;
    };

    struct RecoveryRecord
    {
        std::string timestamp;
        std::string taskDirectory;
        std::string schedulerReason;
        ErrorCode errorCode;
        ErrorSource errorSource;
        std::string matchedKeyword;
        std::string matchedText;
        std::string matchedFile;
        int matchedLine;
        RecoveryStatus status;
        bool attempted;
        int errorAttempt;
        int totalAttempt;
        std::string backupDirectory;
        RecoveryArtifacts artifacts;
        std::string finalSchedulerState;
        std::vector<FileModification> modifications;
        std::string oldTaskId;
        std::string newTaskId;
        std::string message;

        RecoveryRecord()
            : errorCode(ErrorCode::None), errorSource(ErrorSource::Unknown), matchedLine(0),
              status(RecoveryStatus::NoError), attempted(false), errorAttempt(0), totalAttempt(0) {}
    };

    struct RecoveryResult
    {
        RecoveryStatus status;
        ErrorCode errorCode;
        std::string message;
        std::string backupDirectory;
        RecoveryArtifacts artifacts;
        std::string finalSchedulerState;
        std::vector<FileModification> modifications;
        std::string historyPath;
        bool alreadyProcessed;

        RecoveryResult() : status(RecoveryStatus::NoError), errorCode(ErrorCode::None), alreadyProcessed(false) {}
        bool shouldResubmit() const { return status == RecoveryStatus::ReadyToResubmit; }
        bool recovered() const { return status == RecoveryStatus::Resubmitted; }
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
            case RecoveryStatus::ManualActionRequired: return "ManualActionRequired";
            case RecoveryStatus::RecoveryCompleted: return "RecoveryCompleted";
            default: return "Unsupported";
        }
    }
    inline std::string probableCause(ErrorCode code)
    {
        switch (code)
        {
            case ErrorCode::TooFewBands:
            case ErrorCode::NbandsNotSufficient:
                return "The calculation does not have enough electronic bands for the occupied states or requested algorithm.";
            case ErrorCode::Eddrmm: return "The RMM-DIIS electronic minimizer became numerically unstable.";
            case ErrorCode::Pssyevx: return "The parallel subspace diagonalization failed.";
            case ErrorCode::AlgoTet: return "The selected electronic algorithm is incompatible with the tetrahedron method or the available k-point set.";
            case ErrorCode::ElfKpar: return "ELF output is not implemented with KPAR greater than one.";
            case ErrorCode::DfptNcore: return "DFPT/PEAD routines are incompatible with NCORE or NPAR parallelization.";
            case ErrorCode::WavecarReadError: return "VASP could not safely read the existing WAVECAR restart file.";
            case ErrorCode::NodeFailure: return "The scheduler reported a compute-node failure.";
            case ErrorCode::Preempted: return "The scheduler preempted the running task.";
            case ErrorCode::Timeout: return "The scheduler terminated the task because the wall-time limit was reached.";
            case ErrorCode::OutOfMemory: return "The scheduler terminated the task because the memory limit was exceeded.";
            case ErrorCode::Edddav: return "The Davidson electronic diagonalization failed numerically.";
            case ErrorCode::Brmix: return "Charge-density mixing became unstable or inconsistent with the current restart state.";
            case ErrorCode::Zpotrf: return "The LAPACK Cholesky factorization failed, usually indicating a singular or ill-conditioned overlap matrix.";
            case ErrorCode::InputReadError: return "VASP could not parse one or more input values, usually in INCAR.";
            default: return "The scheduler reported failure, but no configured VASP error signature was found.";
        }
    }

    inline std::string suggestedAction(ErrorCode code)
    {
        switch (code)
        {
            case ErrorCode::InputReadError: return "Open the reported input file, correct the named parameter and submit the task again manually.";
            case ErrorCode::Edddav: return "Inspect the structure, electronic settings and restart files; consider a safer algorithm and restart manually.";
            case ErrorCode::Brmix: return "Inspect charge-density restart files, symmetry and mixing settings before restarting manually.";
            case ErrorCode::Zpotrf: return "Check for overlapping atoms, an invalid structure or unstable electronic settings before restarting manually.";
            default: return "Review error_report.txt and the archived failed files before deciding whether to submit manually.";
        }
    }

    inline std::string automaticActionDescription(ErrorCode code)
    {
        switch (code)
        {
            case ErrorCode::TooFewBands:
            case ErrorCode::NbandsNotSufficient: return "Increase NBANDS and resubmit.";
            case ErrorCode::Eddrmm:
            case ErrorCode::Pssyevx:
            case ErrorCode::AlgoTet: return "Set ALGO = Normal and resubmit.";
            case ErrorCode::ElfKpar: return "Set KPAR = 1 and resubmit.";
            case ErrorCode::DfptNcore: return "Remove NCORE and NPAR from INCAR and resubmit.";
            case ErrorCode::WavecarReadError: return "Archive the unreadable WAVECAR, set ISTART = 0 and resubmit.";
            case ErrorCode::NodeFailure:
            case ErrorCode::Preempted: return "Resubmit without changing the scientific input.";
            case ErrorCode::Timeout: return "Increase the submission-script wall time and resubmit.";
            case ErrorCode::OutOfMemory: return "Increase the submission-script memory request and resubmit.";
            default: return "No automatic modification is configured.";
        }
    }

}

#endif
