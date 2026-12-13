"""Run with Python 3.12+ on Windows after building the editor and ContentProfileTests."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import socket
import stat
import subprocess
import time
import urllib.request
import uuid

ROOT = Path(__file__).resolve().parents[2]
BOSS = "/Game/Maps/Progression/L_ChapterOneBoss"
TEST = "ProjectRpg.Backend.ContentProfileTests"
MODULE = ROOT / "Binaries/Win64/UnrealEditor-Project_RPG.dll"


def free_port(kind):
    with socket.socket(socket.AF_INET, kind) as listener:
        listener.bind(("127.0.0.1", 0))
        return listener.getsockname()[1]


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def run(editor, binaries, folder, children, players):
    profile = "FirstBossDuo" if players == 2 else "FirstBossParty"
    marker = "FIRST_BOSS_DUO" if players == 2 else "FIRST_BOSS_PARTY"
    clients_by_name = "abcd"[:players]
    processes = "s" + clients_by_name
    port = free_port(socket.SOCK_DGRAM)
    base = f"http://127.0.0.1:{free_port(socket.SOCK_STREAM)}"
    admin = uuid.uuid4().hex
    clean = os.environ.copy()
    for key in ("POSTGRES_CONNECTION_STRING", "ConnectionStrings__Postgres", "PROJECT_RPG_GAME_SERVER_ID",
                "PROJECT_RPG_DUNGEON_SESSION_ID", "PROJECT_RPG_BACKEND_GAME_SERVER_TOKEN",
                "PROJECT_RPG_BACKEND_ADMIN_TOKEN"):
        clean.pop(key, None)

    def spawn(args, cwd, **settings):
        process = subprocess.Popen(args, cwd=cwd, env={**clean, **settings}, creationflags=subprocess.CREATE_NO_WINDOW,
                                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        children.append(process)
        return process

    web = spawn(["dotnet", "exec", "--depsfile", binaries / (TEST + ".deps.json"), binaries / "ProjectRpg.Backend.dll"],
                binaries, ASPNETCORE_ENVIRONMENT="Development", DOTNET_ENVIRONMENT="Development",
                Storage__Provider="Memory", Kestrel__Endpoints__Http__Url=base, Steam__AllowDevelopmentAuthentication="true",
                ASPNETCORE_HOSTINGSTARTUPASSEMBLIES=TEST, DungeonContent__DevelopmentProfile=profile,
                PROJECT_RPG_BACKEND_ADMIN_TOKEN=admin)

    http = urllib.request.build_opener(urllib.request.ProxyHandler({}))

    def api(path, token=None, **body):
        headers = {"Content-Type": "application/json"}
        if token:
            headers["Authorization"] = "Bearer " + token
        request = urllib.request.Request(base + path, json.dumps(body).encode() if body else None, headers)
        with http.open(request, timeout=6) as response:
            return json.load(response)

    def wait(check, seconds, reason):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if any(child.poll() is not None for child in children):
                raise RuntimeError("Child exited while waiting for " + reason)
            if check():
                print(reason, flush=True)
                return
            time.sleep(0.5)
        raise TimeoutError(reason)

    def ready():
        try:
            return api("/health/ready")["storageProvider"] == "Memory"
        except OSError:
            return False

    wait(ready, 30, "Memory backend ready")
    owners = [str(76561198000003101 + index) for index in range(players)]
    tokens = [api("/api/auth/steam-ticket", ticket="dev:" + owner)["accessToken"] for owner in owners]
    ids = [api("/api/characters", token)[0]["characterId"] for token in tokens]
    for token, character in zip(tokens, ids):
        if api(f"/api/characters/{character}/progression", token)["milestones"] != 15:
            raise RuntimeError("Prerequisite settlement missing")
    sessions = "/api/dungeon-sessions"
    sid = api(sessions, tokens[0], characterId=ids[0], dungeonId="Progression.FirstBoss", difficulty="Normal")["dungeonSessionId"]
    path = sessions + "/" + sid
    for token, character in zip(tokens[1:], ids[1:]):
        party = api(path + "/members", token, characterId=character)
    if len(party["members"]) != players:
        raise RuntimeError("Incomplete first boss party")
    api(path + "/departure", tokens[0], characterId=ids[0], requestId=str(uuid.uuid4()), expectedLobbyRevision=party["lobbyRevision"])
    server_id = "first-boss-duo-" + uuid.uuid4().hex
    claim = api(sessions + "/claim", admin, serverId=server_id, serverAddress=f"127.0.0.1:{port}")
    if claim["serverMapPackage"] != BOSS or claim["dungeonSessionId"] != sid or claim["difficulty"] != "Normal":
        raise RuntimeError("Unexpected allocation")
    key = claim["gameServerAccessToken"]

    def unreal(name, who, destination, *args, **env):
        return spawn([editor, ROOT / "Project_RPG.uproject", destination, *args, "-UseIrisReplication=1", "-RPGRequireIris",
                      "-unattended", "-nop4", "-nosplash", "-nosound", "-nosteam", "-NoLiveCoding", "-NoLoadingScreen",
                      "-DisablePython", "-DDC=(EnginePak,Local)", "-nullrhi", "-Multiprocess", "-NoAssetRegistryCacheWrite",
                      "-RPGProgressionRestoreE2E", "-RPGFirstBossDuoE2E", f"-RPGDungeonProfile={profile}", f"-RPGPartySize={players}",
                      "-RPGRestoreCharacter=" + ids[who], "-RPGRestoreSteam=" + owners[who], "-RPGRestoreSession=" + sid,
                      f"-RPGRestoreGates={folder}", f"-UserDir={folder / name}", f"-abslog={folder / name}.log",
                      "-ExecCmds=t.MaxFPS 30",
                      "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False",
                      f"-ini:Game:[/Script/Project_RPG.HttpWebManager]:ApiUrl={base}/api",
                      f"-ini:Game:[/Script/RPGInventoryRuntime.RPGItemBackendSubsystem]:ApiUrl={base}/api",
                      f"-ini:Game:[/Script/Project_RPG.RPGEconomyBackendSubsystem]:ApiUrl={base}/api"], ROOT, **env)

    server = unreal("s", 0, BOSS, "-server", "-MULTIHOME=127.0.0.1", f"-port={port}", "-RPGDuoOther=" + "+".join(ids[1:]),
                    "-RPGItemE2EServer", "-RPGItemE2EAllowUnverifiedIdentity",
                    PROJECT_RPG_GAME_SERVER_ID=server_id, PROJECT_RPG_DUNGEON_SESSION_ID=sid,
                    PROJECT_RPG_BACKEND_GAME_SERVER_TOKEN=key)
    next_heartbeat = 0

    def log(name):
        file = folder / (name + ".log")
        return file.read_text(errors="replace", encoding="utf-8") if file.exists() else ""

    def started():
        nonlocal next_heartbeat
        if time.monotonic() >= next_heartbeat:
            api(path + "/heartbeat", key, serverId=server_id)
            next_heartbeat = time.monotonic() + 10
        # Leave the first map load to the server before starting two editor clients.
        return "RPG_DUNGEON_SERVER_READY" in log("s") and api(path, tokens[0])["state"] == "InProgress"

    wait(started, 130, "Dedicated server started the assigned session")
    clients = [unreal(name, i, "/Game/Maps/LobbyMap", "-game", "-RPGDevelopmentLogin") for i, name in enumerate(clients_by_name)]

    def restored():
        return all(f"{marker} READY Role={'Server' if name == 's' else 'Owner'} Players={players} Iris=1 XP=400 SP=12"
                   in log(name) for name in processes)

    wait(restored, 165, f"{players} restored owners and private simulated peers observed across Iris clients")
    observed_hp = {}
    for name in processes:
        readings = re.findall(r"FIRST_BOSS_MAX_HEALTH=([0-9]+[.][0-9]+)", log(name))
        if len(readings) != 1 or float(readings[0]) <= 0:
            raise RuntimeError(f"Missing or duplicate boss health observation for {name}")
        observed_hp[name] = float(readings[0])
    if len(set(observed_hp.values())) != 1:
        raise RuntimeError(f"Server and owner views disagree on boss health {observed_hp}")
    if api(path, tokens[0])["state"] != "InProgress":
        raise RuntimeError("Unexpected terminal session")
    (folder / "stop-client.ready").touch()
    exits = [child.wait(timeout=40) for child in clients]
    (folder / "stop.ready").touch()
    exits.append(server.wait(timeout=40))
    errors = sum(len(re.findall(r": (?:Error|Fatal):", log(name))) for name in processes)
    if any(exits) or errors or not restored():
        raise RuntimeError(f"Exit codes {exits}, log errors {errors}")
    timeouts = sum(log(name).count("HTTP request timed out") for name in processes)
    if timeouts:
        raise RuntimeError(f"HTTP timeout warnings during party admission: {timeouts}")
    return {"players": players, "clientExits": exits[:-1], "serverExit": exits[-1], "errors": errors, "httpTimeoutWarnings": timeouts,
            "bossMaxHealth": observed_hp, "serverAndOwnersRestored": True,
            "simulatedPeersWithoutPrivateGrowth": True, "map": BOSS, "scope": "Development/Memory/HTTP/Iris/nullRHI"}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binaries", type=Path, help="Isolated Release output directory for ContentProfileTests")
    parser.add_argument("--engine", type=Path, default=Path("D:/UE_5.9"))
    parser.add_argument("--players", type=int, choices=(2, 3, 4), default=2)
    args = parser.parse_args()
    profile = "FirstBossDuo" if args.players == 2 else "FirstBossParty"
    binaries = args.binaries.resolve()
    editor = args.engine.resolve() / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
    probe = ROOT / "Source/Project_RPG/Private/Tests/RPGCharacterProgressionRestoreE2E.cpp"
    mode = ROOT / "Source/Project_RPG/Private/GameMode/RPGGameModeBase.cpp"
    if MODULE.stat().st_mtime_ns < max(probe.stat().st_mtime_ns, mode.stat().st_mtime_ns):
        raise RuntimeError("Rebuild Project_RPGEditor with the latest probe and dungeon game mode")
    inputs = [MODULE, probe, mode, ROOT / "Content/Maps/Progression/L_ChapterOneBoss.umap",
              ROOT / "Content/System/Dungeons/Progression/DA_DungeonServer_FirstBoss.uasset",
              ROOT / "Source/Project_RPG/Private/GameMode/RPGBossBattleGameMode.cpp", binaries / "ProjectRpg.Backend.dll",
              binaries / (TEST + ".dll"), binaries / "DevelopmentProfiles" / (profile + ".json"), Path(__file__)]
    before = {file.name: digest(file) for file in inputs}
    folder = ROOT / "Saved/Tests" / ("Duo-" + uuid.uuid4().hex[:8])
    if folder.resolve() != folder:
        raise RuntimeError("Unexpected test path")
    folder.mkdir(parents=True)
    children = []
    try:
        result = run(editor, binaries, folder, children, args.players)
        if before != {file.name: digest(file) for file in inputs}:
            raise RuntimeError("Inputs changed during test")
        print(json.dumps(dict(result, sha256=before)), flush=True)
    finally:
        for child in reversed(children):
            if child.poll() is None:
                child.kill()
            child.wait(timeout=15)
        if folder.resolve() != folder or folder.lstat().st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise RuntimeError("Test directory changed")
        size = 0
        for parent, dirs, files in folder.walk():
            for name in dirs + files:
                item = parent / name
                if item.lstat().st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
                    raise RuntimeError("Unexpected reparse point")
                if name in files:
                    size += item.stat().st_size
            for name in files:
                if name in ("a.log", "b.log", "c.log", "d.log", "s.log"):
                    # Print only bounded categories and probe failures. Never echo travel URLs or tokens.
                    content = (parent / name).read_text(encoding="utf-8", errors="replace")
                    print(name, re.findall(r"PROGRESSION_RESTORE_E2E FAIL Reason=\w+|Log\w+: Error:", content)[-8:],
                          "Iris proof", bool(re.search(r"FIRST_BOSS_(DUO|PARTY) READY", content)))
        shutil.rmtree(folder)
        print("Cleaned bytes", size)


if __name__ == "__main__":
    main()
