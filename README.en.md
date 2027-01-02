<div align="center">
  <img src="assets/paniterm.svg" width="88" height="88" alt="Paniterm logo">
  <h1>Paniterm</h1>
</div>

[![CI](https://github.com/Paniterm/Paniterm/actions/workflows/ci.yml/badge.svg)](https://github.com/Paniterm/Paniterm/actions/workflows/ci.yml)
[![License: Apache-2.0](https://img.shields.io/badge/License-Apache--2.0-blue.svg)](LICENSE)

[中文](README.md) · [Repository](https://github.com/Paniterm/Paniterm) · [Downloads & Linux Repos](https://paniterm.github.io/Paniterm/) · [Releases](https://github.com/Paniterm/Paniterm/releases)

A sleek, modern, cross-platform SSH & terminal client rooted in simplicity — built with **C++23 Modules**, `mcpp`, `HuxerUI`, `huxerui.terminal`, and `libssh2` (formerly *Panicle*).

Choose Huxer UI (default) or the Windows 11–inspired Fluent UI under **Settings → General → UI Style**. Changes take effect immediately and keep open sessions connected. Light, dark and system color modes work independently.

Fluent UI places hosts, recent connections, system SSH, keys and settings in the navigation pane. Press `Ctrl+F` to search hosts. Drag the right edge of the pane to resize it or double-click to reset its width.

SSH sessions show SFTP files on the left, the terminal in the center and system metrics on the right. Drag the dividers to resize either sidebar. Toggle them with the folder and pulse buttons or press `Ctrl+Shift+E` for the file tree. Narrow windows use drawers.

Click a folder or its chevron to expand or collapse it in place. Filtering keeps the ancestors of matching entries visible. The path field shows the tree root. Enter a path to change it or click ↑ to go up one level. Right-click a folder to create a subdirectory or upload files there. Standalone SFTP tabs retain the detailed table.

While the overview is visible, Paniterm uses the existing SSH connection to read Linux `/proc` and `df` data about every three seconds. It shows CPU, memory, root filesystem usage and network rates excluding loopback. The remote host needs `awk` and must allow SSH command execution. Sampling stops when you hide the panel or leave the overview.

## Name Origin

**Paniterm** blends **Panicle** and **Terminal**:

- **Pani-** ← **Panicle** (`/ˈpænɪkəl/`, from Latin *panicula*): A botanical branched flower cluster — notably a rice panicle — preserving the green-stem golden-ear icon. Its branching axis mirrors a lightweight core managing many remote sessions, while a mature drooping panicle reflects calm, unobtrusive craftsmanship.
- **-term** ← **Terminal**: Continues the classic open-source terminal naming tradition (`xterm`, `iTerm`, `WezTerm`), signaling SSH and shell workflows at a glance.

## Quick Install (Linux APT / RPM Repo)

```bash
curl -fsSL https://paniterm.github.io/Paniterm/setup-repo.sh | sudo bash
```

> Verifies and imports the Paniterm GPG signing key, configures APT (Debian/Ubuntu) or RPM (Fedora/RHEL/openSUSE), and installs `paniterm`. Pass `--repo-only` to configure only or `--uninstall` to remove the repo; portable Windows/macOS/Linux archives are linked on the [downloads page](https://paniterm.github.io/Paniterm/).

**Direct installation** of a newly built `.deb` or `.rpm` also sets up the official stable repository and bundled public key for system updates. Existing Paniterm repository settings are preserved. RPM package managers may ask you to confirm the key on first use. AppImage and portable archives leave system repositories unchanged.

Removing the app leaves the repository in place. To remove its configuration and key file, run `curl -fsSL https://paniterm.github.io/Paniterm/setup-repo.sh | sudo bash -s -- --uninstall`.

## Stack

- Build & dependencies (CI uses 2026.12.13.2): [mcpp](https://github.com/mcpp-community/mcpp) (modular C++23 build graph)
- The UI uses the built-in Huxer Design theme from `huxerui.huxerui` (`0.10.0`). It can follow the system theme or stay in light or dark mode. A [segmented button patch](patches/huxerui-segment-motion.patch) lets the indicator move from its current position toward the latest selection when you switch quickly.
- A [text cursor patch](patches/huxerui-text-cursor.patch) shows the I-beam pointer when hovering over editable text fields.
- Linux builds include a [GTK compatibility patch](patches/huxerui-gtk-transform.patch) for SVG icons and scrolling content with the Cairo renderer. On composited desktops, the [window corner patch](patches/huxerui-gtk-corners.patch) rounds the main window and removes the rectangular shadow left by Breeze.
- The terminal and device I/O use `huxerui.terminal` (`0.1.1`) and `huxerui.deviceio` (`0.1.0`). [mcpp.lock](mcpp.lock) pins both Git commits.
- SSH protocol stack: `compat.libssh2` (`1.11.1`, in-graph source build with `compat.mbedtls`) + `chriskohlhoff.asio`

## Build & Test

```bash
# Build application
mcpp build

# Launch local application
mcpp run

# Run unit tests
mcpp test
```

Use [`./run.sh`](run.sh) on Linux or macOS and [`.\run.ps1`](run.ps1) in Windows PowerShell to launch the latest local build without compiling. The scripts select the most recently modified executable for the host platform, excluding tests and packaged copies. Pass `--version` to check the version or `--allow-multiple` to open another instance.

`mcpp test` enables `huxerui.testing` to check navigation animations and SFTP folder interactions in a headless window. The tests use an in-memory directory tree and require no SSH server.

### Windows x64 packages

On Windows x64, run `python .github/scripts/package_desktop.py windows-x86_64 --profile release-size` to build the portable ZIP and the [Paniterm setup EXE](platform/windows/package/) in `dist/`. Setup follows the system theme, supports English and Chinese, and lets you choose the installation folder and an optional desktop shortcut. Run the same version again to repair or uninstall Paniterm.

## Conventions & Structure

- Engineering & AI guidelines live in [AGENTS.md](AGENTS.md) (`CLAUDE.md` points to the same source of truth).
- Task-scoped skills live under `project-skills/`, and architectural memory (including the Paniterm naming ADR) lives under `project-memory/`.
- CI and tag-based release workflows live under `.github/workflows/`, with bilingual release notes in `docs/releases/`.

## License

Paniterm's original source code is licensed under the [Apache License 2.0](LICENSE). Third-party attributions and license texts are preserved in [NOTICE](NOTICE) and [licenses/](licenses/).
