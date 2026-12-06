#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_POLLING_BRIDGE_H
#define VASPMATE_ERROR_RECOVERY_POLLING_BRIDGE_H

#include "RecoveryManager.h"
#include "../Task_Polling_include/Task_Manager.h"
#include "../VASPMATE_include/jobquery.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <memory>
#include <string>
#include <vector>

namespace ERROR_RECOVERY
{
    struct PollingRecoveryResult
    {
        bool resubmitted;
        bool shouldLog;
        RecoveryStatus status;
        ErrorCode errorCode;
        std::string message;
        std::string oldTaskId;
        std::string newTaskId;
        RecoveryArtifacts artifacts;

        PollingRecoveryResult()
            : resubmitted(false), shouldLog(false), status(RecoveryStatus::NoError),
              errorCode(ErrorCode::None) {}
    };

    namespace POLLING_BRIDGE_DETAIL
    {
        inline std::string lowerCopy(const std::string& value)
        {
            std::string result(value);
            std::transform(result.begin(), result.end(), result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return result;
        }

        inline std::string upperCopy(const std::string& value)
        {
            std::string result(value);
            std::transform(result.begin(), result.end(), result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            return result;
        }

        inline std::string shellQuote(const std::string& value)
        {
            std::string result("'");
            for (std::string::const_iterator it = value.begin(); it != value.end(); ++it)
            {
                if (*it == '\'') result += "'\\''";
                else result += *it;
            }
            result += "'";
            return result;
        }

        inline SchedulerFailureReason mapFailureText(const std::string& text)
        {
            const std::string value = upperCopy(text);
            if (value.find("NODE_FAIL") != std::string::npos ||
                value.find("NODE FAILURE") != std::string::npos)
                return SchedulerFailureReason::NodeFailure;
            if (value.find("PREEMPT") != std::string::npos)
                return SchedulerFailureReason::Preempted;
            if (value.find("TIMEOUT") != std::string::npos ||
                value.find("WALLTIME") != std::string::npos ||
                value.find("TERM_RUNLIMIT") != std::string::npos ||
                value.find("TIME LIMIT") != std::string::npos)
                return SchedulerFailureReason::Timeout;
            if (value.find("OUT_OF_MEMORY") != std::string::npos ||
                value.find("OUT OF MEMORY") != std::string::npos ||
                value.find("TERM_MEMLIMIT") != std::string::npos ||
                value.find("OOM") != std::string::npos ||
                value.find("MEMORY LIMIT") != std::string::npos)
                return SchedulerFailureReason::OutOfMemory;
            if (value.find("CANCELLED") != std::string::npos ||
                value.find("CANCELED") != std::string::npos)
                return SchedulerFailureReason::Cancelled;
            return SchedulerFailureReason::GenericFailure;
        }

        inline std::string schedulerQueryCommand(const std::string& schedulerType,
                                                 const std::string& taskId)
        {
            const std::string scheduler = lowerCopy(schedulerType);
            const std::string quotedId = shellQuote(taskId);
            if (scheduler == "slurm")
            {
                return "sacct -j " + quotedId +
                    " --noheader --parsable2 --format=State,Reason 2>/dev/null | head -n 1";
            }
            if (scheduler == "pbs" || scheduler == "torque" || scheduler == "qpbs")
            {
                return "(qstat -xf " + quotedId + " 2>/dev/null || tracejob " + quotedId +
                    " 2>/dev/null | tail -n 80)";
            }
            if (scheduler == "lsf")
            {
                return "(bjobs -l " + quotedId + " 2>/dev/null || bhist -l " + quotedId +
                    " 2>/dev/null | tail -n 80)";
            }
            return std::string();
        }

        inline SchedulerFailureReason probeLocalFailure(const std::string& taskId,
                                                        std::string* schedulerType)
        {
            try
            {
                *schedulerType = _jobquery::JobQuery::detect_scheduler();
                const std::string command = schedulerQueryCommand(*schedulerType, taskId);
                if (command.empty()) return SchedulerFailureReason::GenericFailure;
                return mapFailureText(POLLING::execute_command_pipe(command));
            }
            catch (...) { return SchedulerFailureReason::GenericFailure; }
        }

        inline SchedulerFailureReason probeSSHFailure(
            const std::shared_ptr<VASPMATE_SSH::SSH_operator>& sshOps,
            const std::string& taskId,
            std::string* schedulerType)
        {
            if (!sshOps) return SchedulerFailureReason::GenericFailure;
            try
            {
                *schedulerType = _jobquery::JobQuery::detect_scheduler(sshOps);
                const std::string command = schedulerQueryCommand(*schedulerType, taskId);
                if (command.empty()) return SchedulerFailureReason::GenericFailure;
                return mapFailureText(sshOps->execute_command(command, false));
            }
            catch (...) { return SchedulerFailureReason::GenericFailure; }
        }

        template<typename ManagerType>
        inline bool refreshTask(ManagerType& manager,
                                const std::string& jobName,
                                const std::string& taskUUID,
                                POLLING::Task* task)
        {
            const std::vector<POLLING::Task> tasks = manager.get_Tasks_By_Job(jobName);
            for (std::vector<POLLING::Task>::const_iterator it = tasks.begin(); it != tasks.end(); ++it)
            {
                if (it->task_UUID == taskUUID)
                {
                    *task = *it;
                    return true;
                }
            }
            return false;
        }

        inline bool validSubmittedTask(const POLLING::Task& task)
        {
            return task.task_status == POLLING::Status::PENDING &&
                   !task.task_id.empty() &&
                   !(task.task_id.size() >= 5 && task.task_id.substr(0, 5) == "-ERR_");
        }

        template<typename ManagerType>
        inline PollingRecoveryResult runRecovery(
            ManagerType& manager,
            POLLING::Task& task,
            const std::shared_ptr<RecoveryFileOps>& fileOps,
            SchedulerFailureReason failureReason,
            const std::string& schedulerType)
        {
            PollingRecoveryResult bridgeResult;
            bridgeResult.oldTaskId = task.task_id;

            const std::string taskDirectory = POLLING::extract_directory_path(task.task_submit_path);
            ScriptResourceAdapter resourceAdapter(fileOps, schedulerType);
            RecoveryManager recoveryManager(taskDirectory,
                                            task.task_submit_path,
                                            fileOps,
                                            &resourceAdapter,
                                            4);
            RecoveryResult recoveryResult = recoveryManager.recover(failureReason, task.task_id);
            bridgeResult.status = recoveryResult.status;
            bridgeResult.errorCode = recoveryResult.errorCode;
            bridgeResult.message = recoveryResult.message;
            bridgeResult.artifacts = recoveryResult.artifacts;
            bridgeResult.shouldLog = !recoveryResult.alreadyProcessed && recoveryResult.status != RecoveryStatus::NoError;

            if (!recoveryResult.shouldResubmit()) return bridgeResult;

            std::string archiveDirectory;
            std::string archiveError;
            if (!recoveryManager.archiveOutputs(task.task_id, &archiveDirectory, &archiveError))
            {
                const std::string blockedMessage =
                    "Original failed files could not be archived; automatic resubmission was blocked. " + archiveError;
                recoveryManager.recordSubmission(recoveryResult,
                                                 task.task_id,
                                                 std::string(),
                                                 false,
                                                 blockedMessage);
                bridgeResult.status = recoveryResult.status;
                bridgeResult.message = blockedMessage;
                bridgeResult.artifacts = recoveryResult.artifacts;
                bridgeResult.shouldLog = true;
                return bridgeResult;
            }

            const std::string oldTaskId = task.task_id;
            const int submitCode = manager.submit_Task(task.job_name, task.task_UUID);
            refreshTask(manager, task.job_name, task.task_UUID, &task);
            const bool submitted = submitCode == 0 && validSubmittedTask(task);
            bridgeResult.resubmitted = submitted;
            bridgeResult.newTaskId = task.task_id;

            const std::string submissionMessage = submitted
                ? "Recovery succeeded and task was resubmitted: " + oldTaskId + " -> " + task.task_id
                : "Recovery changes were applied, but task resubmission failed.";
            recoveryManager.recordSubmission(recoveryResult,
                                             oldTaskId,
                                             task.task_id,
                                             submitted,
                                             submissionMessage);
            bridgeResult.status = recoveryResult.status;
            bridgeResult.message = submissionMessage;
            bridgeResult.artifacts = recoveryResult.artifacts;
            bridgeResult.shouldLog = true;
            return bridgeResult;
        }
    }

    inline PollingRecoveryResult recoverFailedTask(POLLING::Task_Manager& manager,
                                                   POLLING::Task& task)
    {
        std::string schedulerType;
        const SchedulerFailureReason failureReason =
            POLLING_BRIDGE_DETAIL::probeLocalFailure(task.task_id, &schedulerType);
        return POLLING_BRIDGE_DETAIL::runRecovery(manager,
                                                  task,
                                                  createLocalRecoveryFileOps(),
                                                  failureReason,
                                                  schedulerType);
    }

    inline PollingRecoveryResult recoverFailedTask(POLLING::Task_Manager_ssh& manager,
                                                   POLLING::Task& task)
    {
        const std::shared_ptr<VASPMATE_SSH::SSH_operator> sshOps = manager.get_ssh_ops();
        std::string schedulerType;
        const SchedulerFailureReason failureReason =
            POLLING_BRIDGE_DETAIL::probeSSHFailure(sshOps, task.task_id, &schedulerType);
        return POLLING_BRIDGE_DETAIL::runRecovery(manager,
                                                  task,
                                                  createSSHRecoveryFileOps(sshOps),
                                                  failureReason,
                                                  schedulerType);
    }
    namespace POLLING_BRIDGE_DETAIL
    {
        template<typename ManagerType>
        inline PollingRecoveryResult finalizeCompleted(
            ManagerType& manager,
            POLLING::Task& task,
            const std::shared_ptr<RecoveryFileOps>& fileOps)
        {
            (void)manager;
            PollingRecoveryResult bridgeResult;
            bridgeResult.newTaskId = task.task_id;
            const std::string taskDirectory = POLLING::extract_directory_path(task.task_submit_path);
            RecoveryManager recoveryManager(taskDirectory, task.task_submit_path, fileOps, 0, 4);
            RecoveryResult recoveryResult;
            bool handled = recoveryManager.finalizeRecoveredRun(task.task_id, "COMPLETED", &recoveryResult);
            if (!handled && !recoveryResult.alreadyProcessed)
                handled = recoveryManager.diagnoseCompletedRun(task.task_id, &recoveryResult);
            bridgeResult.status = recoveryResult.status;
            bridgeResult.errorCode = recoveryResult.errorCode;
            bridgeResult.message = recoveryResult.message;
            bridgeResult.artifacts = recoveryResult.artifacts;
            bridgeResult.shouldLog = handled && !recoveryResult.alreadyProcessed;
            return bridgeResult;
        }
    }

    inline PollingRecoveryResult finalizeCompletedTask(POLLING::Task_Manager& manager,
                                                       POLLING::Task& task)
    {
        return POLLING_BRIDGE_DETAIL::finalizeCompleted(manager, task, createLocalRecoveryFileOps());
    }

    inline PollingRecoveryResult finalizeCompletedTask(POLLING::Task_Manager_ssh& manager,
                                                       POLLING::Task& task)
    {
        return POLLING_BRIDGE_DETAIL::finalizeCompleted(manager, task,
            createSSHRecoveryFileOps(manager.get_ssh_ops()));
    }

}

#endif
