#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_ERROR_RECORDER_H
#define VASPMATE_ERROR_RECOVERY_ERROR_RECORDER_H

#include "ErrorTypes.h"
#include <memory>
#include <string>

namespace ERROR_RECOVERY
{
    class ErrorRecorder
    {
    public:
        explicit ErrorRecorder(const std::string& taskDirectory,
                               const std::shared_ptr<RecoveryFileOps>& fileOps = std::shared_ptr<RecoveryFileOps>());

        int countAttempts(ErrorCode code) const;
        int countTotalAttempts() const;
        bool hasFinalRecord(ErrorCode code, const std::string& taskId) const;
        bool hasRecoveryCompleted(const std::string& newTaskId) const;
        bool append(const RecoveryRecord& record, std::string* errorMessage = 0) const;

        bool createAttempt(const DetectedError& error,
                           const std::string& oldTaskId,
                           RecoveryArtifacts* artifacts,
                           std::string* errorMessage) const;
        bool archiveOriginalInputs(const RecoveryArtifacts& artifacts,
                                   const std::string& submitScript,
                                   std::string* errorMessage) const;
        bool archiveOriginalOutputs(const RecoveryArtifacts& artifacts,
                                    ErrorCode code,
                                    bool moveFiles,
                                    std::string* errorMessage) const;
        bool archiveRecoveredRun(const RecoveryArtifacts& artifacts,
                                 std::string* errorMessage) const;
        bool writeErrorReport(const RecoveryArtifacts& artifacts,
                              const DetectedError& error,
                              SchedulerFailureReason schedulerReason,
                              const std::string& oldTaskId,
                              bool automaticRecovery,
                              const std::string& decisionMessage,
                              std::string* errorMessage) const;
        bool writeManualAction(const RecoveryArtifacts& artifacts,
                               const DetectedError& error,
                               const std::string& oldTaskId,
                               std::string* errorMessage) const;
        bool appendProcessLog(const RecoveryArtifacts& artifacts,
                              const std::string& message,
                              std::string* errorMessage = 0) const;
        bool writeAttemptJson(const RecoveryArtifacts& artifacts,
                              const RecoveryRecord& record,
                              std::string* errorMessage = 0) const;
        bool writeLatestRecovery(const RecoveryArtifacts& artifacts,
                                 const RecoveryRecord& record,
                                 std::string* errorMessage = 0) const;
        bool findResubmittedAttempt(const std::string& newTaskId,
                                    RecoveryRecord* record) const;

        const std::string& historyPath() const { return historyPath_; }
        const std::string& recoveryDirectory() const { return recoveryDirectory_; }

    private:
        std::string readHistory() const;

        std::string taskDirectory_;
        std::string recoveryDirectory_;
        std::string historyPath_;
        std::string legacyHistoryPath_;
        std::shared_ptr<RecoveryFileOps> fileOps_;
    };
}

#endif
