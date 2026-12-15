#include "process.h"

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace omnicapsule {

namespace {

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

std::wstring quote_arg(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) return a;
    std::wstring out = L"\"";
    for (size_t i = 0; i < a.size(); ++i) {
        size_t bs = 0;
        while (i < a.size() && a[i] == L'\\') {
            ++bs;
            ++i;
        }
        if (i == a.size()) {
            out.append(bs * 2, L'\\');
            break;
        } else if (a[i] == L'"') {
            out.append(bs * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(bs, L'\\');
            out.push_back(a[i]);
        }
    }
    out.push_back(L'"');
    return out;
}

}  // namespace

bool run_process_and_wait(const std::string& exe, const std::vector<std::string>& args,
                          const std::vector<EnvVar>& extra_env, int* exit_code, std::string* error) {
    for (const auto& kv : extra_env) {
        SetEnvironmentVariableW(utf8_to_wide(kv.name).c_str(), utf8_to_wide(kv.value).c_str());
    }
    const std::wstring wexe = utf8_to_wide(exe);
    std::wstring cmd = quote_arg(wexe);
    for (const auto& a : args) {
        cmd.push_back(L' ');
        cmd += quote_arg(utf8_to_wide(a));
    }

    STARTUPINFOW si{};
    PROCESS_INFORMATION pi{};
    si.cb = sizeof(si);
    if (!CreateProcessW(wexe.c_str(), &cmd[0], nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
        if (error) *error = "Failed to spawn '" + exe + "' (Win32 error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (exit_code) *exit_code = (int)code;
    return true;
}

}  // namespace omnicapsule

#else

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

namespace omnicapsule {

bool run_process_and_wait(const std::string& exe, const std::vector<std::string>& args,
                          const std::vector<EnvVar>& extra_env, int* exit_code, std::string* error) {
    pid_t pid = fork();
    if (pid < 0) {
        if (error) *error = std::string("fork failed: ") + strerror(errno);
        return false;
    }
    if (pid == 0) {
        for (const auto& kv : extra_env) {
            setenv(kv.name.c_str(), kv.value.c_str(), 1);
        }
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(exe.c_str()));
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execv(exe.c_str(), argv.data());
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            if (error) *error = std::string("waitpid failed: ") + strerror(errno);
            return false;
        }
    }
    if (exit_code) {
        *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1);
    }
    return true;
}

}  // namespace omnicapsule

#endif

