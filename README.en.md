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
- The UI uses the built-in Huxer Design theme from `huxerui.huxerui` (`0.9.7`). It can follow the system theme or stay in light or dark mode. A [segmented button patch](patches/huxerui-segment-motion.patch) lets the indicator move from its current position toward the latest selection when you switch quickly.
- A [text cursor patch](patches/huxerui-text-cursor.patch) shows the I-beam pointer when hovering over editable text fields.
- Linux builds include a [GTK compatibility patch](patches/huxerui-gtk-transform.patch) for SVG icons and scrolling content with the Cairo renderer.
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

`mcpp test` enables `huxerui.testing` to check navigation animations and SFTP folder interactions in a headless window. The tests use an in-memory directory tree and require no SSH server.

### Windows x64 packages

On Windows x64, run `python .github/scripts/package_desktop.py windows-x86_64 --profile release-size` to build the portable ZIP and the [Paniterm setup EXE](platform/windows/package/) in `dist/`. Setup follows the system theme, supports English and Chinese, and lets you choose the installation folder and an optional desktop shortcut. Run the same version again to repair or uninstall Paniterm.

## Conventions & Structure

- Engineering & AI guidelines live in [AGENTS.md](AGENTS.md) (`CLAUDE.md` points to the same source of truth).
- Task-scoped skills live under `project-skills/`, and architectural memory (including the Paniterm naming ADR) lives under `project-memory/`.
- CI and tag-based release workflows live under `.github/workflows/`, with bilingual release notes in `docs/releases/`.

## License

Paniterm's original source code is licensed under the [Apache License 2.0](LICENSE). Third-party attributions and license texts are preserved in [NOTICE](NOTICE) and [licenses/](licenses/).
