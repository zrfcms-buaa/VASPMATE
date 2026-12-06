#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_RECOVERY_MANAGER_H
#define VASPMATE_ERROR_RECOVERY_RECOVERY_MANAGER_H

#include "ErrorTypes.h"
#include "ErrorRecorder.h"
#include "RecoveryFileOps.h"

#include <memory>
#include <string>
#include <vector>

namespace ERROR_RECOVERY
{
    class RecoveryManager
    {
    public:
        RecoveryManager(
            const std::string& taskDirectory,
            const std::string& submitScript,
            const std::shared_ptr<RecoveryFileOps>& fileOps,
            int maxTotalRetries = 4);

        ~RecoveryManager();

        RecoveryResult recover(
            SchedulerFailureReason schedulerReason,
            const std::string& oldTaskId);

        bool recordSubmission(
            const RecoveryResult& recovery,
            const std::string& oldTaskId,
            const std::string& newTaskId,
            bool submitted,
            const std::string& message);

    private:
        std::string taskDirectory_;
        std::string submitScript_;
        std::string recoveryDirectory_;
        std::string backupsDirectory_;
        std::string lockPath_;
        std::shared_ptr<RecoveryFileOps> fileOps_;
        ErrorRecorder recorder_;
        int maxTotalRetries_;
        bool lockHeld_;

        bool acquireLock(std::string* errorMessage);
        void releaseLock();

        bool createBackup(
            const DetectedError& detected,
            std::string& backupDirectory,
            std::vector<std::string>& backedUpFiles,
            std::string* errorMessage);

        bool applyRecovery(
            const DetectedError& detected,
            const std::string& backupDirectory,
            std::vector<FileModification>& modifications,
            RecoveryStatus& status,
            std::string* errorMessage);

        void rollback(
            const std::string& backupDirectory,
            const std::vector<std::string>& backedUpFiles);

        RecoveryResult finishAndRecord(
            const DetectedError& detected,
            SchedulerFailureReason schedulerReason,
            const std::string& oldTaskId,
            RecoveryStatus status,
            bool attempted,
            int errorAttempt,
            int totalAttempt,
            const std::string& backupDirectory,
            const std::vector<FileModification>& modifications,
            const std::string& message);
    };
}

#endif
