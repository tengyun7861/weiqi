#include "weiqi/katago_gtp.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <crtdbg.h>

int main(int argc, char *argv[]) {
    _set_error_mode(_OUT_TO_STDERR);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    assert(argc == 2);
    _putenv_s("WEIQI_AI_ENGINE", "katago");
    _putenv_s("WEIQI_GTP_TIMEOUT_MS", "");
    _putenv_s("WEIQI_KATAGO_COMMAND", argv[1]);
    weiqi::KataGoGtp gtp;
    const auto status = gtp.status();
    assert(status == "KataGo GTP 已就绪");
    assert(gtp.new_game(19));
    assert(gtp.play(weiqi::Stone::black, 3, 3, 19));
    const auto move = gtp.genmove(weiqi::Stone::white, 19);
    assert(move && move->first == 3 && move->second == 15);
    for (const auto &[text, kind] :
         {std::pair{"pass", weiqi::GtpMoveKind::pass}, std::pair{"PASS", weiqi::GtpMoveKind::pass},
          std::pair{"resign", weiqi::GtpMoveKind::resign}, std::pair{"RESIGN", weiqi::GtpMoveKind::resign},
          std::pair{"I4", weiqi::GtpMoveKind::error}, std::pair{"D99", weiqi::GtpMoveKind::error},
          std::pair{"D4junk", weiqi::GtpMoveKind::error}, std::pair{"?", weiqi::GtpMoveKind::error}}) {
        _putenv_s("WEIQI_GTP_TEST_MOVE", text);
        weiqi::KataGoGtp fixture;
        assert(fixture.generate_move(weiqi::Stone::white, 9).kind == kind);
    }
    _putenv_s("WEIQI_GTP_TEST_MOVE", "D4");
    _putenv_s("WEIQI_GTP_TEST_DELAY_MS", "2000");
    _putenv_s("WEIQI_KATAGO_TIMEOUT_MS", "100");
    const auto started = std::chrono::steady_clock::now();
    {
        weiqi::KataGoGtp stalled;
        const auto answer = stalled.generate_move(weiqi::Stone::white, 9);
        assert(answer.kind == weiqi::GtpMoveKind::error && answer.error.find("超时") != std::string::npos);
    }
    assert(std::chrono::steady_clock::now() - started < std::chrono::seconds(1));
    _putenv_s("WEIQI_KATAGO_TIMEOUT_MS", "");
    _putenv_s("WEIQI_GTP_TEST_DELAY_MS", "");
    _putenv_s("WEIQI_GTP_TEST_MOVE", "");
    _putenv_s("WEIQI_GTP_TEST_STARTUP_DELAY_MS", "2000");
    _putenv_s("WEIQI_GTP_TIMEOUT_MS", "100");
    {
        weiqi::KataGoGtp stalled;
        const auto started = std::chrono::steady_clock::now();
        const auto [ready, reason] = stalled.probe();
        assert(!ready && reason.find("超时") != std::string::npos);
        assert(std::chrono::steady_clock::now() - started < std::chrono::seconds(1));
    }
    _putenv_s("WEIQI_GTP_TEST_STARTUP_DELAY_MS", "");
    _putenv_s("WEIQI_GTP_TIMEOUT_MS", "");
    _putenv_s("WEIQI_AI_ENGINE", "gnugo");
    _putenv_s("WEIQI_GNUGO_PATH", argv[1]);
    _putenv_s("WEIQI_GTP_TEST_NO_KATA", "1");
    {
        weiqi::KataGoGtp gnugo;
        assert(gnugo.new_game(9));
        assert(gnugo.status() == "GNU Go GTP 已就绪");
        assert(gnugo.play(weiqi::Stone::black, 0, 0, 9));
        assert(gnugo.generate_move(weiqi::Stone::white, 9).kind == weiqi::GtpMoveKind::place);
    }
    _putenv_s("WEIQI_GNUGO_PATH", "");
    {
        weiqi::KataGoGtp missing;
        assert(!missing.available());
    }
    _putenv_s("WEIQI_GNUGO_PATH", argv[1]);
    for (const auto level : {"0", "11", "abc", "2junk"}) {
        _putenv_s("WEIQI_GNUGO_LEVEL", level);
        weiqi::KataGoGtp invalid;
        assert(!invalid.available());
    }
    _putenv_s("WEIQI_GNUGO_LEVEL", "");
    _putenv_s("WEIQI_GNUGO_PATH", "");
    _putenv_s("WEIQI_AI_ENGINE", "unsupported");
    {
        weiqi::KataGoGtp invalid;
        assert(!invalid.available());
    }
    _putenv_s("WEIQI_AI_ENGINE", "");
    _putenv_s("WEIQI_GTP_TEST_NO_KATA", "");
}
