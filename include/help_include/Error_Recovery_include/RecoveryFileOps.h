#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_FILE_OPS_H
#define VASPMATE_ERROR_RECOVERY_FILE_OPS_H

#include <memory>
#include <string>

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
                              std::string& content,
                              std::string* errorMessage = 0) const = 0;
        virtual bool writeTextAtomic(const std::string& path,
                                     const std::string& content,
                                     std::string* errorMessage = 0) const = 0;
        virtual bool appendText(const std::string& path,
                                const std::string& content,
                                std::string* errorMessage = 0) const = 0;
        virtual bool createDirectories(const std::string& path,
                                       std::string* errorMessage = 0) const = 0;
        virtual bool copyFile(const std::string& source,
                              const std::string& destination,
                              std::string* errorMessage = 0) const = 0;
        virtual bool moveFile(const std::string& source,
                              const std::string& destination,
                              std::string* errorMessage = 0) const = 0;
        virtual bool removeFile(const std::string& path,
                                std::string* errorMessage = 0) const = 0;
        virtual bool acquireLock(const std::string& lockPath,
                                 std::string* errorMessage = 0) const = 0;
        virtual void releaseLock(const std::string& lockPath) const = 0;
    };

    class LocalRecoveryFileOps : public RecoveryFileOps
    {
    public:
        bool exists(const std::string& path) const override;
        bool readText(const std::string& path,
                      std::string& content,
                      std::string* errorMessage = 0) const override;
        bool writeTextAtomic(const std::string& path,
                             const std::string& content,
                             std::string* errorMessage = 0) const override;
        bool appendText(const std::string& path,
                        const std::string& content,
                        std::string* errorMessage = 0) const override;
        bool createDirectories(const std::string& path,
                               std::string* errorMessage = 0) const override;
        bool copyFile(const std::string& source,
                      const std::string& destination,
                      std::string* errorMessage = 0) const override;
        bool moveFile(const std::string& source,
                      const std::string& destination,
                      std::string* errorMessage = 0) const override;
        bool removeFile(const std::string& path,
                        std::string* errorMessage = 0) const override;
        bool acquireLock(const std::string& lockPath,
                         std::string* errorMessage = 0) const override;
        void releaseLock(const std::string& lockPath) const override;
    };

    class SSHRecoveryFileOps : public RecoveryFileOps
    {
    public:
        explicit SSHRecoveryFileOps(
            const std::shared_ptr<VASPMATE_SSH::SSH_operator>& sshOps);

        bool exists(const std::string& path) const override;
        bool readText(const std::string& path,
                      std::string& content,
                      std::string* errorMessage = 0) const override;
        bool writeTextAtomic(const std::string& path,
                             const std::string& content,
                             std::string* errorMessage = 0) const override;
        bool appendText(const std::string& path,
                        const std::string& content,
                        std::string* errorMessage = 0) const override;
        bool createDirectories(const std::string& path,
                               std::string* errorMessage = 0) const override;
        bool copyFile(const std::string& source,
                      const std::string& destination,
                      std::string* errorMessage = 0) const override;
        bool moveFile(const std::string& source,
                      const std::string& destination,
                      std::string* errorMessage = 0) const override;
        bool removeFile(const std::string& path,
                        std::string* errorMessage = 0) const override;
        bool acquireLock(const std::string& lockPath,
                         std::string* errorMessage = 0) const override;
        void releaseLock(const std::string& lockPath) const override;

    private:
        std::shared_ptr<VASPMATE_SSH::SSH_operator> sshOps_;

        bool runMarkedCommand(const std::string& command,
                              std::string* output,
                              std::string* errorMessage) const;
    };

    std::string joinRecoveryPath(const std::string& directory,
                                 const std::string& name);
    std::string recoveryBaseName(const std::string& path);
}

#endif
