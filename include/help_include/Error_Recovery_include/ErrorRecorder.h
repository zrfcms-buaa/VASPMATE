#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_ERROR_RECORDER_H
#define VASPMATE_ERROR_RECOVERY_ERROR_RECORDER_H

#include "ErrorTypes.h"
#include "RecoveryFileOps.h"

#include <memory>
#include <string>

namespace ERROR_RECOVERY
{
    class ErrorRecorder
    {
    public:
        ErrorRecorder(const std::string& taskDirectory,
                      const std::shared_ptr<RecoveryFileOps>& fileOps);

        int countAttempts(ErrorCode code) const;
        int countTotalAttempts() const;
        bool hasRecordForTask(ErrorCode code,
                              const std::string& taskId) const;

        bool append(const RecoveryRecord& record,
                    std::string* errorMessage = 0) const;

        const std::string& historyPath() const
        {
            return historyPath_;
        }

    private:
        std::string taskDirectory_;
        std::string recoveryDirectory_;
        std::string historyPath_;
        std::shared_ptr<RecoveryFileOps> fileOps_;
    };
}

#endif
