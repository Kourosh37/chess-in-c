# Chess

Desktop chess built with C++17 and Qt Quick. Play the computer as White or Black, or pass one device between two local players. The board and move history sit side by side in wide windows and stack in narrow ones. Play with a mouse, touch, or the keyboard. Use Tab to focus the board, arrow keys to navigate, and Enter or Space to select a square.

Choose a board theme, computer difficulty, optional per-turn clock, and independent sound and music volumes in Settings. Touch-move is optional. The game supports castling, en passant, and all four promotion choices. Automatic draws for repetition, the fifty-move rule, and insufficient material are still unimplemented.

## Build and run

Install a C++17 compiler, CMake 3.21 or newer, and **Qt 6.8 or newer** with Qt Quick, Quick Controls, Concurrent, and Multimedia. Qt Test is used for desktop tests. Ninja is optional. When Qt comes from an SDK, use its `qt-cmake` or point CMake at that SDK with `CMAKE_PREFIX_PATH`.

On Debian 13 and Ubuntu 26.04, install the development and runtime modules:

```bash
sudo apt install build-essential cmake ninja-build libgl-dev \
  qt6-base-dev qt6-declarative-dev qt6-multimedia-dev qt6-qpa-plugins \
  qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtqml-workerscript
```

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/chess_app
```

On Windows, run `build\chess_app.exe` from the Qt SDK environment. On macOS, open `build/chess_app.app`. The Makefile delegates to CMake, so `make` and `make test` also work.

### Testing without Qt

```bash
cmake -S . -B build-engine -DCHESS_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-engine
ctest --test-dir build-engine --output-on-failure
./build-engine/chess_engine_bench --perft
```

CTest covers full perft, tactical search, opening-book variety, and settings compatibility. With Qt enabled it also boots the deployed QML entry point and exercises the interface offscreen. UI tests cover tap and pointer input, desktop and phone widths, side selection, captures, promotion, checkmate, timeouts, an abandoned AI turn, and settings across sessions.

## Architecture and mobile builds

- `src/engine/` contains the bitboard engine, legal move generation, Zobrist hashing, evaluation, and search. It has no Qt dependency and is shared with the engine benchmarks.
- `src/core/game_state.cpp` owns the match state, clocks, history, and persisted profile. `src/data/` handles per-user paths, settings migration, backup recovery, and atomic writes.
- `src/qt/` exposes the session to QML, dispatches cancellable AI work through Qt Concurrent, and provides Qt Multimedia audio. `qml/` contains the adaptive interface. Piece images and audio are embedded for SDK and sandboxed builds.

Use the mobile Qt SDK's `qt-cmake` with its corresponding host tools, target modules, and toolchain. Configure a separate build directory per target. Mobile builds use the app sandbox for settings, support touch through Qt Quick, and reuse the desktop game state and engine.

For example, with an Android arm64 Qt kit and its matching Android SDK and NDK:

```bash
/path/to/Qt/6.8.3/android_arm64_v8a/bin/qt-cmake -S . -B build-android -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCHESS_BUILD_ENGINE_BENCH=OFF
cmake --build build-android --target apk
```

For iOS, use the Qt iOS kit and Xcode on macOS:

```bash
/path/to/Qt/6.8.3/ios/bin/qt-cmake -S . -B build-ios -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS -DBUILD_TESTING=OFF -DCHESS_BUILD_ENGINE_BENCH=OFF
cmake --build build-ios --config Release
```

Select a development signing team in Xcode before deploying to a physical device. Mobile packaging and deployment require their respective SDKs.

## Release packages

For a portable Linux bundle, install `patchelf` and run:

```bash
cmake --build build --target chess_linux_release
```

The `.run` and `.tar.gz` files in `build/release` contain the application and Qt runtime. Verify their accompanying SHA-256 files, extract, and launch `chess/run.sh`. The host needs a compatible glibc and desktop graphics stack.

Native Linux packages use the distribution's Qt packages. Build against the target distribution, then use CPack:

```bash
cpack --config build/CPackConfig.cmake -G DEB -B build/release
```

Use `RPM` on Fedora. After installing, open **Chess** from the applications menu or run `chess-in-c`.

On Windows, install Inno Setup 6.3 or newer and build `chess_onefile` in Release. The target stages the Qt DLLs, QML modules and plugins before producing the installer and checksums. Set `CHESS_ISCC_EXE` if Inno Setup is outside PATH.

GitHub Actions runs the desktop tests and checks packaged startup. Pushes to `main` produce commit-specific prereleases. Stable tags such as `v1.4.0` publish versioned releases after all package jobs pass.

## Settings and saved data

| Platform | Settings location |
|---|---|
| Windows | `%LOCALAPPDATA%\Chess\settings.dat` |
| Linux | `$XDG_CONFIG_HOME/chess/settings.dat` or `$HOME/.config/chess/settings.dat` |
| macOS | `$HOME/Library/Application Support/Chess/settings.dat` |
| Android and iOS | App sandbox configuration directory |

Set `CHESS_CONFIG_DIR` to an absolute path for isolated testing. Existing desktop settings, including legacy files beside the executable or in the launch directory, retain their migration path. Settings use atomic replacement with a last-known-good backup. Windows files use user-scoped DPAPI. Other platforms use checksummed obfuscation.

## License

See [LICENSE](LICENSE).
