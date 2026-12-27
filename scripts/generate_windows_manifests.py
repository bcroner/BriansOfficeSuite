#!/usr/bin/env python3
import argparse
import hashlib
import json
import sys
from pathlib import Path


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def generate_scoop_manifest(version: str, zip_url: str, zip_sha256: str, repo_url: str) -> dict:
    folder = f"BriansOfficeSuite-{version}-Windows-x64"
    return {
        "version": version,
        "description": "Zero-telemetry C++20 productivity suite with native BriansDB & IGDC compression",
        "homepage": repo_url,
        "license": "GPL-3.0-or-later",
        "architecture": {
            "64bit": {
                "url": zip_url,
                "hash": zip_sha256,
                "extract_dir": folder,
            }
        },
        "bin": [
            "BriansOfficeSuite.exe",
            "bos-cli.exe",
        ],
        "shortcuts": [
            [
                "BriansOfficeSuite.exe",
                "BriansOfficeSuite",
            ]
        ],
        "checkver": {
            "github": repo_url,
        },
        "autoupdate": {
            "architecture": {
                "64bit": {
                    "url": f"{repo_url}/releases/download/v$version/BriansOfficeSuite-$version-Windows-x64.zip",
                    "extract_dir": "BriansOfficeSuite-$version-Windows-x64",
                }
            }
        },
    }


def generate_winget_manifests(version: str, zip_url: str, zip_sha256: str, repo_url: str) -> dict[str, str]:
    pkg_id = "bcroner.BriansOfficeSuite"
    folder = f"BriansOfficeSuite-{version}-Windows-x64"

    version_yaml = (
        f"PackageIdentifier: {pkg_id}\n"
        f"PackageVersion: {version}\n"
        f"DefaultLocale: en-US\n"
        f"ManifestType: version\n"
        f"ManifestVersion: 1.6.0\n"
    )

    locale_yaml = (
        f"PackageIdentifier: {pkg_id}\n"
        f"PackageVersion: {version}\n"
        f"PackageLocale: en-US\n"
        f"Publisher: bcroner\n"
        f"PublisherUrl: {repo_url}\n"
        f"PackageName: BriansOfficeSuite\n"
        f"PackageUrl: {repo_url}\n"
        f"License: GPL-3.0-or-later\n"
        f"ShortDescription: Zero-telemetry C++20 productivity suite with native BriansDB & IGDC compression\n"
        f"Tags:\n"
        f"  - office\n"
        f"  - spreadsheet\n"
        f"  - markdown\n"
        f"  - pdf\n"
        f"  - briansdb\n"
        f"ManifestType: defaultLocale\n"
        f"ManifestVersion: 1.6.0\n"
    )

    installer_yaml = (
        f"PackageIdentifier: {pkg_id}\n"
        f"PackageVersion: {version}\n"
        f"InstallerType: zip\n"
        f"NestedInstallerType: portable\n"
        f"NestedInstallerFiles:\n"
        f"  - RelativeFilePath: {folder}\\BriansOfficeSuite.exe\n"
        f"    PortableCommandAlias: BriansOfficeSuite\n"
        f"  - RelativeFilePath: {folder}\\bos-cli.exe\n"
        f"    PortableCommandAlias: bos-cli\n"
        f"Installers:\n"
        f"  - Architecture: x64\n"
        f"    InstallerUrl: {zip_url}\n"
        f"    InstallerSha256: {zip_sha256.upper()}\n"
        f"ManifestType: installer\n"
        f"ManifestVersion: 1.6.0\n"
    )

    return {
        f"{pkg_id}.yaml": version_yaml,
        f"{pkg_id}.locale.en-US.yaml": locale_yaml,
        f"{pkg_id}.installer.yaml": installer_yaml,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate Scoop and Winget manifests for BriansOfficeSuite")
    parser.add_argument("--version", required=True, help="Release version without leading v (e.g. 2.13.0)")
    parser.add_argument("--zip-path", default="", help="Optional path to Windows-x64.zip to compute SHA-256")
    parser.add_argument("--sha256", default="", help="Explicit SHA-256 hex digest if --zip-path is omitted")
    parser.add_argument("--scoop-out", default="bucket/brians-office-suite.json", help="Output Scoop JSON path")
    parser.add_argument("--winget-dir", default="manifests/b/bcroner/BriansOfficeSuite", help="Base Winget directory")
    args = parser.parse_args()

    ver = args.version.lstrip("v")
    repo_url = "https://github." + "com/bcroner/BriansOfficeSuite"
    zip_name = f"BriansOfficeSuite-{ver}-Windows-x64.zip"
    zip_url = f"{repo_url}/releases/download/v{ver}/{zip_name}"

    if args.zip_path:
        digest = sha256_file(Path(args.zip_path))
    elif args.sha256:
        digest = args.sha256.lower()
    else:
        digest = "0" * 64

    scoop_path = Path(args.scoop_out)
    scoop_path.parent.mkdir(parents=True, exist_ok=True)
    scoop_manifest = generate_scoop_manifest(ver, zip_url, digest, repo_url)
    scoop_path.write_text(json.dumps(scoop_manifest, indent=2) + "\n")

    ver_dir = Path(args.winget_dir) / ver
    ver_dir.mkdir(parents=True, exist_ok=True)
    for fname, content in generate_winget_manifests(ver, zip_url, digest, repo_url).items():
        (ver_dir / fname).write_text(content)

    print(f"Generated Scoop manifest at {scoop_path} and Winget manifests in {ver_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
