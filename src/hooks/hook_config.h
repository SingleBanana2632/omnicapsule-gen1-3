#pragma once

#include "../runtime/config.h"

namespace solo {

void hooks_set_config(const omnicapsule::QolConfig& cfg);
const omnicapsule::QolConfig& hooks_config();

}  // namespace solo

