#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_ERROR_HANDLER_H
#define VASPMATE_ERROR_RECOVERY_ERROR_HANDLER_H

#include "ErrorTypes.h"
#include "RecoveryFileOps.h"

#include <memory>
#include <string>
#include <vector>

namespace ERROR_RECOVERY
{
    class ErrorHandler
    {
    public:
        ErrorHandler(const std::string& taskDirectory,
                     const std::shared_ptr<RecoveryFileOps>& fileOps);

        DetectedError detectPrimary(
            SchedulerFailureReason schedulerReason) const;

        std::vector<DetectedError> detectAll(
            SchedulerFailureReason schedulerReason) const;

    private:
        std::string taskDirectory_;
        std::shared_ptr<RecoveryFileOps> fileOps_;

        std::vector<DetectedError> scanFile(
            const std::string& path,
            ErrorSource source) const;

        DetectedError schedulerError(
            SchedulerFailureReason reason) const;
    };
}

#endif
