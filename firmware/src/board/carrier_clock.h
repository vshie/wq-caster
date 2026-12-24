// The clock on the carrier board, on the sensor bus. See core::BackupClock.
#pragma once
#include "backup_clock.h"

namespace carrier {

core::BackupClock& clock();

}  // namespace carrier
