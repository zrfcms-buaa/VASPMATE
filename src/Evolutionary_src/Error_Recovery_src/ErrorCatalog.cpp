#include "../../include/Error_Recovery_include/ErrorCatalog.h"

namespace ERROR_RECOVERY
{
    const std::vector<ErrorRule>& ErrorCatalog::rules()
    {
        static const std::vector<ErrorRule> catalog =
        {
            {
                ErrorCode::TooFewBands,
                ErrorCategory::Electronic,
                ErrorSource::Unknown,
                { "TOO FEW BANDS" },
                RecoveryAction::IncreaseNbands,
                "NBANDS",
                "1.10",
                100,
                2
            },
            {
                ErrorCode::NbandsNotSufficient,
                ErrorCategory::Electronic,
                ErrorSource::Unknown,
                { "number of bands is not sufficient" },
                RecoveryAction::IncreaseNbands,
                "NBANDS",
                "1.10",
                95,
                1
            },
            {
                ErrorCode::Eddrmm,
                ErrorCategory::Electronic,
                ErrorSource::Unknown,
                { "WARNING in EDDRMM" },
                RecoveryAction::SetIncar,
                "ALGO",
                "Normal",
                90,
                1
            },
            {
                ErrorCode::Pssyevx,
                ErrorCategory::Numerical,
                ErrorSource::Unknown,
                { "ERROR in subspace rotation PSSYEVX" },
                RecoveryAction::SetIncar,
                "ALGO",
                "Normal",
                89,
                1
            },
            {
                ErrorCode::AlgoTet,
                ErrorCategory::Electronic,
                ErrorSource::Unknown,
                {
                    "Tetrahedron method fails",
                    "ALGO=A and IALGO=5X",
                    "ALGO and tetrahedron"
                },
                RecoveryAction::SetIncar,
                "ALGO",
                "Normal",
                88,
                1
            },
            {
                ErrorCode::ElfKpar,
                ErrorCategory::Parallelization,
                ErrorSource::Unknown,
                {
                    "ELF: KPAR>1 not implemented",
                    "ELF: KPAR > 1 not implemented"
                },
                RecoveryAction::SetIncar,
                "KPAR",
                "1",
                87,
                1
            },
            {
                ErrorCode::DfptNcore,
                ErrorCategory::Parallelization,
                ErrorSource::Unknown,
                {
                    "PEAD routines do not work for NCORE",
                    "PEAD routines do not work with NCORE"
                },
                RecoveryAction::UnsetIncar,
                "NCORE,NPAR",
                "",
                86,
                1
            },
            {
                ErrorCode::WavecarReadError,
                ErrorCategory::RestartFile,
                ErrorSource::Unknown,
                {
                    "ERROR: while reading WAVECAR",
                    "ERROR reading WAVECAR",
                    "WAVECAR is invalid",
                    "WAVECAR: file read error",
                    "WAVECAR not read"
                },
                RecoveryAction::MoveFile,
                "WAVECAR",
                "ISTART=0",
                85,
                1
            },
            {
                ErrorCode::NodeFailure,
                ErrorCategory::Scheduler,
                ErrorSource::Scheduler,
                { "NODE_FAIL", "NODE FAILURE" },
                RecoveryAction::RetryUnchanged,
                "",
                "",
                80,
                2
            },
            {
                ErrorCode::Preempted,
                ErrorCategory::Scheduler,
                ErrorSource::Scheduler,
                { "PREEMPTED", "PREEMPTION" },
                RecoveryAction::RetryUnchanged,
                "",
                "",
                79,
                2
            },
            {
                ErrorCode::Timeout,
                ErrorCategory::Scheduler,
                ErrorSource::Scheduler,
                { "TIMEOUT", "WALLTIME", "TERM_RUNLIMIT" },
                RecoveryAction::IncreaseWalltime,
                "walltime",
                "1.50",
                78,
                1
            },
            {
                ErrorCode::OutOfMemory,
                ErrorCategory::Scheduler,
                ErrorSource::Scheduler,
                {
                    "OUT_OF_MEMORY",
                    "OUT OF MEMORY",
                    "OOM",
                    "TERM_MEMLIMIT"
                },
                RecoveryAction::IncreaseMemory,
                "memory",
                "1.50",
                77,
                1
            },
            {
                ErrorCode::Edddav,
                ErrorCategory::Numerical,
                ErrorSource::Unknown,
                { "Error EDDDAV", "ERROR EDDDAV" },
                RecoveryAction::DetectOnly,
                "",
                "",
                70,
                0
            },
            {
                ErrorCode::Brmix,
                ErrorCategory::Electronic,
                ErrorSource::Unknown,
                { "BRMIX: very serious problems" },
                RecoveryAction::DetectOnly,
                "",
                "",
                69,
                0
            },
            {
                ErrorCode::Zpotrf,
                ErrorCategory::Numerical,
                ErrorSource::Unknown,
                {
                    "LAPACK: Routine ZPOTRF failed",
                    "ZPOTRF failed"
                },
                RecoveryAction::DetectOnly,
                "",
                "",
                68,
                0
            },
            {
                ErrorCode::InputReadError,
                ErrorCategory::Input,
                ErrorSource::Unknown,
                {
                    "Error reading item",
                    "ERROR reading item",
                    "Error reading INCAR",
                    "Error reading input"
                },
                RecoveryAction::DetectOnly,
                "",
                "",
                67,
                0
            }
        };

        return catalog;
    }

    const ErrorRule* ErrorCatalog::find(ErrorCode code)
    {
        const std::vector<ErrorRule>& catalog = rules();

        for (std::vector<ErrorRule>::const_iterator item =
                 catalog.begin();
             item != catalog.end();
             ++item)
        {
            if (item->code == code)
                return &(*item);
        }

        return 0;
    }
}
