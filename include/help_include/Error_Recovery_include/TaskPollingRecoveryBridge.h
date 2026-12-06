#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_TASK_POLLING_BRIDGE_H
#define VASPMATE_ERROR_RECOVERY_TASK_POLLING_BRIDGE_H

#include "ErrorTypes.h"
#include "RecoveryFileOps.h"
#include "../../include/Task_Polling_include/Task_Manager.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <string>

namespace ERROR_RECOVERY
{
    inline std::string recoveryUpperCopy(const std::string& value)
    {
        std::string result(value);
        std::transform(result.begin(), result.end(), result.begin(),
                       [](unsigned char c)
                       {
                           return static_cast<char>(std::toupper(c));
                       });
        return result;
    }

    inline SchedulerFailureReason schedulerReasonFromText(
        const std::string& raw)
    {
        const std::string text = recoveryUpperCopy(raw);

        if (text.find("PREEMPT") != std::string::npos)
            return SchedulerFailureReason::Preempted;

        if (text.find("NODE_FAIL") != std::string::npos ||
            text.find("NODE FAILURE") != std::string::npos ||
            text.find("NODEFAIL") != std::string::npos)
            return SchedulerFailureReason::NodeFailure;

        if (text.find("OUT_OF_MEMORY") != std::string::npos ||
            text.find("OUT OF MEMORY") != std::string::npos ||
            text.find("TERM_MEMLIMIT") != std::string::npos ||
            text.find("OOM") != std::string::npos)
            return SchedulerFailureReason::OutOfMemory;

        if (text.find("TIMEOUT") != std::string::npos ||
            text.find("TIME LIMIT") != std::string::npos ||
            text.find("TERM_RUNLIMIT") != std::string::npos ||
            text.find("WALLTIME") != std::string::npos)
            return SchedulerFailureReason::Timeout;

        if (text.find("CANCELLED") != std::string::npos ||
            text.find("CANCELED") != std::string::npos)
            return SchedulerFailureReason::Cancelled;

        if (text.find("FAILED") != std::string::npos ||
            text.find("EXIT") != std::string::npos)
            return SchedulerFailureReason::GenericFailure;

        return SchedulerFailureReason::Unknown;
    }

    inline std::string recoveryShellQuote(const std::string& value)
    {
        std::string result("'");
        for (std::size_t i = 0; i < value.size(); ++i)
        {
            if (value[i] == '\'')
                result += "'\\''";
            else
                result += value[i];
        }
        result += "'";
        return result;
    }

    inline SchedulerFailureReason probeSchedulerFailure(
        POLLING::Task_Manager&,
        const std::string& taskId)
    {
        const std::string quotedId = recoveryShellQuote(taskId);
        const std::string commands[] =
        {
            "sacct -j " + quotedId +
                " --noheader --parsable2 --format=State 2>/dev/null",
            "qstat -fx " + quotedId + " 2>/dev/null",
            "bjobs -l " + quotedId + " 2>/dev/null"
        };

        for (std::size_t i = 0;
             i < sizeof(commands) / sizeof(commands[0]);
             ++i)
        {
            const std::string output =
                POLLING::execute_command_pipe(commands[i]);

            const SchedulerFailureReason reason =
                schedulerReasonFromText(output);

            if (reason != SchedulerFailureReason::Unknown)
                return reason;
        }

        return SchedulerFailureReason::GenericFailure;
    }

    inline SchedulerFailureReason probeSchedulerFailure(
        POLLING::Task_Manager_ssh& manager,
        const std::string& taskId)
    {
        const std::string quotedId = recoveryShellQuote(taskId);
        const std::string commands[] =
        {
            "sacct -j " + quotedId +
                " --noheader --parsable2 --format=State 2>/dev/null",
            "qstat -fx " + quotedId + " 2>/dev/null",
            "bjobs -l " + quotedId + " 2>/dev/null"
        };

        for (std::size_t i = 0;
             i < sizeof(commands) / sizeof(commands[0]);
             ++i)
        {
            const std::string output =
                POLLING::execute_command_ssh(
                    commands[i],
                    manager.get_ssh_ops());

            const SchedulerFailureReason reason =
                schedulerReasonFromText(output);

            if (reason != SchedulerFailureReason::Unknown)
                return reason;
        }

        return SchedulerFailureReason::GenericFailure;
    }

    inline std::shared_ptr<RecoveryFileOps> createRecoveryFileOps(
        POLLING::Task_Manager&)
    {
        return std::shared_ptr<RecoveryFileOps>(
            new LocalRecoveryFileOps());
    }

    inline std::shared_ptr<RecoveryFileOps> createRecoveryFileOps(
        POLLING::Task_Manager_ssh& manager)
    {
        return std::shared_ptr<RecoveryFileOps>(
            new SSHRecoveryFileOps(manager.get_ssh_ops()));
    }
}

#endif
