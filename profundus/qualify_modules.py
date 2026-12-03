"""Isolated standalone shared-contract qualification; not a native core build."""
import json
import pathlib
import re
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
ORDER = ["AMOUNT", "POW_TRANSITION", "FEE_RATIO", "ANCESTRY",
         "TX_STRUCTURE", "MERKLE", "SEED_TRACKER", "HRR"]


def run(*args, cwd=None):
    subprocess.run(args, cwd=cwd, check=True)


def main():
    manifest = json.loads((ROOT / "ProfundusModulePins.json").read_text())
    modules = {m["id"]: m for m in manifest["modules"]}
    if len(modules) != len(manifest["modules"]):
        raise ValueError("duplicate module ID")
    with tempfile.TemporaryDirectory(prefix="numt-modules-") as d:
        base = pathlib.Path(d)
        prefix = base / "prefix"
        for mid in ORDER:
            m = modules[mid]
            repo, rev = m["repository"], m["revision"]
            if not re.fullmatch(r"Xnuva-Blockchain-Project/[A-Za-z0-9-]+", repo):
                raise ValueError("unexpected repository")
            if not re.fullmatch(r"[0-9a-f]{40}", rev):
                raise ValueError("unpinned revision")
            src, build = base / mid, base / (mid + "-build")
            run("git", "init", str(src))
            run("git", "remote", "add", "origin",
                "https://github.com/" + repo + ".git", cwd=src)
            run("git", "fetch", "--depth=1", "origin", rev, cwd=src)
            run("git", "checkout", "--detach", rev, cwd=src)
            actual = subprocess.check_output(["git","rev-parse","HEAD"],cwd=src,text=True).strip()
            if actual != rev:
                raise RuntimeError("revision mismatch")
            run("cmake", "-S", str(src), "-B", str(build),
                "-DCMAKE_BUILD_TYPE=Debug", "-DBUILD_TESTING=ON",
                "-DCMAKE_PREFIX_PATH=" + str(prefix),
                "-DCMAKE_INSTALL_PREFIX=" + str(prefix))
            run("cmake", "--build", str(build), "--parallel", "2")
            run("ctest", "--test-dir", str(build), "--output-on-failure", "--no-tests=error")
            if mid != "HRR":
                run("cmake", "--install", str(build))
            if subprocess.check_output(["git","status","--porcelain"],cwd=src,text=True).strip():
                raise RuntimeError("source changed: " + mid)
            print("PASS standalone contract:", mid, rev, flush=True)
        print("Standalone contract campaign complete; native qualification remains required.")


if __name__ == "__main__":
    main()
