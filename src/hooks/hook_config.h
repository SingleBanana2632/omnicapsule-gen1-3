#pragma once

#include "../runtime/config.h"

namespace solo {

void hooks_set_config(const pokerecomp::QolConfig& cfg);
const pokerecomp::QolConfig& hooks_config();

}  // namespace solo

