# Vendored eCat3

Upstream: https://github.com/Ptr314/ecat3 (GPL-3.0), branch `dev`, commit `f3a0b1438600fe294d33fb001070163074b415c6` (2026-12-09, 4.5.1 before its release),
with the `src/libs/dsk_tools` submodule (https://github.com/Ptr314/dsk_tools) at `5b580644f8eb1c553cd4d28c892012ae04d3dc55`.

Copied: `src/` (without `pics/`, `translations/`, `wasm/`, which only the Qt and browser builds use),
`deploy/`, `tests/` (without `results/`), `LICENSE`, `VERSION`, `README.md`, `CLAUDE.md`.

Every frank-ecat change to these files is guarded by `ECAT_EMBEDDED` and listed in
[PATCHES.md](PATCHES.md), so an upstream update is a copy plus re-applying that list.

Vendored but not in the firmware (`cmake/ecat_core.cmake`): the AZBK controller of the БК0011М
(32 MB of memory of its own), launching a program by its platform's name, the desktop's cache.

Host check: the stock console build of this tree runs the upstream test suite
(`tests/run_tests.py`): see the top-level README.
