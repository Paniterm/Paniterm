"""Distribution boundary regressions; run with Python's unittest, not mcpp."""

import hashlib
import importlib.util
from pathlib import Path
import json
import re
import subprocess
import sys
import tempfile
import tomllib
import unittest
from unittest.mock import patch
import uuid
import xml.etree.ElementTree as ET


SCRIPT = Path(__file__).resolve().parents[1] / ".github/scripts/build_pages.py"
SPEC = importlib.util.spec_from_file_location("build_pages", SCRIPT)
PAGES = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PAGES)
sys.path.insert(0, str(SCRIPT.parent))
import build_repositories as REPOSITORIES
import package_desktop as DESKTOP
import package_linux as LINUX


def release(tag, *, draft=False, prerelease=False, assets=()):
    return {
        "tag_name": tag,
        "draft": draft,
        "prerelease": prerelease,
        "assets": [{"name": name} for name in assets],
    }


class DistributionBoundaries(unittest.TestCase):
    def test_stable_repository_excludes_drafts_and_prereleases_and_sorts_versions(self):
        entries = [
            release("v1.9.0"),
            release("v1.10.0"),
            release("v2.0.0", draft=True),
            release("v3.0.0", prerelease=True),
            release("v4.0.0-rc.1"),
            release("v01.0.0"),
        ]
        self.assertEqual([item["tag_name"] for item in PAGES.stable_releases(entries)], ["v1.10.0", "v1.9.0"])

    def test_duplicate_stable_versions_are_rejected(self):
        with self.assertRaisesRegex(ValueError, "Duplicate stable release"):
            PAGES.stable_releases([release("v1.0.0"), release("v1.0.0")])

    def test_checksums_reject_traversal_duplicates_empty_and_malformed_entries(self):
        digest = "a" * 64
        for text in (
            "",
            f"{digest}  ../package.deb\n",
            f"{digest}  /package.deb\n",
            f"{digest}  package.deb\n{digest}  package.deb\n",
            "broken checksum\n",
        ):
            with self.subTest(text=text), self.assertRaises(ValueError):
                PAGES.parse_checksums(text)
        self.assertEqual(
            PAGES.parse_checksums(f"{digest}  paniterm-1.0.0-linux-amd64.deb\n"),
            {"paniterm-1.0.0-linux-amd64.deb": digest},
        )

    def test_tampered_empty_and_symlinked_packages_cannot_be_published(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            package = root / "package.deb"
            original = b"original released package"
            package.write_bytes(original)
            digest = hashlib.sha256(original).hexdigest()
            package.write_bytes(b"modified release asset")
            with self.assertRaisesRegex(ValueError, "checksum mismatch"):
                PAGES.verify_package(package, digest)
            package.write_bytes(b"")
            with self.assertRaisesRegex(ValueError, "Missing, empty or symlinked"):
                PAGES.verify_package(package, digest)
            package.write_bytes(original)
            link = root / "link.deb"
            link.symlink_to(package)
            with self.assertRaisesRegex(ValueError, "symlinked"):
                PAGES.verify_package(link, digest)

    def test_incomplete_native_release_is_rejected_before_download(self):
        with tempfile.TemporaryDirectory() as temporary:
            entries = [release("v1.0.0", assets=["paniterm-1.0.0-linux-amd64.deb", "SHA256SUMS"])]
            with self.assertRaisesRegex(ValueError, "Incomplete deb/rpm release"):
                PAGES.collect_releases("owner/repository", entries, Path(temporary))

    def test_native_release_without_checksums_is_rejected_before_download(self):
        with tempfile.TemporaryDirectory() as temporary:
            entries = [release("v1.0.0", assets=["paniterm-1.0.0-linux-amd64.deb", "paniterm-1.0.0-linux-x86_64.rpm"])]
            with self.assertRaisesRegex(ValueError, "Missing SHA256SUMS"):
                PAGES.collect_releases("owner/repository", entries, Path(temporary))

    def test_legacy_panicle_releases_are_skipped_by_collect_releases(self):
        with tempfile.TemporaryDirectory() as temporary:
            entries = [release("v0.2.1", assets=["panicle-0.2.1-linux-amd64.deb", "panicle-0.2.1-linux-x86_64.rpm", "SHA256SUMS"])]
            self.assertEqual(PAGES.collect_releases("Paniterm/Paniterm", entries, Path(temporary)), [])

    def test_render_site_outputs_one_line_setup_script_and_no_unreplaced_tokens(self):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "site"
            output.mkdir()
            fingerprint = "A" * 40
            sample = release(
                "v0.2.2",
                assets=[
                    "paniterm-0.2.2-linux-x86_64.tar.gz",
                    "paniterm-0.2.2-linux-x86_64.AppImage",
                    "paniterm-0.2.2-linux-amd64.deb",
                    "paniterm-0.2.2-linux-x86_64.rpm",
                    "paniterm-0.2.2-windows-x86_64.zip",
                    "paniterm-0.2.2-windows-x86_64.exe",
                    "paniterm-0.2.2-macos-arm64.dmg",
                    "SHA256SUMS",
                ],
            )
            sample["downloads"] = [a["name"] for a in sample["assets"] if a["name"] != "SHA256SUMS"]
            PAGES.render_site(
                "Paniterm/Paniterm",
                "https://paniterm.github.io/Paniterm",
                [sample],
                output,
                fingerprint,
            )
            self.assertTrue((output / "paniterm.asc").is_file())
            self.assertTrue((output / "setup-repo.sh").is_file())
            script = (output / "setup-repo.sh").read_text(encoding="utf-8")
            index = (output / "index.html").read_text(encoding="utf-8")
            self.assertIn('DEFAULT_BASE_URL="https://paniterm.github.io/Paniterm"', script)
            self.assertIn(f'EXPECTED_FINGERPRINT="{fingerprint}"', script)
            self.assertIn("curl -fsSL https://paniterm.github.io/Paniterm/setup-repo.sh | sudo bash", index)
            for token in ("@BASE_URL@", "@REPOSITORY@", "@FINGERPRINT@", "@LATEST_VERSION@", "@VERSION_TAG@"):
                self.assertNotIn(token, script)
                self.assertNotIn(token, index)
            for asset in ("icon.svg", "favicon.ico", "icon-256.png"):
                self.assertTrue((output / asset).is_file() and (output / asset).stat().st_size > 0, asset)


@unittest.skipUnless(sys.platform.startswith("linux"), "Linux package scripts")
class NativeRepositorySetup(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        project = SCRIPT.parents[2]
        self.key = (project / "website/paniterm.asc").read_bytes()
        self.write("opt/paniterm/paniterm.asc", self.key)
        script = (project / "platform/linux/package/postinstall.sh").read_text(encoding="utf-8")
        # Redirect absolute paths only in the test copy, never via a privileged environment override.
        for prefix in ("/etc/", "/opt/", "/usr/bin/zypper"):
            script = script.replace(prefix, str(self.root) + prefix)
        self.script = script

    def write(self, relative, data):
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def postinstall(self, *args):
        return subprocess.run(["/bin/sh", "-s", "--", *args], input=self.script,
                              text=True, check=True, capture_output=True)

    def check_key(self, relative):
        key = self.root / relative
        self.assertEqual(key.read_bytes(), self.key)
        self.assertEqual(key.stat().st_mode & 0o777, 0o644)
        return key

    def test_reject_wrong_or_additional_repository_keys(self):
        primary = f"pub:::::::::\nfpr:::::::::{LINUX.REPOSITORY_FINGERPRINT}:\n"
        for listing in (primary.replace(LINUX.REPOSITORY_FINGERPRINT, "A" * 40), primary * 2):
            with self.subTest(listing=listing), patch.object(subprocess, "check_output", return_value=listing):
                with self.assertRaisesRegex(RuntimeError, "Unexpected Paniterm repository signing key"):
                    LINUX.stage_repository_key(SCRIPT.parents[2], self.root)
                self.assertFalse((self.root / "paniterm.asc").exists())

    def test_apt_configure_and_upgrade(self):
        self.postinstall("abort-upgrade")
        self.assertFalse((self.root / "etc").exists())
        self.postinstall("configure")
        key = self.check_key("etc/apt/keyrings/paniterm.asc")
        repo = self.root / "etc/apt/sources.list.d/paniterm.list"
        self.assertEqual(repo.read_text(), f"deb [arch=amd64 signed-by={key}] "
                         "https://paniterm.github.io/Paniterm/apt stable main\n")
        repo.write_text("# disabled\n")
        self.postinstall("configure", "0.2.9-1")
        self.assertEqual(repo.read_text(), "# disabled\n")

    def test_rpm_dnf_and_zypper(self):
        for directory, options in (
            ("yum.repos.d", {"metadata_expire=300", "auto_import_local_keys=1"}),
            ("zypp/repos.d", {"autorefresh=1"}),
        ):
            with self.subTest(directory=directory):
                repo = self.root / "etc" / directory / "paniterm.repo"
                repo.parent.mkdir(parents=True)
                self.postinstall("1")
                key = self.check_key("etc/pki/rpm-gpg/RPM-GPG-KEY-paniterm")
                self.assertEqual(set(repo.read_text().splitlines()), {
                    "[paniterm]", "name=Paniterm stable", "enabled=1", *options,
                    "baseurl=https://paniterm.github.io/Paniterm/rpm/$basearch/",
                    "gpgcheck=1", "repo_gpgcheck=1", f"gpgkey=file://{key}",
                })
                repo.write_text("enabled=0\n")
                self.postinstall("2")
                self.assertEqual(repo.read_text(), "enabled=0\n")
                repo.unlink()

    def test_existing_deb822_or_conflicting_key_does_not_enable_repo(self):
        sources = self.write("etc/apt/sources.list.d/paniterm.sources", b"Enabled: no\n")
        self.postinstall("configure")
        self.assertFalse((self.root / "etc/apt/keyrings/paniterm.asc").exists())
        sources.unlink()
        key = self.write("etc/apt/keyrings/paniterm.asc", b"custom key")
        self.assertIn("skipping repository setup", self.postinstall("configure").stderr)
        self.assertEqual(key.read_bytes(), b"custom key")
        self.assertFalse((self.root / "etc/apt/sources.list.d/paniterm.list").exists())


class NativePackageBoundaries(unittest.TestCase):
    def test_prereleases_sort_before_final_native_versions(self):
        self.assertEqual(LINUX.package_versions("1.2.3-rc.1"), ("1.2.3~rc.1-1", "1.2.3~rc.1", "1"))
        self.assertEqual(LINUX.package_versions("1.2.3"), ("1.2.3-1", "1.2.3", "1"))
        with self.assertRaisesRegex(RuntimeError, "Invalid manifest SemVer"):
            LINUX.package_versions("1.2.3-01")

    def test_unstable_asset_cannot_enter_stable_repository(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "paniterm-1.2.3-rc.1-linux-amd64.deb").write_bytes(b"untrusted asset")
            with self.assertRaisesRegex(RuntimeError, "Prerelease cannot enter"):
                REPOSITORIES.collect_assets(root)

    def test_escaping_dangling_and_external_payload_paths_are_rejected(self):
        for change, message in (
            ({"/opt/paniterm/lib/libc.so.6": (0, "../../../../etc/shadow")}, "Escaping package symlink"),
            ({"/opt/paniterm/lib/libc.so.6": (0, "missing.so")}, "dangling payload file"),
            ({"/usr/local/bin/paniterm": (4, "")}, "Unexpected installed path"),
        ):
            with self.subTest(change=change):
                files = {name: (1, "") for name in REPOSITORIES.REQUIRED_FILES}
                files.update(change)
                with self.assertRaisesRegex(RuntimeError, message):
                    REPOSITORIES.check_payload(files, "test package")

    def test_refresh_metadata_updates_stripped_library_checksums(self):
        with tempfile.TemporaryDirectory() as temporary:
            tree = Path(temporary)
            (tree / "lib").mkdir()
            lib_file = tree / "lib/libdemo.so.1"
            lib_file.write_bytes(b"stripped-shared-lib")
            (tree / "paniterm").write_bytes(b"#!/bin/sh\n")
            (tree / "run.sh").write_bytes(b"#!/bin/sh\n")
            (tree / "LICENSE").write_bytes(b"Apache-2.0\n")
            (tree / "mcpp-package.json").write_text(
                json.dumps({
                    "name": "paniterm",
                    "files": [{"leg": "x86_64-linux-gnu", "path": "lib/libdemo.so.1", "role": "library", "sha256": "stale"}],
                }),
                encoding="utf-8",
            )
            DESKTOP.refresh_metadata(tree, ["LICENSE"])
            updated = json.loads((tree / "mcpp-package.json").read_text(encoding="utf-8"))
            by_path = {entry["path"]: entry["sha256"] for entry in updated["files"]}
            self.assertEqual(by_path["lib/libdemo.so.1"], hashlib.sha256(b"stripped-shared-lib").hexdigest())
            self.assertEqual(by_path["LICENSE"], hashlib.sha256(b"Apache-2.0\n").hexdigest())

    def test_pages_labels_cover_all_desktop_and_installer_formats(self):
        for suffix in (
            "linux-x86_64.AppImage",
            "linux-x86_64.tar.gz",
            "linux-amd64.deb",
            "linux-x86_64.rpm",
            "windows-x86_64.exe",
            "windows-x86_64.zip",
            "macos-arm64.dmg",
        ):
            self.assertIn(suffix, PAGES.LABELS)


class WindowsInstaller(unittest.TestCase):
    root = SCRIPT.parents[2]
    package = root / "platform/windows/package"

    def test_upgrade_identity_matches_published_setup(self):
        # Burn and MSI track related versions independently. Keep both v0.2.7 identities.
        manifest = tomllib.loads((self.root / "mcpp.toml").read_text(encoding="utf-8"))
        app_id = manifest["package"]["metadata"]["huxerui"]["id"]
        code = str(uuid.uuid5(uuid.NAMESPACE_DNS, app_id + ".msi")).upper()
        self.assertEqual(code, "67FC8D7B-3DF4-5C20-B439-61D61CDA4A0F")
        bundle = ET.parse(self.package / "Bundle.wxs.in").find("{*}Bundle")
        msi = ET.parse(self.package / "Package.wxs.in").find("{*}Package")
        self.assertEqual(bundle.get("UpgradeCode"), "EA853690-21BC-52E7-AB5A-52E34A2E3637")
        self.assertEqual(msi.get("UpgradeCode"), "@HUXERUI_WINDOWS_MSI_UPGRADE_CODE@")
        variables = {var.get("Name"): var.get("Value") for var in bundle.findall("{*}Variable")}
        self.assertEqual(variables["HuxerUIMsiUpgradeCode"], msi.get("UpgradeCode"))
        self.assertEqual(variables["HuxerUIApplications"], "paniterm.exe")
        self.assertEqual(variables["CreateDesktopShortcut"], "0")
        self.assertEqual({s.get("Target") for s in msi.findall(".//{*}Shortcut")}, {"[INSTALLFOLDER]paniterm.exe"})

    def test_installer_has_both_languages_and_the_application_icon(self):
        page = (self.package / "src/setup_page.cppm").read_text(encoding="utf-8")
        keys = set(re.findall(r"installer_strings::(\w+)", page))
        resources = self.package / "resources"
        for locale in ("strings", "strings-zh"):
            strings = (resources / locale / "common.properties").read_text(encoding="utf-8")
            self.assertEqual(set(re.findall(r"^(\w+)[ \t]*=[ \t]*\S", strings, re.M)), keys, locale)
        self.assertEqual((resources / "images/app_icon.png").read_bytes(),
                         (self.root / "resources/images/app_icon.png").read_bytes())

    def prepare_project(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        (root / "dist").mkdir()
        template = root / "platform/windows/package/mcpp.toml.in"
        template.parent.mkdir(parents=True)
        template.write_bytes((self.package / "mcpp.toml.in").read_bytes())
        project = root / ".huxerui/installer"
        project.mkdir(parents=True)
        manifest = template.read_text(encoding="utf-8").replace("@HUXERUI_WINDOWS_PROJECT_VERSION@", "1.2.3")
        (project / "mcpp.toml").write_text(manifest.replace("@HUXERUI_HOME@", "sdk"), encoding="utf-8")
        return root, project

    @patch.object(DESKTOP.subprocess, "run")
    def test_setup_stages_the_installer_before_binding_the_bundle(self, run):
        root, project = self.prepare_project()
        stage = project / "target/dist/installer-stage"
        resources = stage / "paniterm-Installer.resources/huxerui"
        (resources / "installer/images").mkdir(parents=True)
        for path in (stage / "paniterm-Installer.exe", stage / "mbanative.dll",
                     resources / "resources.bin", resources / "installer/images/app_icon.png"):
            path.write_bytes(b"payload")
        (stage / "mcpp-package.json").write_text('{"name":"paniterm","version":"1.2.3"}', encoding="utf-8")
        (root / "setup.exe").write_bytes(b"MZ" + bytes(100_000))
        run.return_value.stdout = json.dumps({"data": {"artifacts": [{"path": "setup.exe"}]}})
        output = DESKTOP.windows_setup_installer(root / "dist", "1.2.3", "ci")
        self.assertEqual(output.name, "paniterm-1.2.3-windows-x86_64.exe")
        configure, pack, setup = run.call_args_list
        self.assertEqual([call.kwargs["cwd"] for call in run.call_args_list], [root, project, root])
        self.assertIn("--configure-only", configure.args[0])
        self.assertEqual(pack.args[0], ["mcpp", "pack", "--pkg-format", "dir", "--output", "installer-stage"])
        self.assertIn("setup", setup.args[0])
        self.assertIn("ci", setup.args[0])

    @patch.object(DESKTOP.subprocess, "run")
    def test_setup_stops_on_stale_or_incomplete_installer(self, run):
        root, project = self.prepare_project()
        with self.assertRaisesRegex(RuntimeError, "version differs"):
            DESKTOP.windows_setup_installer(root / "dist", "1.2.4", "release-size")
        self.assertEqual(run.call_count, 1)
        stage = project / "target/dist/installer-stage"
        stage.mkdir(parents=True)
        (stage / "paniterm-Installer.exe").write_bytes(b"payload")
        with self.assertRaisesRegex(RuntimeError, "mbanative.dll"):
            DESKTOP.windows_setup_installer(root / "dist", "1.2.3", "dev")
        self.assertIn("--dev", run.call_args.args[0])


if __name__ == "__main__":
    unittest.main()
