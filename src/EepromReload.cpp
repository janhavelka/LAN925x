#if defined(LAN925X_ENABLE_EEPROM_WRITE) && LAN925X_ENABLE_EEPROM_WRITE
#include "LAN925x/Controller.h"

namespace lan925x {

EepromMaintenanceResult Controller::EepromMaintenance::startReload(
    std::int64_t deadline, std::uint16_t limit, std::uint16_t csr) noexcept {
    return begin(Operation::EepromReload,0,0,0,0,deadline,limit,csr);
}

} // namespace lan925x
#endif
