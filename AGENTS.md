# AGENTS.md
Guidance for coding agents working in `C:\Javier\Prog\Repo\RelaSDL`.

## Project Snapshot
- Language: C++.
- C++ standard: C++17 (`CMAKE_CXX_STANDARD 17`, `CMAKE_CXX_EXTENSIONS OFF`).
- Build system: CMake.
- Main app target: `RelaSDL`.
- Main source files: `RelaSDL.cpp`, `PracticalSocket.cpp`, `PracticalSocket.h`, `RelaUtiles.h`.
- Third-party dependency in tree: `third_party/yaml-cpp`.
- Platform orientation: Windows-first (`WIN32`, `ws2_32`, SDL DLL post-build copies).

## Policy Files and Instruction Precedence
As of this snapshot:
- `.cursorrules`: not present.
- `.cursor/rules/`: not present.
- `.github/copilot-instructions.md`: not present.

If any of these files appear later, apply them with higher precedence than this document.

## Build Commands
Run commands from repository root.

### Configure (MinGW, Debug)
```bash
cmake -S . -B build-mingw-debug -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
```

### Build all configured targets
```bash
cmake --build "build-mingw-debug"
```

### Build only the app target
```bash
cmake --build "build-mingw-debug" --target RelaSDL
```

### Run the app binary
```bash
"build-mingw-debug/RelaSDL.exe"
```

### Clean build outputs for current build dir
```bash
cmake --build "build-mingw-debug" --target clean
```

### Visual Studio alternative (Windows)
```bash
cmake -S . -B build-vs -G "Visual Studio 17 2022" -A x64
cmake --build "build-vs" --config Debug
```

## Test Commands
Root project currently has no first-party tests for `RelaSDL`.

### Generic ctest entrypoint
```bash
ctest --test-dir "build-mingw-debug" --output-on-failure
```

### Enable yaml-cpp tests (off by default)
```bash
cmake -S . -B build-tests -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug -DYAML_CPP_BUILD_TESTS=ON
cmake --build "build-tests" --target yaml-cpp-tests
```

### Run full yaml-cpp test suite via ctest
```bash
ctest --test-dir "build-tests" --output-on-failure -R "yaml-cpp::test"
```

### Run a single test (preferred: GoogleTest filter)
```bash
"build-tests/third_party/yaml-cpp/test/yaml-cpp-tests.exe" --gtest_filter="SuiteName.TestName"
```

### List available GoogleTest test names first
```bash
"build-tests/third_party/yaml-cpp/test/yaml-cpp-tests.exe" --gtest_list_tests
```

## Lint and Static Analysis
- No root lint target exists in `CMakeLists.txt`.
- No root `.clang-format` file is present.
- No repository-wide `clang-tidy` config is present.
- Quality gate for agent edits: successful compile of touched targets.
- Do not introduce broad formatting/lint sweeps unless explicitly requested.

## Code Style Guidelines
Match local style in edited files; avoid style-only churn.

### File Scope and Structure
- Keep changes close to related logic.
- Prefer focused diffs over wide reorganizations.
- Do not move large blocks unless the task requires it.

### Includes and Imports
- Add only the minimal required include.
- Preserve include style already used by the file (`"..."` vs `<...>` patterns).
- Keep third-party includes explicit (`<yaml-cpp/yaml.h>`, SDL headers).

### Formatting and Layout
- Preserve indentation style per file:
  - `RelaSDL.cpp`: tabs are common in legacy regions.
  - `PracticalSocket.cpp` and `PracticalSocket.h`: spaces are common.
- Keep brace style consistent with nearby code.
- Keep line-wrapping and blank-line rhythm consistent with local context.
- Avoid reformatting untouched code.

### Types and Data Handling
- Use `const` for read-only values/parameters where consistent with local code.
- Keep explicit types at boundaries (file parsing, network, SDL integration).
- Respect existing constants and limits (`kWindowCount`, `kVelocityLimit`, etc.).
- Validate YAML nodes before conversion (`IsDefined`, `IsSequence`, `IsMap`).

### Naming Conventions
- Follow naming patterns already present in the file you edit.
- Current codebase uses mixed conventions; preserve local style:
  - Constants: `kCamelCase`.
  - Globals/state: mixed (`Times`, `Velocidades`, `Pause`, `eventos`).
  - Functions: mixed (`DrawScene`, `LoadEventosFromYaml`, `handle_key_event_`).
- Do not perform broad rename refactors unless explicitly requested.

### Error Handling and Logging
- Guard parsing and external-resource boundaries with checks/try-catch.
- Keep runtime behavior tolerant: skip invalid entries and continue when safe.
- Use existing logging patterns (`SDL_Log` in SDL app code).

### State Management
- `RelaSDL.cpp` relies on global mutable state; avoid expanding it unnecessarily.
- If new state is required, wire it into reset/restart pathways.
- Preserve idempotent one-shot event behavior (`triggered`, `triggeredMask`).

### Comments
- Add comments only when intent is not obvious from code.
- Keep comments short, behavior-oriented, and up to date.

### Config and Assets
- `config.yaml`, `SDL3.dll`, `SDL3_ttf.dll`, and font assets are copied post-build.
- Keep YAML schema changes backward compatible unless user requests otherwise.

## Boundaries for Agent Changes
- Do not edit `third_party/` unless the user explicitly asks.
- Do not revert unrelated local workspace changes.
- Avoid destructive git operations.
- Build after meaningful C++ edits.
- If tests are unavailable, state that clearly and list exact commands attempted.

## Quick Verification Checklist
- Confirm requested scope and target files.
- Implement minimal, task-focused edits.
- Build relevant target(s) with `cmake --build`.
- Run `ctest` where tests exist for the active build directory.
- For single-test execution, prefer `--gtest_filter` on `yaml-cpp-tests.exe`.
- Report what was verified and what remains unverified.
