# Native build workflow

The only application output remains `build/Release/moonsprite-native.exe`; start it with `start-native.bat`.

- Daily application build: `pwsh -File scripts/build.ps1`
- Build and start: `pwsh -File scripts/build.ps1 -Run`
- Full build and registered tests: `pwsh -File scripts/build.ps1 -Test`
- Specific targets: `pwsh -File scripts/build.ps1 -Targets moon-core-tests`
- Core-only build/test: `pwsh -File scripts/build.ps1 -CoreOnly -Test`

The default builds the main application and its dependencies, rather than every test executable. `-Test` explicitly retains the previous full validation workflow. A build-directory file lock fails immediately when another invocation owns it. Direct MSBuild invocations bypass this script lock and must not run concurrently.

On MSVC the native application uses a precompiled `editor.h` only for translation units that already include it. Standalone widgets/adapters keep their own include context. `/MP2` compiles up to two translation units concurrently; project scheduling remains serial to avoid multiplying memory use on16GB machines. `-Jobs 1` through `-Jobs 4` explicitly override that limit. Release `/O2` and the original executable path are retained. Changing shared editor headers still invalidates the PCH and its consumers; changing one `.cpp` reuses the PCH. The first build after enabling PCH must rebuild those consumers once.

`build/last-build-timing.json` records configuration, build and total duration for successful script runs. CMake may take several seconds even on a no-change build; it writes generated files only when their contents change. Test execution is opt-in, never inferred from a successful compile.

On 2026-12-01 the script also reuses a matching existing CMake configuration.
The generated ZERO_CHECK project still regenerates changed CMake inputs during
the build. A fresh build directory or a changed app/compiler-job setting runs
the explicit configure step. This removes repeated unconditional configure work;
it does not skip source compilation, regeneration, or validation dependencies.

The linked libvpx archive contains LTCG objects, so the linker still performs its required optimization. This change does not disable codec optimizations or rebuild/delete dependency caches merely to remove that linker phase.

## Measured validation (2026-11-30)

On the current16-thread/16GB host, Release optimization retained:

- First application rebuild with new PCH, dependencies already built:612.1s (includes one-time PCH creation).
- Warm default script, no source modifications:56.7s total, including8.8s CMake configuration and47.9s build/dependency checks. No C++ recompilation.
- Force only `editor_tools.cpp` stale without changing contents, reuse PCH and already-built dependencies:61.5s including Release link and packaging.
- Runtime `MOONSPRITE_COMPACT_TOOL_CHECK=1 --tool-parameter-drafts-only`:exit0.
- A second script invocation while its file lock is held exits1 immediately.

These timings are different workloads, not an apples-to-apples speedup ratio. Shared-header edits still rebuild all consuming objects. Full test suite was not run; architecture/header checks and the targeted actual-window smoke were run. The source-only timestamp used for the incremental measurement does not change file contents.
