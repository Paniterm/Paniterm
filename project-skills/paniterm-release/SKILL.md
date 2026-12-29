---
name: paniterm-release
description: 准备 Paniterm 版本发布、更新版本号、编写双语发版说明，或修改 .github/workflows/ci.yml 与 release.yml 时使用。
---

# 发版与 CI/Release 流程

本技能约束发版准备与流水线维护；**提交、打 Tag、推送与发布必须获得用户明确授权**，读取本技能不代表发布授权。

## 版本与发版说明同步

1. 检查 `git status` 确保工作区干净；确认目标版本遵循语义化版本 `X.Y.Z`（或 `X.Y.Z-prerelease`）。
2. 在同一提交中同步更新：
   - [mcpp.toml](../../mcpp.toml) 的 `[package] version`
   - `docs/releases/vX.Y.Z.md`（必须包含 `## 中文` 与 `## English` 双语分节，如实记录变更与已知边界）
   - 若打包或安装方式有变化，同步更新 `README.md` 与 `README.en.md`。
3. 本地执行构建与测试门禁：`mcpp build && mcpp test`。

## CI 与 Tag 发布流水线

- [桌面构建](../../.github/workflows/desktop.yml) 固定 mcpp 2026.12.13.2。升级依赖时先核对传递依赖的最低 mcpp 版本和 Windows WiX 下载源，保留归档哈希校验。

- Linux 原生包由 [package_linux.py](../../.github/scripts/package_linux.py) 用 GnuPG 校验并打入 [公钥](../../website/paniterm.asc)。校验新包时核对密钥和 [安装脚本](../../platform/linux/package/postinstall.sh)，保留 Pages 索引旧包的兼容性。改源时同步核对 [一键安装脚本](../../website/setup-repo.sh)。
- Windows x64 运行 `python .github/scripts/package_desktop.py windows-x86_64 --profile release-size`。脚本配置主项目、打包 `.huxerui/installer`、验证安装器载荷后再生成 setup。更新模板时保留 Burn 和 MSI 升级标识，并在 Windows 验证旧版升级、修复与卸载。
- [.github/workflows/ci.yml](../../.github/workflows/ci.yml)：对 `main` 的 push / PR 执行 `actionlint` 校验、Python 打包边界单测，并调用三平台桌面矩阵（`ci` 低优化配置（macOS 仍用 `release-size`）+ mcpp 全局缓存，含 Linux `.deb` / `.rpm` 构建与载荷校验，产物仅供验证）。
- [.github/workflows/release.yml](../../.github/workflows/release.yml)：仅由 `v*` Tag 触发，以 `release-size` 配置且不使用缓存从零构建，校验 Tag 与 `mcpp.toml` 版本一致，收集 7 项桌面产物与 `SHA256SUMS`，先草稿后公开，稳定版自动触发 [pages.yml](../../.github/workflows/pages.yml)。
- [.github/workflows/pages.yml](../../.github/workflows/pages.yml)：校验专用 GPG 密钥与 `website/paniterm.asc` 一致后，生成下载站与签名 APT（`apt/`）和 RPM（`rpm/`）源并部署到 GitHub Pages。
- 禁止覆盖或强推已公开的 Git Tag；不得为重跑生成新的发行签名身份，私钥仅保存在 Actions Secrets（`REPOSITORY_GPG_PRIVATE_KEY` / `REPOSITORY_GPG_PASSPHRASE`）。
