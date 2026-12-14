"""Author or verify the player footstep audio and physical-surface bindings.

Run with UnrealEditor-Cmd -run=pythonscript -script=<this file>.
Set RPG_FOOTSTEP_APPLY=1 and RPG_FOOTSTEP_TEMP to a dedicated empty work directory
to create/update the assets. Without APPLY the script only checks saved assets.
"""

import array
import json
import math
import os
from pathlib import Path
import random
import wave

import unreal as ue


APPLY = os.environ.get("RPG_FOOTSTEP_APPLY") == "1"
ASSETS = ue.EditorAssetLibrary
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
SOUND_ROOT = "/Game/Audio/Character/"
AUDIO_ROOT = SOUND_ROOT + "Footsteps/"
PHYS_ROOT = "/Game/Materials/Physical/Footsteps/"
PLAYER_ROOT = "/Game/Blueprints/Character/Player/"
TRACK = "Footsteps"
RATE = 48000
SURFACES = {"Stone": 1, "Dirt": 2, "Wood": 3, "Gravel": 4,
            "Grass": 5, "Mud": 6, "Water": 7}

# Seconds sampled from the Manny clips' foot trajectories over each loop.
# Both feet are authored independently, including reversed and strafing walks.
CONTACTS = {
    "Frank_RPG_GreatSword_Unequip_Run": (0.567, 0.256),
    "Frank_RPG_GreatSword_8Way_Run_F": (0.750, 0.333),
    "WarriorRun1": (0.567, 0.222),
    "Frank_RPG_GreatSword_8Way_Walk_F": (0.800, 0.417),
    "Frank_RPG_GreatSword_8Way_Walk_FL": (0.800, 0.417),
    "Frank_RPG_GreatSword_8Way_Walk_FR": (0.800, 0.417),
    "Frank_RPG_GreatSword_8Way_Walk_B": (0.417, 0.800),
    "Frank_RPG_GreatSword_8Way_Walk_BL": (0.417, 0.800),
    "Frank_RPG_GreatSword_8Way_Walk_BR": (0.417, 0.800),
    "Frank_RPG_GreatSword_8Way_Walk_L": (0.800, 0.417),
    "Frank_RPG_GreatSword_8Way_Walk_R": (0.458, 0.800),
}
BLENDS = ("BS_Unarmed", "BS_DefaultLocomotion", "BS_DirectionalLocomotion_GreatSword", "BS_RageLocomotion")
SINGLE_MOVEMENT_BLENDS = {"BS_Unarmed", "BS_DefaultLocomotion", "BS_RageLocomotion"}

CRYPT = "/Game/Environment/Packs/RuinedCrypt/"
ARENA = "/Game/Environment/Packs/Arena/Materials/"
MATERIALS = {
    "/Game/Maps/RegionTravel/M_OutskirtsGround": "Grass",
    CRYPT + "Environment/TileGround_01/mi_TileGround_01_01": "Stone",
    CRYPT + "Environment/GroundStones_01/mi_GroundStones_01_00_master": "Stone",
    CRYPT + "Environment/GroundStones_01/mi_GroundStones_01_01": "Stone",
    CRYPT + "Environment/GroundStones_01/mi_GroundStones_01_02": "Stone",
    CRYPT + "Environment/GroundStones_01/mi_GroundStones_01_02_brighter": "Stone",
    CRYPT + "Environment/RootsGround_01/mi_RootsGround_01_01": "Dirt",
    CRYPT + "Environment/Landscape_01/mi_Landscape_01_01": "Dirt",
    CRYPT + "Environment/WoodPlank_01/mi_WoodPlank_01_01": "Wood",
    CRYPT + "Environment/WoodPlank_01/mi_WoodPlank_01_02": "Wood",
    **{ARENA + name: "Stone" for name in ("MI_Ground01", "MI_Ground02", "MI_GroundBlend02",
                                           "MI_GroundStones01", "MI_Concrete01", "MI_Concrete02")},
    **{ARENA + name: "Wood" for name in ("MI_Wood03", "MI_Wood04", "MI_Wood05", "MI_WoodPlanls01")},
}
EXISTING_PHYS = {
    CRYPT + "BaseMaterials/PhysicalMaterials/PM_Concrete_01_01": "Stone",
    CRYPT + "BaseMaterials/PhysicalMaterials/PM_Gravel_01_01": "Gravel",
    CRYPT + "Effects/Footprints_01/pm_Footprint_01_01_Mud": "Mud",
    CRYPT + "Effects/Footprints_01/pm_Footprint_01_02_Water": "Water",
}
EXISTING_MATERIALS = {
    CRYPT + "Environment/GroundRocks_01/mi_GroundRocks_01_01": CRYPT + "BaseMaterials/PhysicalMaterials/PM_Gravel_01_01",
    CRYPT + "Environment/GroundRocks_01/mi_GroundRocks_01_02": CRYPT + "BaseMaterials/PhysicalMaterials/PM_Concrete_01_01",
}
LAYERS = {
    CRYPT + "Demo/Maps/RuinedCrypt_01/PaintLayers/" + name + "_LayerInfo": surface
    for name, surface in (("Dirt1", "Dirt"), ("Dirt2", "Dirt"), ("Mud", "Mud"), ("Puddle", "Water"))
}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def load(path):
    asset = ue.load_asset(path)
    require(asset is not None, "Missing asset: " + path)
    return asset


def prop(asset, name):
    return asset.get_editor_property(name)


def save(asset):
    require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), "Save failed: " + asset.get_path_name())


def create(path, cls, factory):
    if ASSETS.does_asset_exist(path):
        return load(path)
    require(APPLY, "Missing saved asset: " + path)
    parent, name = path.rsplit("/", 1)
    asset = TOOLS.create_asset(name, parent, cls, factory)
    require(asset is not None, "Create failed: " + path)
    return asset


def surface_enum(surface):
    return getattr(ue.PhysicalSurface, "SURFACE_TYPE" + str(SURFACES[surface]))


def sound_set(waves):
    result = ue.RPGFootstepSurfaceSounds()
    result.set_editor_property("variants", waves)
    return result


def set_or_check(asset, name, value):
    changed = prop(asset, name) != value
    if APPLY and changed:
        asset.set_editor_property(name, value)
    require(prop(asset, name) == value, f"{asset.get_name()} {name} mismatch")
    return APPLY and changed


def read_boot_take(asset, temp):
    path = temp / (asset.get_name() + ".wav")
    task = ue.AssetExportTask()
    task.set_editor_property("object", asset)
    task.set_editor_property("exporter", ue.SoundExporterWAV())
    task.set_editor_property("filename", str(path))
    task.set_editor_property("automated", True)
    task.set_editor_property("prompt", False)
    task.set_editor_property("replace_identical", True)
    require(ue.Exporter.run_asset_export_task(task), "Unable to export boot sample")
    with wave.open(str(path), "rb") as stream:
        channels, width, rate, frames = stream.getparams()[:4]
        raw = stream.readframes(frames)
    require(width in (2, 3, 4) and frames > 0, "Unsupported boot source format")
    scale = float(1 << (width * 8 - 1))
    mono = [sum(int.from_bytes(raw[(i * channels + c) * width:(i * channels + c + 1) * width],
                               "little", signed=True) / scale for c in range(channels)) / channels
            for i in range(frames)]
    # Trim only leading digital silence so the layer stays aligned with the boot transient.
    peak = max(abs(v) for v in mono)
    start = next((i for i, v in enumerate(mono) if abs(v) > peak * 0.025), 0)
    mono = mono[max(0, start - rate // 500):]
    out = []
    for i in range(min(int(len(mono) * RATE / rate), int(RATE * 0.36))):
        position = i * rate / RATE
        j = min(int(position), len(mono) - 1)
        fraction = position - j
        out.append(mono[j] * (1 - fraction) + mono[min(j + 1, len(mono) - 1)] * fraction)
    require(peak > 0.001 and out, "Silent boot source")
    return out


def lowpass(samples, cutoff):
    alpha = 1 - math.exp(-2 * math.pi * cutoff / RATE)
    value = 0.0
    result = []
    for sample in samples:
        value += alpha * (sample - value)
        result.append(value)
    return result


def make_surface_take(source, surface, index, path):
    """Keep the recorded boot impact and add deterministic surface-specific Foley layers."""
    rng = random.Random(1000 * SURFACES[surface] + index)
    duration = 0.30 if surface in ("Gravel", "Mud", "Water") else 0.24
    count = int(RATE * duration)
    base = (source + [0.0] * count)[:count]
    peak = max(abs(v) for v in base)
    base = [v / peak for v in base]
    cutoff = {"Dirt": 1000, "Wood": 2300, "Gravel": 3400,
              "Grass": 850, "Mud": 500, "Water": 1700}[surface]
    body = lowpass(base, cutoff)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(count)]
    low = lowpass(noise, 700)
    mid = lowpass(noise, 3000)
    high = [n - m for n, m in zip(noise, mid)]
    crunch = [0.0] * count
    if surface in ("Dirt", "Grass", "Gravel", "Water"):
        grains = {"Dirt": 11, "Grass": 23, "Gravel": 18, "Water": 25}[surface]
        for _ in range(grains):
            offset = int(rng.uniform(0.004, 0.13) * RATE)
            size = int(rng.uniform(0.003, 0.023) * RATE)
            frequency = rng.uniform(600, 4300)
            gain = rng.uniform(0.08, 0.32)
            for j in range(min(size, count - offset)):
                envelope = math.sin(math.pi * j / size) ** 2
                crunch[offset + j] += gain * envelope * (0.6 * high[offset + j] + 0.4 * math.sin(2 * math.pi * frequency * j / RATE))
    output = []
    for i in range(count):
        t = i / RATE
        attack = min(1.0, t / 0.003)
        decay = attack * math.exp(-t / 0.055)
        if surface == "Dirt":
            value = 0.82 * body[i] + 0.38 * mid[i] * decay + 0.45 * crunch[i]
        elif surface == "Wood":
            resonance = sum(math.sin(2 * math.pi * f * t) * math.exp(-t / d)
                            for f, d in ((110 + index * 5, 0.065), (205 + index * 9, 0.038), (360, 0.022)))
            value = 0.66 * body[i] + 0.22 * attack * resonance + 0.14 * high[i] * decay
        elif surface == "Gravel":
            value = 0.53 * body[i] + 0.30 * high[i] * decay + 1.1 * crunch[i]
        elif surface == "Grass":
            value = 0.52 * body[i] + 0.40 * (mid[i] - low[i]) * decay + 0.70 * crunch[i]
        elif surface == "Mud":
            squish = math.sin(2 * math.pi * (150 * t - 250 * t * t)) * low[i]
            value = 0.65 * body[i] + 0.75 * (low[i] + squish) * attack * math.exp(-t / 0.08)
        else:
            value = 0.42 * body[i] + 0.53 * (high[i] + mid[i] * 0.5) * attack * math.exp(-t / 0.075) + 0.85 * crunch[i]
        output.append(value * min(1.0, (duration - t) / 0.025))
    max_value = max(abs(v) for v in output)
    gain = min(0.88, max(0.15, peak)) / max(max_value, 0.001)
    pcm = array.array("h", (int(max(-1, min(1, v * gain)) * 32767) for v in output))
    with wave.open(str(path), "wb") as stream:
        stream.setnchannels(1)
        stream.setsampwidth(2)
        stream.setframerate(RATE)
        stream.writeframes(pcm.tobytes())


def configure_audio():
    default = load(SOUND_ROOT + "SC_Character_Step")
    cls = prop(default, "sound_class_object")
    require(cls is not None, "Default footstep is missing its SFX sound class")
    attenuation = create(AUDIO_ROOT + "SA_PlayerFootsteps", ue.SoundAttenuation, ue.SoundAttenuationFactory())
    concurrency = create(AUDIO_ROOT + "SCN_PlayerFootsteps", ue.SoundConcurrency, ue.SoundConcurrencyFactory())
    att = prop(attenuation, "attenuation")
    con = prop(concurrency, "concurrency")
    if APPLY:
        att.set_editor_property("attenuate", True)
        att.set_editor_property("spatialize", True)
        att.set_editor_property("attenuation_shape_extents", ue.Vector(120, 0, 0))
        att.set_editor_property("falloff_distance", 1600.0)
        attenuation.set_editor_property("attenuation", att)
        con.set_editor_property("limit_to_owner", True)
        con.set_editor_property("retrigger_time", 0.10)
        con.set_editor_property("max_count", 4)
        concurrency.set_editor_property("concurrency", con)
        save(attenuation)
        save(concurrency)
    require(prop(att, "spatialize") and prop(att, "attenuate"), "Footsteps must be spatialized")
    require(prop(con, "limit_to_owner") and prop(con, "retrigger_time") > 0.0, "Missing per-player retrigger limit")

    factory = ue.DataAssetFactory()
    factory.set_editor_property("data_asset_class", ue.RPGFootstepAudioData)
    data = create(AUDIO_ROOT + "DA_PlayerFootstepAudio", ue.RPGFootstepAudioData, factory)
    variants = {surface_enum("Stone"): sound_set([default])}
    temp = Path(os.environ["RPG_FOOTSTEP_TEMP"]) if APPLY else None
    boots = [read_boot_take(load(SOUND_ROOT + f"SW_Character_Step{i:02d}"), temp) for i in range(1, 4)] if APPLY else []
    for surface in SURFACES:
        if surface == "Stone":
            continue
        waves = []
        for index in range(1, 4):
            name = f"SW_Footstep_{surface}_{index:02d}"
            path = AUDIO_ROOT + name
            if APPLY and not ASSETS.does_asset_exist(path):
                wav = temp / (name + ".wav")
                make_surface_take(boots[index - 1], surface, index, wav)
                task = ue.AssetImportTask()
                task.set_editor_property("filename", str(wav))
                task.set_editor_property("destination_path", AUDIO_ROOT.rstrip("/"))
                task.set_editor_property("destination_name", name)
                task.set_editor_property("automated", True)
                task.set_editor_property("save", False)
                TOOLS.import_asset_tasks([task])
            sound = load(path)
            set_or_check(sound, "sound_class_object", cls)
            if APPLY:
                sound.set_editor_property("volume", 0.5)
                save(sound)
            require(prop(sound, "duration") > 0.0 and prop(sound, "num_channels") == 1, "Invalid mono wave: " + path)
            waves.append(sound)
        variants[surface_enum(surface)] = sound_set(waves)
    set_or_check(data, "default_sound", default)
    set_or_check(data, "attenuation", attenuation)
    set_or_check(data, "concurrency", concurrency)
    if APPLY:
        data.set_editor_property("surface_sounds", variants)
        save(data)
    saved_sets = prop(data, "surface_sounds")
    for surface, expected in variants.items():
        require(surface in saved_sets and list(prop(saved_sets[surface], "variants")) == list(prop(expected, "variants")),
                "Incorrect surface sample bindings: " + str(surface))
    return data


def configure_surfaces():
    physical = {}
    for name in SURFACES:
        asset = create(PHYS_ROOT + "PM_Footstep_" + name, ue.PhysicalMaterial, ue.PhysicalMaterialFactoryNew())
        if set_or_check(asset, "surface_type", surface_enum(name)):
            save(asset)
        physical[name] = asset
    for path, name in EXISTING_PHYS.items():
        asset = load(path)
        if set_or_check(asset, "surface_type", surface_enum(name)):
            save(asset)
    for path, name in {**MATERIALS, **LAYERS}.items():
        asset = load(path)
        changed = set_or_check(asset, "phys_material", physical[name])
        if isinstance(asset, ue.MaterialInstance):
            # UE 5.8 distinguishes an inherited physical material from an explicit override.
            changed = set_or_check(asset, "override_phys_material", True) or changed
        if changed:
            save(asset)
    for path, phys_path in EXISTING_MATERIALS.items():
        asset = load(path)
        changed = set_or_check(asset, "phys_material", load(phys_path))
        changed = set_or_check(asset, "override_phys_material", True) or changed
        if changed:
            save(asset)
    return {**MATERIALS, **LAYERS, **EXISTING_PHYS,
            **{path: EXISTING_PHYS[phys] for path, phys in EXISTING_MATERIALS.items()}}


def configure_animations(data):
    result = {}
    for name, times in CONTACTS.items():
        animation = load(PLAYER_ROOT + "Manny/Animations/" + name)
        lib = ue.AnimationLibrary
        existing = lib.is_valid_anim_notify_track_name(animation, TRACK)
        if APPLY:
            if existing:
                old = lib.get_animation_notify_events_for_track(animation, TRACK)
                require(all(isinstance(prop(event, "notify"), ue.RPGAnimNotify_Footstep) for event in old),
                        "Refusing to remove unrelated events on " + name)
                lib.remove_animation_notify_events_by_track(animation, TRACK)
            else:
                lib.add_animation_notify_track(animation, TRACK, ue.LinearColor(0.2, 0.8, 0.3, 1.0))
            for foot, time in zip(("foot_l", "foot_r"), times):
                require(0 < time < animation.get_play_length(), "Contact outside animation: " + name)
                notify = lib.add_animation_notify_event(animation, TRACK, time, ue.RPGAnimNotify_Footstep)
                require(notify is not None, "Could not add foot contact: " + name)
                notify.set_editor_property("foot_bone", foot)
                notify.set_editor_property("audio_data", data)
            save(animation)
        events = lib.get_animation_notify_events_for_track(animation, TRACK)
        require(len(events) == 2, "Expected two contacts on " + name)
        found = {}
        for event in events:
            notify = prop(event, "notify")
            require(isinstance(notify, ue.RPGAnimNotify_Footstep) and prop(notify, "audio_data") == data,
                    "Wrong notify class or audio data: " + name)
            found[str(prop(notify, "foot_bone"))] = lib.get_anim_notify_event_trigger_time(event)
        for foot, time in zip(("foot_l", "foot_r"), times):
            require(abs(found[foot] - time) < 0.01, "Incorrect contact time: " + name + " " + foot)
        result[name] = found
    configure_blend_spaces()
    return result


def configure_blend_spaces():
    for name in BLENDS:
        blend = load(PLAYER_ROOT + "Anim/BlendSpace/" + name)
        movement_samples = set()
        for sample in prop(blend, "sample_data"):
            sequence = prop(sample, "animation")
            if "Idle" not in sequence.get_name():
                require(sequence.get_name() in CONTACTS, "Unconfigured movement clip: " + sequence.get_name())
                movement_samples.add(sequence.get_name())
            if name in SINGLE_MOVEMENT_BLENDS:
                # These blends contain one moving clip and an idle. At low analog input the
                # idle has the highest weight, but the moving clip still contributes a gait.
                require(all(isinstance(prop(event, "notify"), ue.RPGAnimNotify_Footstep)
                            for event in ue.AnimationLibrary.get_animation_notify_events(sequence)),
                        "Unrelated notify in a single-movement blend: " + sequence.get_name())
        mode = ue.NotifyTriggerMode.HIGHEST_WEIGHTED_ANIMATION
        if name in SINGLE_MOVEMENT_BLENDS:
            require(len(movement_samples) == 1, "Expected one movement clip: " + name)
            mode = ue.NotifyTriggerMode.ALL_ANIMATIONS
        if set_or_check(blend, "notify_trigger_mode", mode):
            save(blend)


def main():
    data = configure_audio()
    surfaces = configure_surfaces()
    contacts = configure_animations(data)
    proof = {"applied": APPLY, "audio_data": data.get_path_name(), "surface_assets": surfaces,
             "contacts": contacts, "blend_spaces": list(BLENDS), "surface_count": len(SURFACES)}
    if os.environ.get("RPG_FOOTSTEP_PROOF"):
        Path(os.environ["RPG_FOOTSTEP_PROOF"]).write_text(json.dumps(proof, indent=2), encoding="utf-8")
    ue.log("PLAYER_FOOTSTEPS_COMPLETE " + str(len(contacts)) + " clips, " + str(len(surfaces)) + " surface bindings")


if __name__ == "__main__":
    main()
