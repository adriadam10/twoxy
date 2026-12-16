// Fallback for builds where generated/rso_prelink.cpp has not been produced yet
// (generate-data-init writes it from the project's inputs.rso): no prelinked RSO modules.
#include "rso_prelink.h"

extern const uint32_t kGuestRsoPrelinkCount = 0u;
extern const GuestRsoPrelink kGuestRsoPrelinks[] = {{"", 0u, 0u, 0u, 0u, nullptr, nullptr, 0u, 0u, nullptr, 0u}};
