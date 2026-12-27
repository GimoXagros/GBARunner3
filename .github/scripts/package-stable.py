#!/usr/bin/env python3
"""Package a verified stable NDS with its exact config set."""
import argparse
import hashlib
import io
from pathlib import Path
import subprocess
import sys
import zipfile


ROOT = Path(__file__).resolve().parents[2]
RELEASES = {
    "custom-v0.2.5": ("7b34208108869ae8b9a2c46b9b2b5bf340296162",
                      "353a837d5905854e310296a30158eea85b5c15fccdfa35eb5a04d27321bd6f32"),
    "custom-v0.2.4": ("0be0248ac78556514b41601a90e0387d20945b7b",
                      "17e41417a2f4e1472f065b5c7ccf2b070dcee77331503c6140f67aeaa90b6f2e"),
    "custom-v0.2.3": ("d1bac7b1543363907cf193fd48431468521e893d",
                      "46c4658435559243d4f662df8211b291893e999dc15c0c9451944370516cf818"),
    "custom-v0.2.2": ("495a51e40f6fdfb50a82b19efb9014e758062e21",
                      "e2f09e553c2aef3d60ea850bc26e95581db9403e85d87ef4138f01e7726d3f89"),
    "custom-v0.2.0": ("6114bf9e5bfaf7b74d210bfc6822e396e8dd97f5",
                      "22bda2b79a8e9a2f2b55314ff786fdfab378c590684bd5fc2885c72581397c70"),
    "custom-v0.2.1": ("2eb05948231de7a36ae6f42ef0a6d4f43214b618",
                      "6582803ec223f71573989ce9a8d15c0277d88d467e253c968ad9be12a3752b67"),
}
CONFIG_SUMS_SHA256 = "0ada1a9e67e36a6b9780d65ad6c39f3eb8922c1750691ac8db46f34ec9d078b8"
DOCUMENTS = {
    "docs/releases/RTC-v0.1.5.md": "RTC-LEGACY-UPGRADE.md",
    "tools/rtc_migrate.py": "tools/rtc_migrate.py",
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def checksums(files):
    return "".join(f"{digest(files[name])}  {name}\n" for name in sorted(files)).encode()


def package(tag, nds, out, archive):
    candidate, expected_digest = RELEASES[tag]
    documents = {**DOCUMENTS, f"docs/releases/{tag}.md": f"README-{tag.removeprefix('custom-')}.md"}
    git = ["git", "-c", "core.autocrlf=false", "-C", str(ROOT)]
    subprocess.run([*git, "merge-base", "--is-ancestor", candidate, "HEAD"], check=True)
    if tag in ("custom-v0.2.4", "custom-v0.2.5"):
        subprocess.run([*git, "diff", "--exit-code", "--quiet", candidate, "HEAD", "--",
                        "code", "configs", "tools", ".gitmodules"], check=True)
    binary = nds.read_bytes()
    if digest(binary) != expected_digest:
        raise ValueError(f"NDS differs from verified build: {digest(binary)}")
    subprocess.run([sys.executable, str(ROOT / "tools/validate_nds_banner.py"), str(nds)], check=True)

    contents = subprocess.check_output([*git, "archive", "--format=zip", "HEAD", "configs", *documents])
    with zipfile.ZipFile(io.BytesIO(contents)) as source:
        configs = {i.filename.removeprefix("configs/"): source.read(i) for i in source.infolist()
                   if i.filename.startswith("configs/") and not i.is_dir()}
        if len(configs) != 304 or digest(checksums(configs)) != CONFIG_SUMS_SHA256:
            raise ValueError("Config set differs from the verified package")
        files = {target: source.read(path) for path, target in documents.items()}
    files.update({f"_gba/configs/{name}": data for name, data in configs.items()})
    files["GBARunner3.nds"] = binary
    files["SHA256SUMS"] = checksums(files)

    if (out.exists() and any(out.iterdir())) or archive.exists():
        raise FileExistsError("Package output already exists")
    archive.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive, "x") as result:
        for name in sorted(files):
            target = out / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(files[name])
            info = zipfile.ZipInfo(name)  # Fixed DOS timestamp; store exact bytes on all hosts.
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            result.writestr(info, files[name])
    print(f"{digest(archive.read_bytes())}  {archive.name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tag", required=True, choices=RELEASES)
    parser.add_argument("--nds", type=Path, default=ROOT / "code/bootstrap/GBARunner3.nds")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--zip", type=Path, required=True)
    args = parser.parse_args()
    package(args.tag, args.nds, args.out, args.zip)
