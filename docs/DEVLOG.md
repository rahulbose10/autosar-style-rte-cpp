## SETUP (2026-08-31)

- Installed the toolchain: build-essential, cmake, git, g++, libpugixml-dev, graphviz, clang-format.
- Wrote the top-level CMakeLists.txt. C++17 is enforced, and GoogleTest is pulled in via
  FetchContent, pinned to v1.14.0 so the build stays reproducible.
- Sanity test suite passes, 2/2. One test just confirms the toolchain links at all, the other
  confirms std::variant works, since BUILD 1's PortInterface depends on it.
- Repo skeleton created across the 13 AUTOSAR-layer folders (model, parser, generator, rte, os,
  bsw, swc, and so on).
