#pragma once

#include "weiqi/go_board.hpp"

#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace weiqi {
enum class GtpMoveKind { place, pass, resign, error };
struct GtpMove {
    GtpMoveKind kind{GtpMoveKind::error};
    int x{-1};
    int y{-1};
    std::string error;
};

// Owns the selected local GTP subprocess (KataGo or GNU Go), server-side:
// clients submit an intent and never receive an engine command line or model path.
class KataGoGtp final {
  public:
    KataGoGtp();
    ~KataGoGtp();
    KataGoGtp(const KataGoGtp &) = delete;
    KataGoGtp &operator=(const KataGoGtp &) = delete;

    [[nodiscard]] bool available() const noexcept;
    [[nodiscard]] std::string status();
    [[nodiscard]] bool ready();
    [[nodiscard]] std::pair<bool, std::string> probe();
    [[nodiscard]] const std::string &name() const noexcept {
        return name_;
    }
    bool new_game(int board_size);
    bool play(Stone color, int x, int y, int board_size);
    [[nodiscard]] std::optional<std::pair<int, int>> genmove(Stone color, int board_size);
    [[nodiscard]] GtpMove generate_move(Stone color, int board_size);
    void stop() noexcept;

  private:
    bool start_locked();
    [[nodiscard]] std::optional<std::string> command_locked(const std::string &command);
    [[nodiscard]] static std::string vertex(int x, int y, int board_size);
    std::wstring command_line_;
    std::string name_{"KataGo"};
    bool gnugo_{};
    std::string reason_;
    mutable std::mutex mutex_;
    void *process_{};
    void *stdin_write_{};
    void *stdout_read_{};
};

} // namespace weiqi
