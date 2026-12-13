#!/usr/bin/env python3
"""Package existing macOS binaries; no compilation.
Adapted from Xnuva-Blockchain-Project/Uminta 12885408b66b1bc92c16639403e87c46bbafef59, programme/release/package-macos.py.
"""
import hashlib
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys

original, manifest, app, evidence = map(lambda x: Path(x).resolve(), sys.argv[1:])
if app.exists():
    raise RuntimeError(f"Refusing to reuse staging bundle: {app}")
contents = app / "Contents"
macos = contents / "MacOS"
frameworks = contents / "Frameworks"
plugins = contents / "PlugIns"
resources = contents / "Resources"
for p in (macos, frameworks, plugins, resources, evidence):
    p.mkdir(parents=True, exist_ok=True)

def run(*args):
    try:
        return subprocess.check_output(list(map(str, args)), text=True, stderr=subprocess.STDOUT)
    except subprocess.CalledProcessError as exc:
        diagnostic = f"Command failed ({exc.returncode}): {exc.cmd!r}\n{exc.output or ''}"
        print(diagnostic, file=sys.stderr, flush=True)
        with (evidence / "command-failure.txt").open("a") as log:
            log.write(diagnostic + "\n")
        raise

def system(name):
    return name.startswith(("/usr/lib/", "/System/Library/"))

def imports(path):
    names = []
    for line in run("otool", "-L", path).splitlines()[1:]:
        m = re.match(r"^\s+(.+?) \(compatibility version ", line)
        if m:
            names.append(m[1])
    ids = run("otool", "-D", path).splitlines()[1:]
    ident = ids[0].strip() if ids else None
    if ident and names and names[0] == ident:
        names.pop(0)
    return ident, names

def rpaths(path):
    return re.findall(r"^\s*path (.+?) \(offset \d+\)", run("otool", "-l", path), re.M)

def arm(path):
    if "arm64" not in run("lipo", "-archs", path).split():
        raise RuntimeError(f"Wrong architecture: {path}")

versions = {}
for line in manifest.read_text().splitlines():
    fields = line.split()
    if fields:
        versions[fields[0]] = set(fields[1:])
cellar = Path(run("brew", "--cellar").strip()).resolve()
prefix = Path(run("brew", "--prefix").strip())
qt = Path(run("brew", "--prefix", "qtbase").strip())
kegs, mapping, sources, work, changes = set(), {}, {}, [], []

def keg(path):
    real = path.resolve(strict=True)
    formula, version, *_ = real.relative_to(cellar).parts
    if version not in versions.get(formula, set()):
        raise RuntimeError(f"Unmatched dependency version: {formula} {version}")
    kegs.add((formula, version))
    return real

def register(src, dst):
    src = src.resolve(strict=True)
    if dst in sources:
        if sources[dst] != src:
            raise RuntimeError(f"Collision: {dst}")
        return dst
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)
    dst.chmod(dst.stat().st_mode | 0o700)
    arm(dst)
    sources[dst] = src
    work.append(dst)
    return dst

def copy_dependency(path):
    src = keg(path)
    if src in mapping:
        return mapping[src]
    i = next((i for i,p in enumerate(src.parts) if p.endswith(".framework")), None)
    if i is None:
        dst = register(src, frameworks / src.name)
    else:
        root = Path(*src.parts[:i+1])
        rel = src.relative_to(root)
        if len(rel.parts) != 3 or rel.parts[0] != "Versions":
            raise RuntimeError(f"Unknown framework layout: {src}")
        target = frameworks / root.name
        dst = register(src, target / rel)
        if (src.parent / "Resources").is_dir():
            shutil.copytree(src.parent / "Resources", dst.parent / "Resources",
                            symlinks=True, dirs_exist_ok=True)
        for link, dest in ((target / "Versions/Current", rel.parts[1]),
                           (target / src.name, "Versions/Current/" + src.name),
                           (target / "Resources", "Versions/Current/Resources")):
            if link.name == "Resources" and not (dst.parent / "Resources").is_dir():
                continue
            if not link.is_symlink():
                link.symlink_to(dest)
    mapping[src] = dst
    return dst

def expand(s, src):
    return s.replace("@loader_path", str(src.parent)).replace("@executable_path", str(original))

def resolve(name, src):
    if name.startswith("/"):
        return Path(name)
    if name.startswith(("@loader_path/", "@executable_path/")):
        return Path(expand(name, src))
    if name.startswith("@rpath/"):
        tail = name[len("@rpath/"):]
        roots = [Path(expand(p, src)) for p in rpaths(src)] + [qt / "lib", prefix / "lib"]
        roots += [Path(run("brew", "--prefix", f).strip()) / "lib" for f in
                  ("llvm@21", "libevent", "sqlite", "zeromq", "qrencode")]
        found = {(p / tail).resolve() for p in roots if (p / tail).is_file()}
        if len(found) == 1:
            return found.pop()
        raise RuntimeError(f"Unresolved or ambiguous import {name} in {src}: {found}")
    raise RuntimeError(f"Unexpected import {name} in {src}")

for name in ("numonetad", "numoneta-cli", "numoneta-qt", "numoneta-wallet"):
    register(original / name, macos / name)

# Locate Qt's actual Cocoa platform plugin and optional image/style plugins.
candidates = [qt / "share/qt/plugins", qt / "plugins", qt / "lib/qt/plugins"]
for tool in (qt / "bin/qtpaths", qt / "bin/qtpaths6", qt / "bin/qtpaths-qt6"):
    if tool.is_file():
        candidates.append(Path(run(tool, "--query", "QT_INSTALL_PLUGINS").strip()))
plugin_root = next((p for p in candidates if (p / "platforms/libqcocoa.dylib").is_file()), None)
if plugin_root is None:
    raise RuntimeError("Missing Qt Cocoa plugin")
register(keg(plugin_root / "platforms/libqcocoa.dylib"), plugins / "platforms/libqcocoa.dylib")
for category in ("imageformats", "iconengines", "styles", "platformthemes"):
    for p in sorted((plugin_root / category).glob("*.dylib")):
        register(keg(p), plugins / category / p.name)

# The work list grows as transitive dependencies are discovered.
for dst in work:
    src = sources[dst]
    ident, names = imports(src)
    if ident:
        new_id = "@rpath/" + (dst.relative_to(frameworks).as_posix() if dst.is_relative_to(frameworks) else dst.name)
        run("install_name_tool", "-id", new_id, dst)
    for name in names:
        if system(name):
            continue
        dep = copy_dependency(resolve(name, src))
        new = "@loader_path/" + os.path.relpath(dep, dst.parent)
        if new != name:
            run("install_name_tool", "-change", name, new, dst)
        changes.append(f"{dst.relative_to(app)}: {name} -> {new}")
    for p in dict.fromkeys(rpaths(src)):
        run("install_name_tool", "-delete_rpath", p, dst)

audit = []
for dst in work:
    if rpaths(dst):
        raise RuntimeError(f"Residual rpath: {dst}")
    for name in imports(dst)[1]:
        if system(name):
            continue
        if not name.startswith("@loader_path/"):
            raise RuntimeError(f"External import: {dst}: {name}")
        target = (dst.parent / name[len("@loader_path/"):]).resolve(strict=True)
        if not target.is_relative_to(contents):
            raise RuntimeError(f"Import escapes package: {name}")
        arm(target)
    audit.append(run("otool", "-L", dst))

shutil.copy2(original / "COPYING", resources / "COPYING")
notices = resources / "ThirdPartyNotices"
notices.mkdir()
for formula, version in sorted(kegs):
    out = notices / formula
    out.mkdir()
    for p in (cellar / formula / version).iterdir():
        if p.name.upper().startswith(("LICENSE", "COPYING", "NOTICE", "COPYRIGHT")):
            if p.is_file():
                shutil.copy2(p, out / p.name)
            elif p.is_dir():
                shutil.copytree(p, out / p.name, symlinks=True)
    (out / "provenance.txt").write_text(f"{formula} {version}\nhttps://formulae.brew.sh/formula/{formula}\n")

(resources / "qt.conf").write_text("[Paths]\nPrefix = .\nPlugins = PlugIns\n")
# Qt resolves Prefix relative to Contents on macOS. Configuration belongs
# in Resources, not in MacOS where codesign expects nested executable code.
expected_macos = {p for p in work if p.parent == macos}
if set(macos.iterdir()) != expected_macos:
    raise RuntimeError("Unexpected non-executable entry in Contents/MacOS")
with (contents / "Info.plist").open("wb") as f:
    plistlib.dump({"CFBundleExecutable": "numoneta-qt", "CFBundleIdentifier": "org.xnuva.numoneta",
                   "CFBundleName": "Numoneta", "CFBundlePackageType": "APPL",
                   "CFBundleVersion": "0.1.0", "CFBundleShortVersionString": "0.1.0",
                   "NSHighResolutionCapable": True}, f)
# Preserve successful relocation evidence before attempting signing.
(evidence / "relocation.txt").write_text("\n".join(changes) + "\n")
(evidence / "relocated-load-commands.txt").write_text("\n".join(audit))
(evidence / "bundled-formula-versions.txt").write_text("\n".join(f"{f} {v}" for f,v in sorted(kegs)) + "\n")

# Remove extended attributes from the staged copy only. Resource forks and Finder
# metadata are prohibited in signed bundles. Original binaries are untouched.
# Inspect every staged symlink without following directory symlinks during traversal.
# Reject absolute, dangling, looping or escaping targets; retain valid framework links.
def audit_symlinks(root):
    root = root.resolve(strict=True)
    checked = []
    def walk_error(exc):
        raise exc
    for directory, dirs, files in os.walk(root, followlinks=False, onerror=walk_error):
        for name in sorted(dirs + files):
            link = Path(directory) / name
            if not link.is_symlink():
                continue
            target = os.readlink(link)
            if Path(target).is_absolute():
                raise RuntimeError(f"Absolute bundle symlink: {link} -> {target}")
            # Reject even intermediate lexical excursions beyond the bundle.
            cursor = link.parent
            for part in Path(target).parts:
                cursor = cursor.parent if part == ".." else cursor / part
                if not cursor.is_relative_to(root):
                    raise RuntimeError(f"Escaping bundle symlink: {link} -> {target}")
            resolved = link.resolve(strict=True)
            if not resolved.is_relative_to(root):
                raise RuntimeError(f"Escaping resolved bundle symlink: {link} -> {target}")
            checked.append(f"{link.relative_to(root)} -> {target}")
    return checked

links = audit_symlinks(app)
(evidence / "bundle-symlinks.txt").write_text("\n".join(links) + "\n")
run("xattr", "-crs", app)
# Sign standalone helpers, loose dylibs and plugins before signing containers.
# The main executable is signed by codesign on the enclosing application, not
# independently. Framework binaries are signed by their framework container.
main = macos / "numoneta-qt"
framework_roots = sorted(frameworks.glob("*.framework"))
sign_log = evidence / "signing.txt"
def sign(path):
    print(f"Signing {path.relative_to(app) if path != app else app.name}", flush=True)
    with sign_log.open("a") as log:
        log.write(f"Signing {path}\n")
        log.write(run("codesign", "--force", "--sign", "-", path))
        log.write(run("codesign", "--verify", "--strict", "--verbose=2", path))
for dst in work:
    if dst == main or any(dst.is_relative_to(root) for root in framework_roots):
        continue
    sign(dst)
for framework in framework_roots:
    sign(framework)
sign(app)
with sign_log.open("a") as log:
    log.write(run("codesign", "--verify", "--deep", "--strict", "--verbose=2", app))
(evidence / "packaged-mach-o-SHA256SUMS").write_text("".join(
    f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(app)}\n" for p in sorted(work)))
print(f"Audited {len(work)} Mach-O files and {len(kegs)} dependency versions")
