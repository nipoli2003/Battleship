include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(unit_tests
    test_app.cpp          # AppController
    test_battleshipai.cpp # BattleshipAI
    test_board.cpp        # Board
    test_engine.cpp       # BattleshipEngine
    test_protocol.cpp     # Protocol
    test_sessions.cpp     # GameSession & LocalMatch
)

add_executable(integration_tests
    test_game.cpp
    test_server.cpp
)

target_link_libraries(unit_tests PRIVATE
    battleship_app
    battleship_server_lib
    GTest::gtest_main
)

target_link_libraries(integration_tests PRIVATE
    battleship_app
    battleship_server_lib
    GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(unit_tests)
gtest_discover_tests(integration_tests)

if(ENABLE_COVERAGE)
    add_custom_target(coverage
        DEPENDS unit_tests integration_tests
        COMMENT "Building coverage-instrumented test binaries"
    )
endif()
