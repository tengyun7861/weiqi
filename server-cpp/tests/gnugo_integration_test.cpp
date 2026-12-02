#include "weiqi/ai_worker.hpp"
#include "weiqi/auth.hpp"
#include "weiqi/replay.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <crtdbg.h>

int wmain(int argc, wchar_t *argv[]) {
    _set_error_mode(_OUT_TO_STDERR);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    assert(argc == 2);
    _putenv_s("WEIQI_AI_ENGINE", "gnugo");
    _wputenv_s(L"WEIQI_GNUGO_PATH", argv[1]);
    _putenv_s("WEIQI_GNUGO_LEVEL", "1");
    _putenv_s("WEIQI_GTP_TIMEOUT_MS", "10000");
    weiqi::Database database(":memory:");
    database.migrate();
    weiqi::AuthService auth(database);
    auth.register_user("GNU Go integration", "isolated-integration-password");
    const auto user = auth.authenticate(auth.login("GNU Go integration", "isolated-integration-password"));
    assert(user);
    weiqi::GameService games(database);
    std::atomic<int> errors{};
    games.set_event_listener([&](const weiqi::RealtimeEvent &event) {
        if (event.type == "ai.error") {
            ++errors;
            std::cerr << event.message << '\n';
        }
    });
    weiqi::KataGoGtp engine;
    assert(engine.ready() && engine.name() == "GNU Go");
    weiqi::AiWorker worker(games, engine);
    auto await_reply = [&](const std::string &room) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (games.ai_turn(room) && errors == 0 && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        assert(errors == 0 && !games.ai_turn(room));
    };
    for (const int size : {9, 13, 19}) {
        const auto room = games.create_ai_room(user->id, size);
        const auto started = std::chrono::steady_clock::now();
        (void)games.move(user->id, room, 0, 0);
        worker.schedule(room);
        await_reply(room);
        const auto state = games.room_state(room);
        assert(state.move_count == 2 || state.finished);
        assert(state.white_name != "KataGo");
        std::cout << "PASS " << size << "x" << size << " real AI reply "
                  << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                           started)
                         .count()
                  << "ms\n";
        if (!state.finished) {
            (void)games.pass(user->id, room);
            worker.schedule(room);
            await_reply(room);
            assert(games.room_state(room).move_count >= 4 || games.room_state(room).finished);
            if (!games.room_state(room).finished)
                (void)games.resign(user->id, room);
        }
        assert(games.room_state(room).finished);
    }
    // A second real engine supplies black moves to exercise a complete 9x9 game.
    weiqi::KataGoGtp black_engine;
    assert(black_engine.new_game(9));
    const auto room = games.create_ai_room(user->id, 9, 1800, 30);
    for (int turn = 0; turn < 200 && !games.room_state(room).finished; ++turn) {
        const auto move = black_engine.generate_move(weiqi::Stone::black, 9);
        assert(move.kind != weiqi::GtpMoveKind::error);
        if (move.kind == weiqi::GtpMoveKind::resign) {
            (void)games.resign(user->id, room);
            break;
        }
        if (move.kind == weiqi::GtpMoveKind::pass)
            (void)games.pass(user->id, room);
        else
            (void)games.move(user->id, room, move.x, move.y);
        if (games.room_state(room).finished)
            break;
        worker.schedule(room);
        await_reply(room);
        if (!games.room_state(room).finished) {
            const auto moves = games.moves_for_room(room);
            const auto &white = moves.back();
            assert(white.color == weiqi::Stone::white);
            assert(black_engine.play(white.color, white.x, white.y, 9));
        }
    }
    assert(games.room_state(room).finished);
    const auto records = games.game_records(user->id);
    assert(records.size() == 4);
    const auto replay = weiqi::build_replay(games.game_sgf(user->id, records.front().id));
    const auto final_state = games.room_state(room);
    assert(replay.moves.size() == static_cast<size_t>(final_state.move_count));
    assert(replay.frames.size() == replay.moves.size() + 1);
    assert(replay.frames.back().stones == final_state.stones);
    std::cout << "PASS completed 9x9 game, result " << games.room_state(room).result << ", moves "
              << games.room_state(room).move_count << ", SGF and replay\n";
}
