"""Put one test's result, numbers and files where the test pages read them."""
import datetime
import hashlib
import json
import os
import pathlib
import shutil
import subprocess

ROOT = pathlib.Path(os.environ.get("OPENOPC_TESTS", "test-results"))
ME = "Independent tester"


def version(path):
    """Which file was tested: its git commit if it is tracked and unchanged, and always its checksum."""
    path = pathlib.Path(path).resolve()
    if path.is_dir():
        files = sorted(path.glob("*.stl"))
        sha = hashlib.sha256(b"".join(f.name.encode() + f.read_bytes() for f in files)).hexdigest()[:12]
        return f"{len(files)} parts as STL, sha256 of all {sha}"
    sha = hashlib.sha256(path.read_bytes()).hexdigest()[:12]
    r = subprocess.run(["git", "log", "-1", "--format=%h", "--", path.name], cwd=path.parent, capture_output=True, text=True)
    return f"{path.name}, commit {r.stdout.strip() or 'none'}, sha256 {sha}"


def number(name, value, unit="", limit=None, ok=None):
    return {k: v for k, v in dict(name=name, value=value, unit=unit, limit=limit, **{"pass": ok}).items() if v is not None}


def file(instrument, test, result, files=()):
    """Copy files, then write result.json last. An earlier result with another verdict or version goes into its history."""
    d = ROOT / instrument / test
    old = json.loads((d / "result.json").read_text()) if (d / "result.json").exists() else None
    if old and old.get("tested_by") != ME:
        test += "-independent"
        d = ROOT / instrument / test
        old = json.loads((d / "result.json").read_text()) if (d / "result.json").exists() else None
    d.mkdir(parents=True, exist_ok=True)
    for f in files:
        f = pathlib.Path(f)
        shutil.copyfile(f, d / f.name)
    result = {"id": test, "date": datetime.datetime.now(datetime.UTC).strftime("%Y-%m-%dT%H:%M:%SZ"), "tested_by": ME, **result}
    history = result.pop("history", [])
    if old:
        history = old.get("history", []) + history
        if (old["status"], old.get("design_version")) != (result["status"], result.get("design_version")):
            history.append({"date": old["date"][:10], "result": old["status"], "found": old["summary"],
                            "change": result.pop("change", "New design file")})
    result.pop("change", None)
    if history:
        result["history"] = history
    tmp = d / "result.json.part"
    tmp.write_text(json.dumps(result, indent=1, ensure_ascii=False))
    tmp.replace(d / "result.json")
    print(f"filed {instrument}/{test}: {result['status']}")
