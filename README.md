# Chess37

Desktop chess built with C++17 and Qt Quick. Play the computer as White or Black, or pass one device between two local players. The board and move history sit side by side in wide windows and stack in narrow ones. Play with a mouse, touch, or the keyboard. Use Tab to focus the board, arrow keys to navigate, and Enter or Space to select a square.

For a match on two devices, open **Local network**. The host chooses the rules, opens a room and shares its short code. The guest can also scan a code from **Show QR**, select a nearby room, or enter the host address. Both devices must be able to reach each other on the local network. If the connection drops, use **Resume LAN** to restore the saved seat and board.

Choose Practice to play the computer with Undo and Redo, or Serious game to play without takebacks. In Practice, Undo returns to the previous player turn and Redo restores the recorded moves. Playing a different move clears the redo history.

Practice reviews your moves locally while play continues. The board and move history show classifications from Book and Brilliant to Miss and Blunder. Chess37 compares the move against the best alternative it finds, using public expected-points cutoffs and its own engine and calibration.

Play offers saved-game continuation, per-turn settings, and increment clocks. Pausing saves the board, clocks, history, and any practice takebacks. Games live in the local Library, where you can replay a game, try an alternate line, and import or export PGN. Imported PGN comments and variations remain in the original file, and the interactive board opens the main line.

Puzzles includes 1,200 offline positions from the [CC0 Lichess puzzle database](https://database.lichess.org/#puzzles), six starter positions, and retries for Miss and Blunder moves from saved practice games. The offline pack covers twelve motifs and four difficulty bands, includes the recorded solution line and a lesson for each motif, and stores solved progress locally. Analysis lets you paste FEN, set up pieces manually, and inspect up to three lines from the local engine.

Choose whether the board rotates after each turn or keeps White at the bottom. You can change that choice during a local match. During a match you can also change the board theme, preview and select one of four piece styles, or adjust the sound. Computer matches let you change difficulty while playing. Only move history scrolls on the match screen. The clock keeps running while Settings are open. Set the turn time and touch-move rules before starting a match.

Choose Beginner, Casual, Challenging, or Expert in Settings. Existing difficulty percentages map to the nearest level. The game supports castling, en passant, and all four promotion choices. Draws can be claimed by repetition or the fifty-move rule. Fivefold repetition, seventy-five moves without a pawn move or capture, stalemate, and recognized insufficient material end the game automatically.

## Build and run

Install a C++17 compiler, CMake 3.21 or newer, **OpenSSL 3** development files, and **Qt 6.8 or newer** with Qt Quick, Quick Controls, Concurrent, Network, and Multimedia. Qt Test is used for desktop tests. Ninja is optional. When Qt comes from an SDK, use its `qt-cmake` or point CMake at that SDK with `CMAKE_PREFIX_PATH`.

On Debian 13 and Ubuntu 26.04, install the development and runtime modules:

```bash
sudo apt install build-essential cmake ninja-build libgl-dev libssl-dev \
  qt6-base-dev qt6-declarative-dev qt6-multimedia-dev qt6-qpa-plugins \
  qml6-module-qtmultimedia qml6-module-qtquick-controls qml6-module-qtquick-dialogs qml6-module-qtquick-layouts qml6-module-qtqml-workerscript
```

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/chess_app
```

CMake downloads the pinned ZXing-C++ sources for offline QR encoding and decoding. If the build machine is offline, provide the extracted sources through `FETCHCONTENT_SOURCE_DIR_ZXING`.

On Windows, run `build\chess_app.exe` from the Qt SDK environment. On macOS, open `build/Chess37.app`. The Makefile delegates to CMake, so `make` and `make test` also work.

### Testing without Qt

```bash
cmake -S . -B build-engine -DCHESS_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-engine
ctest --test-dir build-engine --output-on-failure
./build-engine/chess_engine_bench --perft
```

CTest covers full perft, tactical search, opening-book variety, and settings compatibility. With Qt enabled it also boots the deployed QML entry point and exercises the interface offscreen. UI tests cover tap and pointer input, desktop and phone widths, side selection, captures, promotion, checkmate, timeouts, an abandoned AI turn, and settings across sessions.

## Standalone chess engine

Build `chess37_uci` and `chess_engine_bench` on a desktop host with `-DCHESS_BUILD_APP=OFF`. The [engine progress report](docs/engine-progress.md) has UCI, benchmark, paired-game, Syzygy, and evaluation-development instructions.

## Architecture and mobile builds

- `src/engine/` contains the bitboard engine, legal move generation, Zobrist hashing, evaluation, search, and an embedded king-and-pawn endgame table. It has no Qt dependency and is shared with the engine benchmarks.
- `src/core/game_state.cpp` owns the match state, clocks, history, and persisted profile. `src/data/` handles per-user paths, settings migration, backup recovery, and atomic writes.
- `src/qt/` exposes the session to QML, dispatches cancellable AI work through Qt Concurrent, and provides Qt Multimedia audio. `qml/` contains the adaptive interface. Piece images and audio are embedded for SDK and sandboxed builds.

Use the mobile Qt SDK's `qt-cmake` with its corresponding host tools, target modules, and toolchain. Configure a separate build directory per target. Mobile builds use the app sandbox for settings, support touch through Qt Quick, and reuse the desktop game state and engine.

For Android, install JDK 17, Android SDK Platform 35, Build Tools 35.0.0, NDK 26.1.10909125, the [Android OpenSSL 3 distribution](https://github.com/KDAB/android_openssl), and matching Qt 6.8.3 desktop host tools and Android kits with Qt Multimedia. The release APK includes `arm64-v8a` for phones and `x86_64` for emulators. Its minimum OS is Android 9 (API 28).

```bash
/path/to/Qt/6.8.3/android_arm64_v8a/bin/qt-cmake -S . -B build-android -G Ninja \
  -DQT_HOST_PATH=/path/to/Qt/6.8.3/gcc_64 \
  -DCHESS_ANDROID_OPENSSL_ROOT=/path/to/android_openssl \
  -DANDROID_SDK_ROOT="$ANDROID_HOME" \
  -DANDROID_NDK_ROOT="$ANDROID_HOME/ndk/26.1.10909125" \
  -DQT_ANDROID_ABIS='arm64-v8a;x86_64' \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCHESS_BUILD_ENGINE_BENCH=OFF
cmake --build build-android --target apk
```

Sign the generated release APK with Android's `apksigner`. Run `tools/test_android_apk.sh /path/to/signed.apk` against a running emulator or a connected test device to verify installation, the first rendered frame, and process survival.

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

Use `RPM` on Fedora. After installing, open **Chess37** from the applications menu or run `chess-in-c`.

On Windows, install Inno Setup 6.3 or newer and build `chess_onefile` in Release. The target stages the Qt DLLs, QML modules and plugins before producing the installer and checksums. Set `CHESS_ISCC_EXE` if Inno Setup is outside PATH.

GitHub Actions runs the desktop tests and checks packaged startup. Its Android job signs the APK, verifies both ABIs, installs the same file on an Android 15 emulator, and checks startup. Pushes to `main` produce commit-specific prereleases. Stable tags publish versioned releases with the Android APK and its SHA-256 checksum once all package jobs pass.

Before pushing the first Android release tag, create a release signing key once and keep its private backup outside the repository:

```bash
keytool -genkeypair -storetype PKCS12 -keystore chess-release.p12 \
  -alias chess -keyalg RSA -keysize 3072 -validity 10000 -dname 'CN=Chess'
base64 -w0 chess-release.p12 | gh secret set ANDROID_KEYSTORE_BASE64
gh secret set ANDROID_KEYSTORE_PASSWORD
```

Enter the PKCS#12 password when prompted for `ANDROID_KEYSTORE_PASSWORD`. Reuse the same key for future updates. Branch builds can use a temporary CI key when the secrets are absent. Stable tags require both secrets, and the final GitHub release waits for the signed APK and emulator test.

## Settings and saved data

| Platform | Settings location |
|---|---|
| Windows | `%LOCALAPPDATA%\Chess\settings.dat` |
| Linux | `$XDG_CONFIG_HOME/chess/settings.dat` or `$HOME/.config/chess/settings.dat` |
| macOS | `$HOME/Library/Application Support/Chess/settings.dat` |
| Android and iOS | App sandbox configuration directory |

Set `CHESS_CONFIG_DIR` to an absolute path for isolated testing. Existing desktop settings, including legacy files beside the executable or in the launch directory, retain their migration path. Settings use atomic replacement with a last-known-good backup. Windows files use user-scoped DPAPI. Other platforms use checksummed obfuscation.

## Roadmap

See [TODO.md](TODO.md) for the local-network multiplayer plan and its connection recovery and cross-device acceptance tests.

## License

See [LICENSE](LICENSE).
