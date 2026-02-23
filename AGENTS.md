# AGENTS.md
Guidance for coding agents working in `C:\Javier\Prog\Repo\RelaSDL`.

## Project Snapshot
- Language: C++ (CMake project).
- C++ standard: C++17 (`CMAKE_CXX_STANDARD 17`, extensions disabled).
- Main target: `RelaSDL` executable.
- Core files: `RelaSDL.cpp`, `PracticalSocket.cpp`, `PracticalSocket.h`, `RelaUtiles.h`.
- In-repo dependency: `third_party/yaml-cpp`.
- Platform orientation: Windows-first (`WIN32`, `ws2_32`, SDL DLL copy step).

## Policy Files and Precedence
Checked in this repository:
- `.cursorrules`: not present.
- `.cursor/rules/`: not present.
- `.github/copilot-instructions.md`: not present.

If any of these files appear later, treat them as higher-priority instructions than this file.

## Working Rules for Agents
- Run commands from repository root unless a task explicitly needs another directory.
- Keep changes minimal and task-focused; avoid broad refactors unless requested.
- Do not edit `third_party/` unless explicitly requested.
- Do not revert unrelated local changes.
- Avoid destructive git operations (`reset --hard`, forced checkouts, etc.).

## Build Commands

### Configure (MinGW, Debug)
```bash
cmake -S . -B build-mingw-debug -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
```

### Build everything in current MinGW build dir
```bash
cmake --build "build-mingw-debug"
```

### Build only the app target
```bash
cmake --build "build-mingw-debug" --target RelaSDL
```

### Run the app
```bash
"build-mingw-debug/RelaSDL.exe"
```

### Clean MinGW build outputs
```bash
cmake --build "build-mingw-debug" --target clean
```

### Configure + build with Visual Studio (alternative)
```bash
cmake -S . -B build-vs -G "Visual Studio 17 2022" -A x64
cmake --build "build-vs" --config Debug
```

## Lint / Static Analysis
- No root lint target is defined in `CMakeLists.txt`.
- No repository-wide `.clang-format` is present.
- No repository-wide `.clang-tidy` config is present.
- Treat successful compile of touched targets as the baseline quality gate.
- Do not run style-only formatting sweeps unless the user asks.

## Test Commands
There are no first-party tests for the `RelaSDL` app target today.

### Generic ctest entrypoint (for whichever build dir is active)
```bash
ctest --test-dir "build-mingw-debug" --output-on-failure
```

### Enable yaml-cpp tests (off by default in this repo)
```bash
cmake -S . -B build-tests -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug -DYAML_CPP_BUILD_TESTS=ON
cmake --build "build-tests" --target yaml-cpp-tests
```

### Run full yaml-cpp test suite via ctest
```bash
ctest --test-dir "build-tests" --output-on-failure -R "yaml-cpp::test"
```

### Run a single test by name (preferred)
```bash
"build-tests/third_party/yaml-cpp/test/yaml-cpp-tests.exe" --gtest_filter="SuiteName.TestName"
```

### Discover available GoogleTest names before filtering
```bash
"build-tests/third_party/yaml-cpp/test/yaml-cpp-tests.exe" --gtest_list_tests
```

## Code Style Guidelines
Match surrounding style in each file; this codebase is intentionally mixed-style.

### Scope and organization
- Prefer small, localized diffs over file-wide rewrites.
- Keep behavior changes close to related logic.
- Avoid moving large blocks unless required for correctness.

### Includes / imports
- Add only headers needed by your change.
- Keep include ordering and style consistent with the edited file.
- Preserve local include conventions (`"..."` and `<...>` usage).
- Keep third-party includes explicit (SDL, yaml-cpp).

### Formatting and whitespace
- Preserve existing indentation style per file:
  - `RelaSDL.cpp`: tabs are common in legacy sections.
  - `PracticalSocket.cpp` / `PracticalSocket.h`: spaces are common.
- Keep brace style and wrapping aligned with nearby code.
- Do not reformat untouched code.

### Types and constants
- Prefer `const` for read-only locals/parameters when consistent nearby.
- Keep explicit types at system boundaries (YAML parsing, sockets, SDL APIs).
- Reuse existing constants instead of magic numbers when possible.
- Respect existing limits and invariants (`kWindowCount`, `kVelocityLimit`, etc.).

### Naming
- Follow naming that already exists in the file instead of forcing one scheme.
- Existing patterns include:
  - Constants: `kCamelCase`.
  - Global mutable state: mixed (`Times`, `Velocidades`, `Pause`, `eventos`).
  - Functions: mixed (`DrawScene`, `LoadEventosFromYaml`, `handle_key_event_`).
- Avoid broad rename passes unless explicitly requested.

### Error handling and resilience
- Validate YAML node shape before conversion (`IsDefined`, `IsSequence`, `IsMap`).
- Use checks/guards at external boundaries (file IO, sockets, SDL resources).
- Prefer fail-soft behavior where current code already does so (skip invalid event entries and continue).
- Keep logging consistent with current patterns (`SDL_Log` in app code).

### State and lifecycle
- `RelaSDL.cpp` uses global mutable state; avoid introducing extra globals unless necessary.
- If you add state, wire it into restart/reset paths when applicable.
- Preserve one-shot event semantics (`triggered`, `triggeredMask`).

### Comments and docs
- Add comments only for non-obvious intent.
- Keep comments short and behavior-focused.
- Update/remove stale comments when touching nearby logic.

### Config/assets behavior
- `config.yaml`, `SDL3.dll`, `SDL3_ttf.dll`, and the font are copied post-build.
- Keep YAML schema changes backward compatible unless explicitly asked otherwise.

## Verification Checklist for Agent Edits
- Confirm requested scope and target files before editing.
- Build the touched target(s) after meaningful C++ changes.
- Run relevant tests when available; if none, say so explicitly.
- When running one test, prefer `--gtest_filter` for deterministic selection.
- Report exact commands run and what remains unverified.
