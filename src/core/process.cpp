#include "core/process.h"

#include <filesystem>
#include <iterator>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// windows.h first
#include <shellapi.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace dnd {

#ifdef _WIN32
namespace {
std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

// Quotes one argument the way CommandLineToArgvW reads it back.
std::wstring quoted(const std::wstring& arg) {
    std::wstring out = L"\"";
    std::size_t slashes = 0;
    for (const wchar_t c : arg) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out.push_back(c);
    }
    out.append(slashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}
} // namespace

int runProcess(const std::vector<std::string>& args) {
    if (args.empty()) return -1;
    std::wstring command;
    for (const auto& a : args) {
        if (!command.empty()) command.push_back(L' ');
        command += quoted(widen(a));
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return -1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
}

std::string allowThroughFirewall(const std::string& ruleName) {
    wchar_t buffer[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0) return "couldn't find the program's path";
    const std::wstring exe(buffer, length);
    const std::wstring name = widen(ruleName);
    // One elevated cmd runs both netsh calls, so there is a single admin prompt. The command
    // doesn't start with a quote, so cmd keeps the inner quotes as they are.
    const std::wstring params = L"/c netsh advfirewall firewall delete rule name=all dir=in program=\"" + exe +
                                L"\" >nul & netsh advfirewall firewall add rule name=\"" + name +
                                L"\" dir=in action=allow program=\"" + exe + L"\" enable=yes profile=any";
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.lpFile = L"cmd.exe";
    info.lpParameters = params.c_str();
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info)) {
        if (GetLastError() == ERROR_CANCELLED) return "the admin prompt was cancelled";
        return "couldn't start netsh";
    }
    if (info.hProcess == nullptr) return "couldn't start netsh";
    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);
    return code == 0 ? "" : "netsh failed (exit code " + std::to_string(code) + ")";
}
BackgroundProcess::~BackgroundProcess() { stop(); }

bool BackgroundProcess::start(const std::vector<std::string>& args, const std::string& outputPath) {
    stop();
    if (args.empty()) return false;
    std::wstring command;
    for (const auto& a : args) {
        if (!command.empty()) command.push_back(L' ');
        command += quoted(widen(a));
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    HANDLE output = INVALID_HANDLE_VALUE;
    if (!outputPath.empty()) {
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE}; // inherited by the child
        output = CreateFileW(widen(outputPath).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (output != INVALID_HANDLE_VALUE) {
            si.dwFlags |= STARTF_USESTDHANDLES;
            si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
            si.hStdOutput = output;
            si.hStdError = output;
        }
    }
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, output != INVALID_HANDLE_VALUE,
                                   CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &si, &pi);
    if (output != INVALID_HANDLE_VALUE) CloseHandle(output); // the child has its own copy
    if (!ok) return false;
    // A job that kills the process when the app's handle to it closes (also on a crash).
    job_ = CreateJobObjectW(nullptr, nullptr);
    if (job_) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        AssignProcessToJobObject(job_, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    process_ = pi.hProcess;
    return true;
}

bool BackgroundProcess::running() {
    return process_ && WaitForSingleObject(static_cast<HANDLE>(process_), 0) == WAIT_TIMEOUT;
}

void BackgroundProcess::stop() {
    if (process_) {
        TerminateProcess(static_cast<HANDLE>(process_), 0);
        WaitForSingleObject(static_cast<HANDLE>(process_), 2000);
        CloseHandle(static_cast<HANDLE>(process_));
        process_ = nullptr;
    }
    if (job_) {
        CloseHandle(static_cast<HANDLE>(job_));
        job_ = nullptr;
    }
}
std::string executablePath() {
    wchar_t buffer[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    return length == 0 ? std::string() : std::filesystem::path(std::wstring(buffer, length)).u8string();
}

bool launchDetached(const std::vector<std::string>& args) {
    if (args.empty()) return false;
    std::wstring command;
    for (const auto& a : args) {
        if (!command.empty()) command.push_back(L' ');
        command += quoted(widen(a));
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
#else
int runProcess(const std::vector<std::string>& args) {
    if (args.empty()) return -1;
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        execvp(argv[0], argv.data());
        _exit(127); // not found
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

std::string allowThroughFirewall(const std::string& /*ruleName*/) {
    return "only Windows firewall rules can be added from the app";
}
BackgroundProcess::~BackgroundProcess() { stop(); }

bool BackgroundProcess::start(const std::vector<std::string>& args, const std::string& outputPath) {
    stop();
    if (args.empty()) return false;
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        setpgid(0, 0);
        if (!outputPath.empty()) {
            const int fd = open(outputPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
            if (fd >= 0) {
                dup2(fd, STDOUT_FILENO);
                dup2(fd, STDERR_FILENO);
                close(fd);
            }
        }
        execvp(argv[0], argv.data());
        _exit(127);
    }
    pid_ = pid;
    return true;
}

bool BackgroundProcess::running() {
    if (pid_ <= 0) return false;
    int status = 0;
    if (waitpid(pid_, &status, WNOHANG) == 0) return true;
    pid_ = -1; // exited (and reaped)
    return false;
}

void BackgroundProcess::stop() {
    if (pid_ <= 0) return;
    kill(pid_, SIGTERM);
    for (int i = 0; i < 40; ++i) { // up to 2 s, then force it
        int status = 0;
        if (waitpid(pid_, &status, WNOHANG) != 0) {
            pid_ = -1;
            return;
        }
        usleep(50000);
    }
    kill(pid_, SIGKILL);
    waitpid(pid_, nullptr, 0);
    pid_ = -1;
}
std::string executablePath() {
    std::error_code ec;
    const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    return ec ? std::string() : exe.string();
}

bool launchDetached(const std::vector<std::string>& args) {
    if (args.empty()) return false;
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    // Fork twice so the program isn't this app's child (nothing to reap, survives our exit).
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        setsid();
        if (fork() == 0) {
            execvp(argv[0], argv.data());
            _exit(127);
        }
        _exit(0);
    }
    waitpid(pid, nullptr, 0);
    return true;
}
#endif

std::string downloadFile(const std::string& url, const std::string& outPath) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(outPath).parent_path(), ec);
    const int code = runProcess({"curl", "-fsSL", "--retry", "2", "--connect-timeout", "20", "-o", outPath, url});
    if (code == 0) return "";
    std::filesystem::remove(std::filesystem::u8path(outPath), ec);
    if (code == 127 || code == -1) return "curl was not found (it is needed for downloads)";
    if (code == 6 || code == 7 || code == 28) return "no connection to " + url.substr(0, url.find('/', 8));
    if (code == 22) return "the server refused " + url;
    return "curl failed (exit code " + std::to_string(code) + ") for " + url;
}

} // namespace dnd
