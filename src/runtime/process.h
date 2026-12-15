#pragma once

#include <string>
#include <vector>

namespace omnicapsule {

struct EnvVar {
    std::string name;
    std::string value;
};

/* Runs `exe` with `args` (excluding argv[0]) and extra environment variables,
 * waits for exit, and writes its exit code to `exit_code`. Returns false only
 * if the process could not be spawned. */
bool run_process_and_wait(const std::string& exe, const std::vector<std::string>& args,
                          const std::vector<EnvVar>& extra_env, int* exit_code, std::string* error);

}  // namespace omnicapsule

