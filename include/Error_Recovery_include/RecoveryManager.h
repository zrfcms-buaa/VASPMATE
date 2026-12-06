#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_RECOVERY_MANAGER_H
#define VASPMATE_ERROR_RECOVERY_RECOVERY_MANAGER_H

#include "ErrorTypes.h"
#include "ErrorRecorder.h"
#include <memory>
#include <string>
#include <vector>

namespace ERROR_RECOVERY
{
    class ResourceRecoveryAdapter
    {
    public:
        virtual ~ResourceRecoveryAdapter() {}

        virtual bool increaseWalltime(const std::string& submitScript,
                                      double factor,
                                      std::string* oldValue,
                                      std::string* newValue,
                                      std::string* errorMessage) = 0;

        virtual bool increaseMemory(const std::string& submitScript,
                                    double factor,
                                    std::string* oldValue,
                                    std::string* newValue,
                                    std::string* errorMessage) = 0;
    };

    class ScriptResourceAdapter : public ResourceRecoveryAdapter
    {
    public:
        ScriptResourceAdapter(const std::shared_ptr<RecoveryFileOps>& fileOps,
                              const std::string& schedulerType);

        bool increaseWalltime(const std::string& submitScript,
                              double factor,
                              std::string* oldValue,
                              std::string* newValue,
                              std::string* errorMessage) override;

        bool increaseMemory(const std::string& submitScript,
                            double factor,
                            std::string* oldValue,
                            std::string* newValue,
                            std::string* errorMessage) override;

    private:
        std::shared_ptr<RecoveryFileOps> fileOps_;
        std::string schedulerType_;
    };

    class RecoveryManager
    {
    public:
        RecoveryManager(const std::string& taskDirectory,
                        const std::string& submitScript = std::string(),
                        ResourceRecoveryAdapter* resourceAdapter = 0,
                        int maxTotalRetries = 4);

        RecoveryManager(const std::string& taskDirectory,
                        const std::string& submitScript,
                        const std::shared_ptr<RecoveryFileOps>& fileOps,
                        ResourceRecoveryAdapter* resourceAdapter,
                        int maxTotalRetries = 4);

        ~RecoveryManager();

        RecoveryResult recover(SchedulerFailureReason schedulerReason,
                               const std::string& oldTaskId = std::string());

        void recordSubmission(RecoveryResult& result,
                              const std::string& oldTaskId,
                              const std::string& newTaskId,
                              bool success,
                              const std::string& message);

        bool archiveOutputs(const std::string& oldTaskId,
                            std::string* archiveDirectory,
                            std::string* errorMessage) const;

        bool finalizeRecoveredRun(const std::string& newTaskId,
                                  const std::string& finalSchedulerState,
                                  RecoveryResult* result);

        bool diagnoseCompletedRun(const std::string& taskId,
                                  RecoveryResult* result);

    private:
        RecoveryPlan buildPlan(const DetectedError& error) const;
        bool createBackup(const RecoveryPlan& plan,
                          std::string* backupDirectory,
                          std::string* errorMessage) const;
        bool applyPlan(const RecoveryPlan& plan,
                       const std::string& backupDirectory,
                       std::vector<FileModification>* modifications,
                       std::string* errorMessage) const;
        bool rollback(const RecoveryPlan& plan,
                      const std::string& backupDirectory,
                      std::string* errorMessage) const;
        bool acquireLock();
        void releaseLock();
        bool writeRecord(const DetectedError& error,
                         SchedulerFailureReason schedulerReason,
                         RecoveryStatus status,
                         bool attempted,
                         int errorAttempt,
                         int totalAttempt,
                         const std::string& oldTaskId,
                         const std::string& newTaskId,
                         const std::string& backupDirectory,
                         const std::vector<FileModification>& modifications,
                         const std::string& message) const;

        std::string taskDirectory_;
        std::string submitScript_;
        std::shared_ptr<RecoveryFileOps> fileOps_;
        ResourceRecoveryAdapter* resourceAdapter_;
        ErrorRecorder recorder_;
        int maxTotalRetries_;
        std::string lockDirectory_;
        bool lockHeld_;
        DetectedError lastError_;
        SchedulerFailureReason lastSchedulerReason_;
        int lastErrorAttempt_;
        int lastTotalAttempt_;
        RecoveryArtifacts lastArtifacts_;
    };
}

#endif
