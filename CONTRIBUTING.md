# Contributing

Small, focused pull requests are the easiest to accept. For anything large, open an issue first.

1. Keep `core/` pure Blood: no system calls and no foreign imports. Platform work belongs in a host.
2. Add a test that fails without your change.
3. Run the checks under "Tests" in the [README](README.md), and say which devices you tried.
4. Start each new source file with `// SPDX-License-Identifier: MPL-2.0`.

You keep the copyright to what you write and license it under the MPL-2.0. Only send work that is yours to give, and never
code taken from Unity or another engine whose licence does not allow it.
