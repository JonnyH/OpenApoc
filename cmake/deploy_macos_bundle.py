#!/usr/bin/env python3
"""Stage, deploy dependencies, verify, ad-hoc codesign, and optionally zip OpenApoc.app on macOS."""

import argparse
import os
import plistlib
import shutil
import stat
import struct
import subprocess
import sys
from pathlib import Path

MACHO_MAGICS = {
    0xFEEDFACE,
    0xCEFAEDFE,
    0xFEEDFACF,
    0xCFFAEDFE,
    0xCAFEBABE,
    0xBEBAFECA,
}

SYSTEM_PREFIXES = (
    "/System/Library/",
    "/usr/lib/",
)

FORBIDDEN_DATA_SUFFIXES = (".iso", ".cue", ".bin", ".xz")


def run(cmd, check=True, capture=False):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run(
        [str(c) for c in cmd],
        check=check,
        text=True,
        stdout=subprocess.PIPE if capture else None,
        stderr=subprocess.PIPE if capture else None,
    )


def is_macho(path: Path) -> bool:
    if path.is_symlink() or not path.is_file():
        return False
    try:
        with path.open("rb") as f:
            header = f.read(4)
        if len(header) < 4:
            return False
        magic = struct.unpack(">I", header)[0]
        return magic in MACHO_MAGICS
    except OSError:
        return False


def make_writable(path: Path) -> None:
    if path.is_symlink():
        return
    try:
        mode = path.stat().st_mode
        if not (mode & stat.S_IWUSR):
            os.chmod(path, mode | stat.S_IWUSR)
    except OSError:
        pass


def make_tree_writable(root: Path) -> None:
    if not root.exists():
        return
    for dirpath, dirnames, filenames in os.walk(root):
        make_writable(Path(dirpath))
        for name in filenames:
            make_writable(Path(dirpath) / name)


def get_install_id(path: Path) -> str:
    res = run(["otool", "-D", path], capture=True)
    lines = [line.strip() for line in res.stdout.splitlines() if line.strip()]
    if len(lines) >= 2:
        return lines[1]
    return ""


def get_deps(path: Path) -> list[str]:
    self_id = get_install_id(path)
    res = run(["otool", "-L", path], capture=True)
    deps = []
    for line in res.stdout.splitlines()[1:]:
        line = line.strip()
        if not line:
            continue
        dep = line.split(" (", 1)[0].strip()
        if dep and dep != self_id:
            deps.append(dep)
    return deps


def get_rpaths(path: Path) -> list[str]:
    res = run(["otool", "-l", path], capture=True)
    rpaths = []
    in_rpath = False
    for line in res.stdout.splitlines():
        s = line.strip()
        if s.startswith("cmd "):
            in_rpath = s == "cmd LC_RPATH"
        elif in_rpath and s.startswith("path "):
            rp = s[len("path ") :].split(" (offset", 1)[0].strip()
            rpaths.append(rp)
    return rpaths


def ensure_rpath(path: Path, rpath: str) -> None:
    if rpath in get_rpaths(path):
        return
    make_writable(path)
    run(["install_name_tool", "-add_rpath", rpath, path])


def delete_external_rpaths(path: Path) -> None:
    for rp in get_rpaths(path):
        if rp.startswith("@"):
            continue
        make_writable(path)
        run(["install_name_tool", "-delete_rpath", rp, path], check=False)


def iter_macho_binaries(app_dir: Path) -> list[Path]:
    bins = []
    for sub in ("Contents/MacOS", "Contents/Frameworks", "Contents/PlugIns"):
        base = app_dir / sub
        if not base.exists():
            continue
        for dirpath, _, filenames in os.walk(base):
            for name in filenames:
                p = Path(dirpath) / name
                if is_macho(p):
                    bins.append(p)
    return sorted(bins)


def compute_rpath_to_frameworks(bin_path: Path, app_dir: Path) -> str:
    frameworks_dir = app_dir / "Contents" / "Frameworks"
    rel = os.path.relpath(frameworks_dir, bin_path.parent)
    if rel == ".":
        return "@loader_path"
    return f"@loader_path/{rel}"


def find_framework_root(dep_path: Path) -> tuple[Path, str] | None:
    parts = dep_path.parts
    for i, part in enumerate(parts):
        if part.endswith(".framework"):
            fw_root = Path(*parts[: i + 1])
            fw_rel = str(Path(*parts[i:]))
            return fw_root, fw_rel
    return None


def resolve_rpath_dep(
    rel: str,
    bin_path: Path,
    app_dir: Path,
    extra_lib_dirs: list[Path],
    origin_dir: Path | None = None,
) -> Path | None:
    candidates = []
    if origin_dir is not None:
        candidates.append(origin_dir / rel)
        candidates.append(origin_dir / os.path.basename(rel))

    for rp in get_rpaths(bin_path):
        if rp.startswith("@loader_path"):
            suffix = rp[len("@loader_path") :].lstrip("/")
            if origin_dir is not None:
                candidates.append(origin_dir / suffix / rel)
            expanded = bin_path.parent / suffix
            candidates.append(expanded / rel)
        elif rp.startswith("@executable_path"):
            expanded = (
                app_dir / "Contents" / "MacOS" / rp[len("@executable_path") :].lstrip("/")
            )
            candidates.append(expanded / rel)
        else:
            candidates.append(Path(rp) / rel)

    for lib_dir in extra_lib_dirs:
        candidates.append(lib_dir / rel)
        candidates.append(lib_dir / os.path.basename(rel))

    for cand in candidates:
        if cand.exists():
            return cand
    return None


def bundle_dependency(
    dep_file: Path,
    frameworks_dir: Path,
    origin_dirs: dict[Path, Path],
) -> tuple[str, bool]:
    """Copy dep_file (or its enclosing .framework) into Frameworks and return (@rpath/..., copied_new)."""
    fw_info = find_framework_root(dep_file)
    if fw_info is not None:
        fw_root, fw_rel = fw_info
        dest_fw = frameworks_dir / fw_root.name
        copied = False
        if not dest_fw.exists():
            run(["ditto", fw_root, dest_fw])
            make_tree_writable(dest_fw)
            copied = True
        dest_bin = frameworks_dir / fw_rel
        origin_dirs.setdefault(dest_bin, dep_file.resolve().parent)
        return f"@rpath/{fw_rel}", copied

    real_src = dep_file.resolve()
    dest_name = dep_file.name
    dest = frameworks_dir / dest_name
    copied = False
    if not dest.exists():
        shutil.copy2(real_src, dest)
        make_writable(dest)
        run(["install_name_tool", "-id", f"@rpath/{dest_name}", dest])
        ensure_rpath(dest, "@loader_path")
        copied = True
    origin_dirs.setdefault(dest, real_src.parent)
    return f"@rpath/{dest_name}", copied


def deploy_dependencies(
    app_dir: Path,
    macdeployqt: str | None,
    extra_lib_dirs: list[Path],
) -> None:
    contents = app_dir / "Contents"
    macos_dir = contents / "MacOS"
    frameworks_dir = contents / "Frameworks"
    plugins_dir = contents / "PlugIns"

    with (contents / "Info.plist").open("rb") as f:
        plist = plistlib.load(f)
    main_exe_name = plist["CFBundleExecutable"]

    for stale in (frameworks_dir, plugins_dir, contents / "Resources" / "qt.conf"):
        if stale.is_dir():
            shutil.rmtree(stale)
        elif stale.exists():
            stale.unlink()
    frameworks_dir.mkdir(parents=True, exist_ok=True)

    secondary_exes = [
        p
        for p in sorted(macos_dir.iterdir())
        if is_macho(p) and p.name != main_exe_name
    ]

    if macdeployqt and (macos_dir / "OpenApoc_Launcher").exists():
        cmd = [macdeployqt, app_dir, "-verbose=1"]
        for exe in secondary_exes:
            cmd.append(f"-executable={exe}")
        run(cmd)
        make_tree_writable(frameworks_dir)
        make_tree_writable(plugins_dir)

    # Ensure executables can resolve @rpath into Contents/Frameworks
    for exe in sorted(macos_dir.iterdir()):
        if is_macho(exe):
            ensure_rpath(exe, "@executable_path/../Frameworks")

    # Recursive closure over all non-system dependencies
    origin_dirs: dict[Path, Path] = {}
    for _pass in range(20):
        changed = False
        for bin_path in iter_macho_binaries(app_dir):
            deps = get_deps(bin_path)
            bin_origin = origin_dirs.get(bin_path)
            for dep in deps:
                if dep.startswith(SYSTEM_PREFIXES):
                    continue

                if dep.startswith("@executable_path/"):
                    rel = dep[len("@executable_path/") :]
                    if (macos_dir / rel).exists():
                        continue
                    resolved = resolve_rpath_dep(
                        os.path.basename(rel), bin_path, app_dir, extra_lib_dirs, bin_origin
                    )
                    if resolved is None:
                        raise RuntimeError(
                            f"Could not resolve {dep} referenced by {bin_path}"
                        )
                    new_ref, copied = bundle_dependency(
                        resolved, frameworks_dir, origin_dirs
                    )
                    if copied:
                        changed = True
                    ensure_rpath(
                        bin_path, compute_rpath_to_frameworks(bin_path, app_dir)
                    )
                    make_writable(bin_path)
                    run(["install_name_tool", "-change", dep, new_ref, bin_path])
                    changed = True
                    continue

                if dep.startswith("@loader_path/"):
                    rel = dep[len("@loader_path/") :]
                    if (bin_path.parent / rel).exists():
                        continue
                    resolved = resolve_rpath_dep(
                        rel, bin_path, app_dir, extra_lib_dirs, bin_origin
                    )
                    if resolved is None:
                        raise RuntimeError(
                            f"Could not resolve {dep} referenced by {bin_path}"
                        )
                    new_ref, copied = bundle_dependency(
                        resolved, frameworks_dir, origin_dirs
                    )
                    if copied:
                        changed = True
                    ensure_rpath(
                        bin_path, compute_rpath_to_frameworks(bin_path, app_dir)
                    )
                    make_writable(bin_path)
                    run(["install_name_tool", "-change", dep, new_ref, bin_path])
                    changed = True
                    continue

                if dep.startswith("@rpath/"):
                    rel = dep[len("@rpath/") :]
                    if (frameworks_dir / rel).exists() or (
                        frameworks_dir / os.path.basename(rel)
                    ).exists():
                        ensure_rpath(
                            bin_path, compute_rpath_to_frameworks(bin_path, app_dir)
                        )
                        continue
                    resolved = resolve_rpath_dep(
                        rel, bin_path, app_dir, extra_lib_dirs, bin_origin
                    )
                    if resolved is None:
                        raise RuntimeError(
                            f"Could not resolve {dep} referenced by {bin_path}"
                        )
                    new_ref, copied = bundle_dependency(
                        resolved, frameworks_dir, origin_dirs
                    )
                    if copied:
                        changed = True
                    ensure_rpath(
                        bin_path, compute_rpath_to_frameworks(bin_path, app_dir)
                    )
                    if new_ref != dep:
                        make_writable(bin_path)
                        run(["install_name_tool", "-change", dep, new_ref, bin_path])
                        changed = True
                    continue

                # Absolute non-system library path (e.g. /opt/homebrew/... or /usr/local/...)
                dep_path = Path(dep)
                if not dep_path.exists():
                    alt = resolve_rpath_dep(
                        dep_path.name, bin_path, app_dir, extra_lib_dirs, bin_origin
                    )
                    if alt is None:
                        raise RuntimeError(
                            f"Dependency {dep} referenced by {bin_path} does not exist"
                        )
                    dep_path = alt

                new_ref, copied = bundle_dependency(
                    dep_path, frameworks_dir, origin_dirs
                )
                if copied:
                    changed = True
                ensure_rpath(bin_path, compute_rpath_to_frameworks(bin_path, app_dir))
                make_writable(bin_path)
                run(["install_name_tool", "-change", dep, new_ref, bin_path])
                changed = True

        if not changed:
            break
    else:
        raise RuntimeError("Dependency resolution did not converge after 20 passes")

    # Strip absolute build/Homebrew LC_RPATHs so the bundle never pulls host libs
    for bin_path in iter_macho_binaries(app_dir):
        delete_external_rpaths(bin_path)


def verify_bundle(app_dir: Path) -> None:
    contents = app_dir / "Contents"
    frameworks_dir = contents / "Frameworks"

    run(["plutil", "-lint", contents / "Info.plist"])

    # Ensure no original CD assets leaked into the bundle
    data_dir = contents / "Resources" / "data"
    if data_dir.exists():
        for dirpath, _, filenames in os.walk(data_dir):
            for name in filenames:
                low = name.lower()
                if low == "cd.iso" or low.endswith(FORBIDDEN_DATA_SUFFIXES):
                    raise RuntimeError(
                        f"Forbidden CD/archive file found in bundle: {Path(dirpath) / name}"
                    )

    errors = []
    for bin_path in iter_macho_binaries(app_dir):
        for dep in get_deps(bin_path):
            if dep.startswith(SYSTEM_PREFIXES):
                continue
            if dep.startswith("@rpath/"):
                rel = dep[len("@rpath/") :]
                if not (frameworks_dir / rel).exists():
                    errors.append(f"{bin_path}: missing bundled {dep}")
                continue
            if dep.startswith("@executable_path/"):
                rel = dep[len("@executable_path/") :]
                target = (contents / "MacOS" / rel).resolve()
                if not target.exists():
                    errors.append(f"{bin_path}: missing {dep} (resolved {target})")
                continue
            if dep.startswith("@loader_path/"):
                rel = dep[len("@loader_path/") :]
                target = (bin_path.parent / rel).resolve()
                if not target.exists():
                    errors.append(f"{bin_path}: missing {dep} (resolved {target})")
                continue
            errors.append(f"{bin_path}: external non-system dependency {dep}")

    if errors:
        raise RuntimeError(
            "Bundle dependency verification failed:\n  " + "\n  ".join(errors)
        )


def fix_permissions(app_dir: Path) -> None:
    run(["chmod", "-R", "u+rwX,go+rX,go-w", app_dir])
    macos_dir = app_dir / "Contents" / "MacOS"
    for exe in sorted(macos_dir.iterdir()):
        if exe.is_file():
            run(["chmod", "755", exe])


def codesign_bundle(app_dir: Path, identity: str) -> None:
    contents = app_dir / "Contents"
    frameworks_dir = contents / "Frameworks"
    plugins_dir = contents / "PlugIns"
    macos_dir = contents / "MacOS"

    with (contents / "Info.plist").open("rb") as f:
        plist = plistlib.load(f)
    main_exe_name = plist["CFBundleExecutable"]

    # 1. Sign all standalone dylibs in PlugIns and Frameworks (not inside .framework bundles)
    for base in (plugins_dir, frameworks_dir):
        if not base.exists():
            continue
        for dirpath, _, filenames in os.walk(base):
            dp = Path(dirpath)
            if any(part.endswith(".framework") for part in dp.parts):
                continue
            for name in sorted(filenames):
                p = dp / name
                if is_macho(p):
                    run(["codesign", "--force", "--sign", identity, p])

    # 2. Sign all .framework bundles
    if frameworks_dir.exists():
        for item in sorted(frameworks_dir.iterdir()):
            if item.is_dir() and item.name.endswith(".framework"):
                run(["codesign", "--force", "--sign", identity, item])

    # 3. Sign secondary executables in Contents/MacOS before signing the main bundle
    for exe in sorted(macos_dir.iterdir()):
        if is_macho(exe) and exe.name != main_exe_name:
            run(["codesign", "--force", "--sign", identity, exe])

    # 4. Sign the app bundle itself (signs main CFBundleExecutable and seals CodeResources)
    run(["codesign", "--force", "--sign", identity, app_dir])

    # 5. Strict deep verification
    run(["codesign", "--verify", "--deep", "--strict", "--verbose=2", app_dir])


def collect_homebrew_lib_dirs() -> list[Path]:
    dirs = []
    for prefix in ("/opt/homebrew", "/usr/local"):
        p = Path(prefix)
        if not p.exists():
            continue
        lib = p / "lib"
        if lib.is_dir():
            dirs.append(lib)
        opt = p / "opt"
        if opt.is_dir():
            for pkg in sorted(opt.iterdir()):
                pkg_lib = pkg / "lib"
                if pkg_lib.is_dir():
                    dirs.append(pkg_lib)
    return dirs


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-app", required=True, type=Path)
    parser.add_argument("--output-app", required=True, type=Path)
    parser.add_argument("--macdeployqt", default=None)
    parser.add_argument("--zip-output", default=None, type=Path)
    parser.add_argument("--extra-lib-dir", action="append", default=[], type=Path)
    parser.add_argument("--sign-identity", default="-")
    args = parser.parse_args()

    source_app = args.source_app.resolve()
    output_app = args.output_app.resolve()

    if not source_app.is_dir():
        print(f"Source app bundle does not exist: {source_app}", file=sys.stderr)
        return 1

    if output_app.exists():
        shutil.rmtree(output_app)
    output_app.parent.mkdir(parents=True, exist_ok=True)
    run(["ditto", source_app, output_app])

    extra_lib_dirs = list(args.extra_lib_dir) + collect_homebrew_lib_dirs()
    deploy_dependencies(output_app, args.macdeployqt, extra_lib_dirs)
    verify_bundle(output_app)
    fix_permissions(output_app)
    codesign_bundle(output_app, args.sign_identity)

    if args.zip_output is not None:
        zip_out = args.zip_output.resolve()
        zip_out.parent.mkdir(parents=True, exist_ok=True)
        if zip_out.exists():
            zip_out.unlink()
        run(
            [
                "ditto",
                "-c",
                "-k",
                "--sequesterRsrc",
                "--keepParent",
                output_app,
                zip_out,
            ]
        )
        print(f"Packaged macOS bundle archive: {zip_out}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
