"""Upgrade the existing local Bow basic shot to the shared upper-body slot.

This is a game animation/presentation change only. The release cue, sequence,
GAS and gameplay hit rules are not retimed. The shared ABP and sword are read
only. Explicit physical private project required for authoring; default verify.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
import ConfigureBowBasicShot as shot
from ConfigureCommonLocomotionPack import ASSETS, load, prop, require, save

ABP = "/Game/Blueprints/Character/Player/Anim/ABP_Player"
GLOW = "/Game/Effects/Bow/M_BowShotGlow"
UPPER = "UpperBodySlot"
LOWER = "FullBodySlot"


def graph_contract():
    bp = load(ABP)
    graphs = [g for g in ue.BlueprintEditorLibrary.list_graphs(bp) if g.get_name() == "AnimGraph"]
    require(len(graphs) == 1, "Existing shared animation graph changed")
    editor = ue.BlueprintGraphEditor.get_graph_editor(graphs[0])
    nodes = {n.get_name(): n for n in editor.list_all_nodes()}
    slots = {}
    for n in nodes.values():
        if n.get_class().get_name() == "AnimGraphNode_Slot":
            slots[str(prop(prop(n, "node"), "slot_name"))] = n
    require(UPPER in slots and LOWER in slots, "Shared upper/full-body slots missing")

    def inputs(node, pin):
        p = node.find_input_pin(pin)
        require(p is not None, "Missing existing blend input " + pin)
        return [q.get_owning_node() for q in p.list_connected_pins()]

    upper = slots[UPPER]
    full = slots[LOWER]
    choice = inputs(full, "Source")
    require(len(choice) == 1 and choice[0].get_class().get_name() == "AnimGraphNode_BlendListByBool",
            "Shared motion choice changed")
    active = inputs(choice[0], "bActiveValue")
    require(len(active) == 1 and "bHasAcceleration" in
            [str(p.get_pin_name()) for p in active[0].list_all_pins()],
            "Expected existing acceleration-driven pose selection")
    layered = inputs(choice[0], "BlendPose_0")
    require(len(layered) == 1 and layered[0].get_class().get_name() == "AnimGraphNode_LayeredBoneBlend",
            "Existing acceleration pose does not preserve locomotion")
    base = inputs(layered[0], "BasePose")
    overlay = inputs(layered[0], "BlendPoses_0")
    require(len(base) == len(overlay) == 1 and all(n.get_class().get_name() == "AnimGraphNode_UseCachedPose"
            for n in base+overlay), "Expected cached locomotion/upper-body pose inputs")
    require("Cached Locomotion" in str(base[0].get_node_title()) and "Cached UpperBody" in str(overlay[0].get_node_title()),
            "Unexpected shared pose cache wiring")
    require(len(inputs(upper, "Source")) == 1
            and "Cached Locomotion" in str(inputs(upper, "Source")[0].get_node_title()),
            "Upper-body slot no longer consumes locomotion")
    return {"main": ABP, "upper_slot": UPPER, "full_slot": LOWER,
            "moving_mask": layered[0].get_name(), "moving_uses_acceleration": True,
            "base_pose": "Cached Locomotion", "overlay_pose": "Cached UpperBody"}


def animation_signature(montage):
    events = ue.AnimationLibrary.get_animation_notify_events(montage)
    require(len(events) == 1, "Unexpected release event count")
    notify = prop(events[0], "notify")
    require(isinstance(notify, ue.AnimNotify_PlayMontageNotify) and
            str(prop(notify, "notify_name")) == shot.RELEASE_NAME, "Wrong release cue")
    tracks = prop(montage, "slot_anim_tracks")
    require(len(tracks) == 1, "Expected one montage track")
    segments = prop(prop(tracks[0], "anim_track"), "anim_segments")
    require(len(segments) == 1 and prop(segments[0], "anim_reference") == shot.verify_clip(),
            "Unexpected basic shot sequence")
    return {"length": montage.get_play_length(), "release": ue.AnimationLibrary.get_anim_notify_event_trigger_time(events[0]),
            "sequence": shot.SEQ, "rate_scale": prop(montage, "rate_scale"),
            "segment": str(segments[0].export_text())}


def upgrade_montage():
    shot.guard(shot.MONTAGE)
    graph_contract()
    montage = load(shot.MONTAGE)
    before = animation_signature(montage)
    tracks = list(prop(montage, "slot_anim_tracks"))
    require(str(prop(tracks[0], "slot_name")) == LOWER,
            "Migration requires the original FullBodySlot montage; otherwise verify")
    tracks[0].set_editor_property("slot_name", shot.slot_name())
    montage.set_editor_property("slot_anim_tracks", tracks)
    require(animation_signature(montage) == before, "Changing the slot altered the motion/release contract")
    save(montage)
    return verify_montage()


def verify_montage():
    result = shot.verify_animation()
    require(result["slot"] == UPPER, "Wrong moving shot slot")
    result["signature"] = animation_signature(load(shot.MONTAGE))
    return result


def make_glow():
    shot.guard(GLOW)
    require(not ASSETS.does_asset_exist(GLOW), "Preserve an existing Bow presentation material")
    folder, name = GLOW.rsplit("/", 1)
    asset = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    require(asset is not None, "Cannot create in-game effect material")
    asset.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    edit = ue.MaterialEditingLibrary
    glow = edit.create_material_expression(asset, ue.MaterialExpressionConstant3Vector, -150, 0)
    glow.set_editor_property("constant", ue.LinearColor(.15, 1.15, 2.4, 1.0))
    require(edit.connect_material_property(glow, "", ue.MaterialProperty.MP_EMISSIVE_COLOR), "No emissive output")
    edit.recompile_material(asset)
    save(asset)
    return verify_glow()


def verify_glow():
    material = load(GLOW)
    require(isinstance(material, ue.Material) and prop(material, "shading_model") == ue.MaterialShadingModel.MSM_UNLIT,
            "Wrong independent game effect material")
    return {"material": GLOW, "unlit_emissive": True}


def main():
    stage = os.environ.get("RPG_BOW_MOVING_STAGE", "verify")
    require(stage in {"author", "verify", "montage", "material"}, "Unknown stage")
    report = {"shared_graph": graph_contract()}
    report["montage"] = upgrade_montage() if stage in {"author", "montage"} else verify_montage()
    if stage != "montage":
        report["glow"] = make_glow() if stage in {"author", "material"} else verify_glow()
    if os.environ.get("RPG_BOW_PROOF"):
        Path(os.environ["RPG_BOW_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_MOVING_SHOT_COMPLETE " + stage)


if __name__ == "__main__":
    main()
