#include "weiqi/katago_gtp.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <sstream>
#include <vector>

namespace weiqi {

KataGoGtp::KataGoGtp() {
    const char *selection = std::getenv("WEIQI_AI_ENGINE");
    if (selection && *selection && std::string(selection) != "katago" && std::string(selection) != "gnugo") {
        name_ = "AI";
        reason_ = "WEIQI_AI_ENGINE 只支持 katago 或 gnugo";
        return;
    }
    gnugo_ = selection && std::string(selection) == "gnugo";
    if (gnugo_) {
        name_ = "GNU Go";
        const wchar_t *path = _wgetenv(L"WEIQI_GNUGO_PATH");
        if (!path || !*path || std::wstring(path).find(L'"') != std::wstring::npos) {
            reason_ = "请设置 WEIQI_GNUGO_PATH 为 GNU Go 可执行文件的完整路径";
            return;
        }
        int level = 1;
        if (const char *configured = std::getenv("WEIQI_GNUGO_LEVEL"); configured && *configured) {
            try {
                size_t used{};
                level = std::stoi(configured, &used);
                if (used != std::string(configured).size() || level < 1 || level > 10)
                    throw std::invalid_argument("level");
            } catch (...) {
                reason_ = "WEIQI_GNUGO_LEVEL 必须是 1 到 10 的整数";
                return;
            }
        }
        command_line_ = L"\"" + std::wstring(path) + L"\" --mode gtp --quiet --chinese-rules --level " +
                        std::to_wstring(level);
    } else if (const wchar_t *configured = _wgetenv(L"WEIQI_KATAGO_COMMAND"); configured && *configured)
        command_line_ = configured;
    else
        reason_ = "未配置 AI 引擎：请选择 GNU Go 或配置 WEIQI_KATAGO_COMMAND";
}

KataGoGtp::~KataGoGtp() {
    stop();
}
bool KataGoGtp::available() const noexcept {
    return !command_line_.empty();
}

bool KataGoGtp::start_locked() {
    if (process_)
        return true;
    if (command_line_.empty())
        return false;
    SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
    HANDLE child_stdin{}, child_stdout{}, parent_stdin{}, parent_stdout{};
    if (!CreatePipe(&parent_stdout, &child_stdout, &security, 0) ||
        !SetHandleInformation(parent_stdout, HANDLE_FLAG_INHERIT, 0) ||
        !CreatePipe(&child_stdin, &parent_stdin, &security, 0) ||
        !SetHandleInformation(parent_stdin, HANDLE_FLAG_INHERIT, 0)) {
        reason_ = "无法创建 GTP 管道";
        if (child_stdout)
            CloseHandle(child_stdout);
        if (parent_stdout)
            CloseHandle(parent_stdout);
        if (child_stdin)
            CloseHandle(child_stdin);
        if (parent_stdin)
            CloseHandle(parent_stdin);
        return false;
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    startup.hStdInput = child_stdin;
    startup.hStdOutput = child_stdout;
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    std::wstring executable;
    if (command_line_.front() == '"') {
        const auto close = command_line_.find('"', 1);
        executable = close == std::wstring::npos ? command_line_ : command_line_.substr(1, close - 1);
    } else
        executable = command_line_.substr(0, command_line_.find_first_of(L" \t"));
    PROCESS_INFORMATION info{};
    std::vector<wchar_t> mutable_command(command_line_.begin(), command_line_.end());
    mutable_command.push_back('\0');
    const BOOL created = CreateProcessW(executable.c_str(), mutable_command.data(), nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info);
    CloseHandle(child_stdin);
    CloseHandle(child_stdout);
    if (!created) {
        CloseHandle(parent_stdin);
        CloseHandle(parent_stdout);
        reason_ = "无法启动 GTP 子进程";
        return false;
    }
    CloseHandle(info.hThread);
    process_ = info.hProcess;
    stdin_write_ = parent_stdin;
    stdout_read_ = parent_stdout;
    const auto version = command_locked("protocol_version");
    if (!version || *version != "2") {
        if (version)
            reason_ = "GTP 引擎必须支持协议版本 2";
        stop();
        return false;
    }
    reason_ = name_ + " GTP 已就绪";
    return true;
}

std::optional<std::string> KataGoGtp::command_locked(const std::string &command) {
    if (!start_locked() && !process_)
        return std::nullopt;
    const std::string request = command + "\n";
    DWORD written{};
    if (!WriteFile(static_cast<HANDLE>(stdin_write_), request.data(), static_cast<DWORD>(request.size()),
                   &written, nullptr) ||
        written != request.size()) {
        reason_ = "向 GTP 引擎发送命令失败";
        stop();
        return std::nullopt;
    }
    std::string response;
    std::array<char, 256> buffer{};
    auto complete_response = [&response] {
        return response.find("\n\n") != std::string::npos || response.find("\r\n\r\n") != std::string::npos;
    };
    int timeout_ms = 30000;
    const char *configured_timeout = std::getenv("WEIQI_GTP_TIMEOUT_MS");
    if (!configured_timeout || !*configured_timeout)
        configured_timeout = std::getenv("WEIQI_KATAGO_TIMEOUT_MS");
    if (const char *configured = configured_timeout) {
        try {
            timeout_ms = std::clamp(std::stoi(configured), 100, 300000);
        } catch (...) {
        }
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (!complete_response() && response.size() < 65536) {
        DWORD available{};
        if (std::chrono::steady_clock::now() >= deadline) {
            reason_ = "GTP 引擎响应超时";
            stop();
            return std::nullopt;
        }
        if (!PeekNamedPipe(static_cast<HANDLE>(stdout_read_), nullptr, 0, nullptr, &available, nullptr)) {
            reason_ = "GTP 引擎意外退出";
            stop();
            return std::nullopt;
        }
        if (available == 0) {
            Sleep(5);
            continue;
        }
        DWORD read{};
        if (!ReadFile(static_cast<HANDLE>(stdout_read_), buffer.data(), static_cast<DWORD>(buffer.size()),
                      &read, nullptr) ||
            read == 0) {
            reason_ = "GTP 引擎意外退出";
            stop();
            return std::nullopt;
        }
        response.append(buffer.data(), read);
    }
    if (!response.starts_with("=")) {
        reason_ = "GTP 引擎返回错误：" + response;
        return std::nullopt;
    }
    auto text = response.substr(1);
    auto end = text.find("\r\n\r\n");
    if (end == std::string::npos)
        end = text.find("\n\n");
    if (end != std::string::npos)
        text.resize(end);
    while (!text.empty() && (text.front() == ' ' || text.front() == '\n' || text.front() == '\r'))
        text.erase(text.begin());
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
        text.pop_back();
    reason_ = name_ + " GTP 已就绪";
    return text;
}

std::string KataGoGtp::status() {
    std::lock_guard lock(mutex_);
    if (command_line_.empty())
        return reason_;
    (void)start_locked();
    return reason_;
}
bool KataGoGtp::ready() {
    return probe().first;
}
std::pair<bool, std::string> KataGoGtp::probe() {
    std::lock_guard lock(mutex_);
    const bool ready = start_locked();
    return {ready, reason_};
}

bool KataGoGtp::new_game(int board_size) {
    std::lock_guard lock(mutex_);
    return command_locked("boardsize " + std::to_string(board_size)).has_value() &&
           command_locked("clear_board").has_value() && command_locked("komi 7.5").has_value() &&
           (gnugo_ || command_locked("kata-set-rules chinese").has_value());
}
std::string KataGoGtp::vertex(int x, int y, int board_size) {
    if (x < 0 || y < 0)
        return "pass";
    char column = static_cast<char>('A' + x + (x >= 8));
    return std::string(1, column) + std::to_string(board_size - y);
}
bool KataGoGtp::play(Stone color, int x, int y, int board_size) {
    std::lock_guard lock(mutex_);
    return command_locked("play " + std::string(color == Stone::black ? "B " : "W ") +
                          vertex(x, y, board_size))
        .has_value();
}
std::optional<std::pair<int, int>> KataGoGtp::genmove(Stone color, int board_size) {
    const auto result = generate_move(color, board_size);
    if (result.kind != GtpMoveKind::place)
        return std::nullopt;
    return std::pair{result.x, result.y};
}

GtpMove KataGoGtp::generate_move(Stone color, int board_size) {
    std::lock_guard lock(mutex_);
    const auto response = command_locked("genmove " + std::string(color == Stone::black ? "B" : "W"));
    if (!response)
        return {GtpMoveKind::error, -1, -1, reason_};
    std::string keyword = *response;
    std::transform(keyword.begin(), keyword.end(), keyword.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (keyword == "pass")
        return {GtpMoveKind::pass};
    if (keyword == "resign")
        return {GtpMoveKind::resign};
    if (response->size() < 2)
        return {GtpMoveKind::error, -1, -1, "GTP 引擎返回了无效坐标"};
    const char column = static_cast<char>(std::toupper(static_cast<unsigned char>((*response)[0])));
    int row{};
    try {
        size_t used{};
        row = std::stoi(response->substr(1), &used);
        if (used != response->size() - 1)
            throw std::invalid_argument("coordinate");
    } catch (...) {
        return {GtpMoveKind::error, -1, -1, "GTP 引擎返回了无效坐标"};
    }
    const int x = column - 'A' - (column > 'I'), y = board_size - row;
    if (column == 'I' || x < 0 || y < 0 || x >= board_size || y >= board_size)
        return {GtpMoveKind::error, -1, -1, "GTP 引擎返回了越界坐标"};
    return {GtpMoveKind::place, x, y};
}

void KataGoGtp::stop() noexcept {
    if (stdin_write_) {
        CloseHandle(static_cast<HANDLE>(stdin_write_));
        stdin_write_ = nullptr;
    }
    if (stdout_read_) {
        CloseHandle(static_cast<HANDLE>(stdout_read_));
        stdout_read_ = nullptr;
    }
    if (process_) {
        const auto process = static_cast<HANDLE>(process_);
        if (WaitForSingleObject(process, 100) == WAIT_TIMEOUT)
            TerminateProcess(process, 0);
        CloseHandle(process);
        process_ = nullptr;
    }
}

} // namespace weiqi
