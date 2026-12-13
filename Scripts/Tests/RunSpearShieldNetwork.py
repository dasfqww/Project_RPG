"""Two real Enhanced Input controllers, dedicated server and reciprocal Iris observers.

Run with UE 5.9's bundled Python after building Project_RPGEditor and authoring
the local knight pack. The arena and enemies are test fixtures on Entry.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import socket
import stat
import subprocess
import time
import uuid

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "Saved/BuildChecks/Knight4Test"
PROBE = ROOT / "Source/Project_RPG/Private/Tests/RPGSpearShieldNetwork.cpp"
ROLES = ("server", "one", "two")


def fingerprints(project):
    files = [project / "Binaries/Win64/UnrealEditor-Project_RPG.dll", PROBE,
             PROBE.with_name("RPGSpearShieldCombatFixture.h"), Path(__file__)]
    for pattern in ("Blueprints/Weapon/BP_PlayerSpearShield.uasset", "Blueprints/GameData/Item/Weapons/DA_Item_TrainingSpearShield.uasset",
                    "Blueprints/Character/Player/Input/IMC_SpearShield.uasset", "Blueprints/Character/Player/Input/DA_InputConfig.uasset",
                    "Blueprints/Character/Player/Input/IA_Spear*.uasset", "LocalRPGAnimations/SpearShield/**/*.uasset"):
        files.extend((project / "Content").glob(pattern))
    hashes = {}
    for file in files:
        with file.open("rb") as stream:
            hashes[file.name] = hashlib.file_digest(stream, "sha256").hexdigest()
    return hashes


def remove_temp(folder):
    if folder.parent != OUT or folder.resolve() != folder or not re.fullmatch(r"iris-[0-9a-f]{12}", folder.name):
        raise RuntimeError("Unexpected path")
    size = 0
    for parent, dirs, files in folder.walk():
        for name in dirs + files:
            item = (parent / name).lstat()
            if item.st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
                raise RuntimeError("Unexpected link in test directory")
            if name in files:
                size += item.st_size
    shutil.rmtree(folder)
    return size


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine", type=Path, default=Path("D:/UE_5.9"))
    parser.add_argument("--project", type=Path, default=ROOT, help="Directory of a built editor project or a private runtime copy")
    parser.add_argument("--timeout", type=int, default=240)
    args = parser.parse_args()
    editor = args.engine.resolve() / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
    project = args.project.resolve(strict=True)
    if (project / "Binaries/Win64/UnrealEditor-Project_RPG.dll").stat().st_mtime_ns < PROBE.stat().st_mtime_ns:
        raise RuntimeError("Build the current project editor first")
    before = fingerprints(project)
    if any(f"AM_SpearShield{name}.uasset" not in before
           for name in ("BasicThrust", "Guard", "Counter", "Advance", "Flurry", "Barrier", "Roll", "Stow")):
        raise RuntimeError("Missing local spear and shield montages")
    if not all(f"IA_Spear{name}.uasset" in before for name in ("Guard", "Counter", "Advance", "Flurry", "Barrier")):
        raise RuntimeError("Missing knight input actions")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.bind(("127.0.0.1", 0))
        port = udp.getsockname()[1]
    folder = OUT / ("iris-" + uuid.uuid4().hex[:12])
    if folder.resolve() != folder:
        raise RuntimeError("Unexpected test folder")
    folder.mkdir(parents=True)
    proof = {"passed": False, "sha256": before, "commands": {}, "results": {}, "exits": {}, "errors": {}}
    children = {}

    def start(role):
        server = role == "server"
        scene = "/Engine/Maps/Entry" + ("?game=/Script/Engine.GameModeBase" if server else "")
        command = "t.MaxFPS 30" + ("" if server else f",open 127.0.0.1:{port}")
        params = ["-server", "-MULTIHOME=127.0.0.1", f"-port={port}"] if server else ["-game"]
        cmd = [str(editor), str(project / "Project_RPG.uproject"), scene, *params, "-RPGNetTestMode", "-RPGRequireIris",
               "-UseIrisReplication=1", "-unattended", "-nop4", "-nosplash", "-nosteam", "-DisablePython",
               "-NoLiveCoding", "-NoLoadingScreen", "-nullrhi", "-nosound", "-Multiprocess", "-NoAssetRegistryCacheWrite",
               "-DDC=(EnginePak,Local)", "-ini:Engine:[OnlineSubsystem]:DefaultPlatformService=Null",
               "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False",
               f"-RPGSpearProof={folder}", f"-RPGSpearRole={role}", f"-UserDir={folder / role}",
               f"-abslog={folder / (role + '.log')}", f"-ExecCmds={command}"]
        proof["commands"][role] = cmd
        children[role] = subprocess.Popen(cmd, cwd=project, creationflags=subprocess.CREATE_NO_WINDOW,
                                          stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        print(role, children[role].pid, flush=True)

    def wait_for(*markers):
        end = time.monotonic() + args.timeout
        while time.monotonic() < end:
            for role, child in children.items():
                result = folder / (role + ".result")
                if result.exists():
                    value = result.read_text(encoding="utf-8")
                    if value.startswith("FAIL"):
                        raise RuntimeError(role + " " + value)
                if child.poll() is not None:
                    raise RuntimeError(f"{role} exited before {markers}")
            if all((folder / marker).is_file() for marker in markers):
                print(markers, flush=True)
                return
            time.sleep(.2)
        raise TimeoutError(str(markers))

    try:
        start("server")
        wait_for("server.ready")
        start("one")
        start("two")
        wait_for("one.ready", "two.ready")
        wait_for("server.result", "one.result", "two.result")
        proof["passed"] = True
    except Exception as error:
        proof["failure"] = str(error)
    finally:
        for role in reversed(children):
            if role != "server":
                (folder / (role + ".exit")).touch()
        for role in reversed(children):
            child = children[role]
            if role == "server":
                (folder / (role + ".exit")).touch()
            try:
                child.wait(timeout=25)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait(timeout=15)
            proof["exits"][role] = child.returncode
            result = folder / (role + ".result")
            if result.is_file():
                proof["results"][role] = result.read_text(encoding="utf-8")
            log = folder / (role + ".log")
            if log.is_file():
                lines = log.read_text(errors="replace", encoding="utf-8").splitlines()
                proof["errors"][role] = [line[:360] for line in lines if re.search(r": (?:Error|Fatal):", line)][:12]
                if not proof["passed"]:
                    proof[role + "Diagnostics"] = [line[:360] for line in lines if re.search(
                        r"Spear network|LogAbilitySystem: (?:Warning|Error)|LogNet: Warning|LogNet: Join|LogIris: Warning", line)][-55:]
        proof["markers"] = sorted(path.name for path in folder.iterdir() if path.is_file())
        proof["cleanedBytes"] = remove_temp(folder)
        proof["unchanged"] = fingerprints(project) == before
        proof["passed"] = proof["passed"] and proof["unchanged"] and all(
            proof["results"].get(role, "").startswith("PASS") and proof["exits"].get(role) == 0
            and proof["errors"].get(role) == [] for role in ROLES)
        folder.with_suffix(".json").write_text(json.dumps(proof, indent=2), encoding="utf-8")
        print(folder.with_suffix(".json"), proof.get("failure", ""), proof["results"], proof["exits"],
              proof["errors"], "cleaned", proof["cleanedBytes"], flush=True)
    return 0 if proof["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
