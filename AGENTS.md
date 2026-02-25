# AGENTS.md
Guidance for coding agents working in `C:\Javier\Prog\Repo\RelaSDL`.

## Project Snapshot
- Language/build system: C++ with CMake.
- C++ standard: C++17 (`CMAKE_CXX_STANDARD 17`, extensions OFF).
- Primary app target: `RelaSDL` executable.
- Main app files: `RelaSDL.cpp`, `PracticalSocket.cpp`, `PracticalSocket.h`, `RelaUtiles.h`.
- Vendored dependency: `third_party/yaml-cpp`.
- Platform orientation: Windows-first (`WIN32`, `ws2_32`, SDL DLL post-build copy).

## Policy Files and Precedence
Checked in this repository at time of writing:
- `.cursorrules`: not present.
- `.cursor/rules/`: not present.
- `.github/copilot-instructions.md`: not present.

If any of those files appear later, treat them as higher-priority instructions than this file.

## Agent Working Rules
- Keep edits minimal and task-focused.
- Do not edit `third_party/` unless explicitly requested.
- Do not revert unrelated local changes.
- Avoid destructive git operations.

## Build Commands

### Configure (MinGW, Debug)
```bash
cmake -S . -B build-mingw-debug -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
```

### Build all targets
```bash
cmake --build "build-mingw-debug"
```

### Build only the app
```bash
cmake --build "build-mingw-debug" --target RelaSDL
```

### Clean and rebuild app target
```bash
cmake --build "build-mingw-debug" --target clean
cmake --build "build-mingw-debug" --target RelaSDL
```

### Run app
```bash
"build-mingw-debug/RelaSDL.exe"
```

## Lint / Static Analysis
- No root lint target in top-level `CMakeLists.txt`.
- No repo-wide `.clang-format` or `.clang-tidy` config.
- Baseline gate: touched targets compile successfully.
- Avoid style-only formatting sweeps unless requested.

## Test Commands
There are no first-party tests for `RelaSDL` currently.

### Generic ctest run for app build dir
```bash
ctest --test-dir "build-mingw-debug" --output-on-failure
```

### yaml-cpp test caveat
`YAML_CPP_BUILD_TESTS` is gated by `YAML_CPP_MAIN_PROJECT`; when yaml-cpp is added via `add_subdirectory`, tests are usually disabled.

### Configure standalone yaml-cpp tests (recommended)
```bash
cmake -S third_party/yaml-cpp -B build-yaml-tests -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug -DYAML_CPP_BUILD_TESTS=ON
```

### Build yaml-cpp tests
```bash
cmake --build "build-yaml-tests" --target yaml-cpp-tests
```

### Run all yaml-cpp tests
```bash
ctest --test-dir "build-yaml-tests" --output-on-failure -R "yaml-cpp::test"
```

### Run a single test (ctest regex)
```bash
ctest --test-dir "build-yaml-tests" --output-on-failure -R "NodeTest"
```

### Run a single GoogleTest case (preferred)
```bash
"build-yaml-tests/test/yaml-cpp-tests.exe" --gtest_filter="SuiteName.TestName"
```

### List GoogleTest names
```bash
"build-yaml-tests/test/yaml-cpp-tests.exe" --gtest_list_tests
```

## Code Style Guidelines
Follow surrounding file style; this repo intentionally has mixed conventions.

### Scope and organization
- Prefer localized diffs over broad rewrites.
- Keep behavior changes close to related logic.
- Preserve SDL callback structure (`SDL_AppInit`, `SDL_AppEvent`, `SDL_AppIterate`, `SDL_AppQuit`).

### Includes / imports
- Add only headers needed by your change.
- Preserve local include conventions (`"..."` vs `<...>`).
- Keep include order/style consistent with nearby code.
- Keep platform guards explicit where already used.

### Formatting
- Keep per-file style:
  - `RelaSDL.cpp` uses mixed legacy tabs/spaces.
  - `PracticalSocket.cpp`/`.h` are mostly space-indented.
- Match nearby brace style and wrapping.
- Do not reformat untouched code.

### Types and constants
- Prefer `const` for read-only values where consistent.
- Keep explicit types at SDL, socket, and YAML boundaries.
- Reuse existing constants (`kMaxWindowCount`, `kVelocityLimit`, `kBaseTimeStep`).
- Keep index/bounds logic consistent with existing arrays/vectors.

### Naming
- Follow naming style already present in each file.
- Existing patterns are mixed by design:
  - Constants: `kCamelCase` (example: `kTwoPi`).
  - Globals: mixed (`Times`, `Velocidades`, `Pause`, `eventos`).
  - Helpers: mixed (`LoadEventosFromYaml`, `handle_key_event_`).

### Control flow
- Prefer guard clauses / early returns for invalid states.
- Keep `.cpp`-local helpers `static` when appropriate.
- Preserve loop and indexing style in touched functions.

### Error handling
- Validate YAML node shape before conversion (`IsDefined`, `IsMap`, `IsSequence`).
- Keep fail-soft behavior where established (skip invalid entries and continue).
- Use bounds checks around labels, window indexes, and IDs.
- Keep reporting style consistent:
  - App/UI path uses `SDL_Log` or guarded returns.
  - Socket layer throws `SocketException`.

### Resource and lifecycle
- Preserve SDL/TTF lifecycle order (`SDL_Init` -> `TTF_Init`, then `TTF_Quit` -> `SDL_Quit`).
- Free/close resources on all paths (fonts, textures, surfaces, sockets).
- If adding mutable state, wire it into reset flow (`ResetState`, event reset).
- Preserve one-shot event semantics (`triggered`, `triggeredMask`).

### Config and assets
- Keep `config.yaml` fallback loading behavior intact unless scope changes it.
- Keep YAML schema changes backward compatible unless explicitly requested.
- Preserve runtime asset copy assumptions (`SDL3.dll`, `SDL3_ttf.dll`, font).

## Verification Checklist for Agent Edits
- Confirm requested scope and target files before editing.
- Build touched targets after meaningful C++ changes.
- Run relevant tests when available; if none, state that clearly.
- For single tests, prefer `--gtest_filter` for deterministic reruns.
- Report exact commands run and what remains unverified.
