#pragma once
#ifndef VASPMATE_ERROR_RECOVERY_ERROR_CATALOG_H
#define VASPMATE_ERROR_RECOVERY_ERROR_CATALOG_H

#include "ErrorTypes.h"

namespace ERROR_RECOVERY
{
    class ErrorCatalog
    {
    public:
        static const std::vector<ErrorRule>& rules();
        static const ErrorRule* find(ErrorCode code);
    };
}

#endif
