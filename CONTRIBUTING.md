# Contributing

Bug reports, kernel segments, editors and games built with the SDK are
welcome.

## Building

```
git clone --recursive https://github.com/cruzjomx/vcs-studio
cd vcs-studio
make && make test
```

The requirements are in the [README](README.md#install). `a26 doctor` lists
what is missing.

## Rules of the code base

- English everywhere: code, comments, documentation, commit messages.
- Every source file starts with a short description, `(c) 2026 JCV Games`
  (or your own copyright for new files you write) and
  `SPDX-License-Identifier: GPL-3.0-or-later`.
- Kernel code states the cycle on which each timed write ends. A change to
  the kernel must keep every project at 262 lines (NTSC) and 312 (PAL) in
  `a26 check` and in Stella; `tests/run.sh` covers the option combinations.
- The ARM runtime runs on an ARM7TDMI: no hardware divide, and 32-bit
  accesses must be word-aligned (the emulator stops on misaligned ones,
  as Stella does).
- Keep `make test` passing and add a test for what you add.
- C99, 4-space indentation, no new dependencies without a reason in
  `docs/decisions.md`.

## Commits and pull requests

One topic per pull request, with a line in `CHANGELOG.md` under an
"Unreleased" heading. The template lists the checks.

---
(c) 2026 JCV Games
