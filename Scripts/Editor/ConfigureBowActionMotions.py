"""Author optional Bow action assets from the installed pack. Default is read-only verification."""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import ASSETS, PLAYER_SKELETON, get_position, load, prop, require, retarget_sequences, sample_pose, save
from ConfigureBowBasicShot import guard, slot_name
from ConfigureBowRetreatShot import create_asset, data_asset, no_overwrite

ROOT = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/Bow/"
DEST = "/Game/LocalRPGAnimations/Bow/Actions"
JUMPS = {
    "A_BowJumpStart": "Jump/InPlace/AS_Bow_Jump_Start_InPlace",
    "A_BowJumpStartMoving": "Jump/InPlace/AS_Bow_Jump_Start_F_InPlace",
    "A_BowJumpAir": "Jump/AS_Bow_Jump_Air_Loop",
    "A_BowLandIdle": "Jump/InPlace/AS_Bow_Jump_End_1_InPlace",
    "A_BowLandWalk": "Jump/InPlace/AS_Bow_Jump_End_Walk_InPlace",
    "A_BowLandRun": "Jump/InPlace/AS_Bow_Jump_End_Run_InPlace",
}
CARRY = "Weapon_Change/AS_Bow_Change_To_Bow_1"
ROLL = "Roll/Base/InPlace/AS_Bow_Roll_F_InPlace"
BASE_MONTAGE = "/Game/Blueprints/Character/Player/Anim/Montage/AM_Roll"
BASE_SEQUENCE = "/Game/Blueprints/Character/Player/Manny/Animations/Frank_RPG_GreatSword_Evade_F"


def path(name):
    return DEST + "/" + name


def create_carry_montage(name, sequence, destination=DEST):
    factory = ue.AnimMontageFactory()
    factory.set_editor_property("source_animation", sequence)
    factory.set_editor_property("target_skeleton", prop(sequence, "skeleton"))
    montage = create_asset(destination + "/" + name, ue.AnimMontage, factory)
    tracks = list(prop(montage, "slot_anim_tracks"))
    tracks[0].set_editor_property("slot_name", slot_name())
    montage.set_editor_property("slot_anim_tracks", tracks)
    save(montage)


def replace_roll_pose(sequence, body):
    # Keep all original root keys, sample rate, duration, curves and gameplay notifies.
    # Sample the Bow roll at the existing game clock and replace only non-root bone tracks.
    model = prop(sequence, "data_model_interface")
    frames = model.get_number_of_frames()
    poses = [sample_pose(body, body.get_play_length() * i / frames) for i in range(frames + 1)]
    controller = prop(sequence, "controller")
    bones = ue.AnimationLibrary.get_animation_track_names(sequence)
    require("root" in [str(b) for b in bones] and len(bones) > 30, "Wrong original roll skeleton")
    for bone in bones:
        if str(bone) == "root":
            continue
        transforms = [ue.AnimPoseExtensions.get_bone_pose(pose, bone, ue.AnimPoseSpaces.LOCAL) for pose in poses]
        require(controller.set_bone_track_keys(bone, [t.translation for t in transforms],
                [t.rotation for t in transforms], [t.scale3d for t in transforms], False), "Cannot set " + str(bone))
    save(sequence)


def clips():
    sources = dict(JUMPS, A_BowCarry=CARRY, A_BowRollBody=ROLL)
    outputs = list(sources) + ["A_BowRoll", "A_BowDraw", "AM_BowRoll", "AM_BowDraw", "AM_BowStow"]
    no_overwrite(*(path(k) for k in outputs))
    sequences = retarget_sequences(sources, DEST, source_root=ROOT)
    for sequence in sequences.values():
        save(sequence)
    # The selected one-second sequence reaches the back at its midpoint. Its
    # outbound half stows the bow; its return half draws it into the left hand.
    stow = sequences["A_BowCarry"]
    draw = ASSETS.duplicate_asset(path("A_BowCarry"), path("A_BowDraw"))
    frames = prop(stow, "data_model_interface").get_number_of_frames()
    split = frames // 2
    draw_poses = [sample_pose(stow, stow.get_play_length() * i / frames) for i in range(split, frames + 1)]
    for seq, start, end in ((draw, 0, split), (stow, split, frames)):
        prop(seq, "controller").resize_number_of_frames(ue.FrameNumber(frames - (end - start)),
            ue.FrameNumber(start), ue.FrameNumber(end), False)
        save(seq)
    # Model resize adjusts the duration but retains the first bone samples. Set the
    # return segment explicitly so the first draw pose matches the final stow pose.
    for bone in ue.AnimationLibrary.get_animation_track_names(draw):
        transforms = [ue.AnimPoseExtensions.get_bone_pose(pose, bone, ue.AnimPoseSpaces.LOCAL) for pose in draw_poses]
        require(prop(draw, "controller").set_bone_track_keys(bone, [t.translation for t in transforms],
                [t.rotation for t in transforms], [t.scale3d for t in transforms], False), "Cannot trim " + str(bone))
    save(draw)
    create_carry_montage("AM_BowDraw", draw)
    create_carry_montage("AM_BowStow", stow)
    rollout = ASSETS.duplicate_asset(BASE_SEQUENCE, path("A_BowRoll"))
    replace_roll_pose(rollout, sequences["A_BowRollBody"])
    montage = ASSETS.duplicate_asset(BASE_MONTAGE, path("AM_BowRoll"))
    tracks = list(prop(montage, "slot_anim_tracks"))
    old = tracks[0].export_text()
    old_ref = load(BASE_SEQUENCE).get_path_name()
    require(old_ref in old, "Original roll segment changed")
    tracks[0].import_text(old.replace(old_ref, rollout.get_path_name()))
    montage.set_editor_property("slot_anim_tracks", tracks)
    save(montage)
    return verify_clips()


def verify_clips():
    lengths = {}
    for name in list(JUMPS) + ["A_BowCarry", "A_BowDraw", "A_BowRollBody"]:
        clip = load(path(name))
        require(prop(clip, "skeleton") == load(PLAYER_SKELETON) and not prop(clip, "enable_root_motion")
                and prop(clip, "force_root_lock") and clip.get_play_length() > .1, "Invalid visual clip " + name)
        require(not ue.AnimationLibrary.get_animation_notify_events(clip), "Unexpected gameplay events " + name)
        lengths[name] = clip.get_play_length()
    stow, draw = load(path("A_BowCarry")), load(path("A_BowDraw"))
    hand = lambda clip,t: get_position(sample_pose(clip, clip.get_play_length() * t), "hand_l")
    require((hand(stow, 0) - hand(stow, 1)).length() > 35 and (hand(draw, 0) - hand(stow, 1)).length() < 2
            and (hand(draw, 1) - hand(stow, 0)).length() < 2, "Carry segments must meet at the shoulder and grip")
    roll, ev = verify_roll(path("AM_BowRoll"), path("A_BowRoll"))
    for name in ("AM_BowDraw","AM_BowStow"):
        m = load(path(name))
        require(prop(prop(m,"slot_anim_tracks")[0],"slot_name") == slot_name() and .3 <= m.get_play_length() <= .7,
                "Wrong carry segment " + name)
    return {"durations": lengths, "roll_seconds": roll.get_play_length(), "roll_notifies": len(ev(roll))}


def verify_roll(montage, sequence):
    roll, base = load(montage), load(BASE_MONTAGE)
    require(abs(roll.get_play_length() - base.get_play_length()) < .001 and
            prop(roll, "slot_anim_tracks")[0].export_text().find(sequence + "." + sequence.rsplit("/", 1)[1]) >= 0,
            "Original roll clock or replacement segment lost")
    ev = ue.AnimationLibrary.get_animation_notify_events
    signature = lambda m: [(str(prop(n,"notify_name")), ue.AnimationLibrary.get_anim_notify_event_trigger_time(n),
                             ue.AnimationLibrary.get_anim_notify_event_duration(n)) for n in ev(m)]
    require(signature(base) == signature(roll), "Original roll windows changed")
    reference, alternate = load(BASE_SEQUENCE), load(sequence)
    for i in range(21):
        t = reference.get_play_length() * i / 20
        require((get_position(sample_pose(alternate,t), "root") - get_position(sample_pose(reference,t), "root")).length() < .01,
                "Changed roll displacement")
    return roll, ev


PROFILE = path("DA_BowActions")
BOW = "/Game/Blueprints/Weapon/BP_PlayerBow"
ROLL_BP = "/Game/Blueprints/Character/Player/Abilities/GA_Player_Roll"
ROLL_FN = "/Script/Project_RPG.RPGPlayerGameplayAbility.ResolveWeaponRollMontage"


def configure_profile():
    verify_clips()
    no_overwrite(PROFILE)
    profile_class = ue.load_class(None, "/Script/Project_RPG.RPGWeaponActionProfile")
    require(profile_class, "Missing native weapon actions")
    profile = data_asset(PROFILE, profile_class)
    for property_name, montage in (("draw","AM_BowDraw"), ("stow","AM_BowStow"), ("roll","AM_BowRoll")):
        profile.set_editor_property(property_name, load(path(montage)))
    profile.set_editor_property("JumpClips", [load(path(n)) for n in JUMPS])
    save(profile)
    return {"profile": profile.get_path_name()}


def roll_nodes(bp):
    editors = [ue.BlueprintGraphEditor.get_graph_editor(g) for g in ue.BlueprintEditorLibrary.list_graphs(bp)]
    ed = next(e for e in editors if e.find_event_node("K2_ActivateAbility"))
    nodes = {node.get_name(): node for node in ed.list_all_nodes()}
    return ed, nodes["K2Node_LatentAbilityCall_0"].find_input_pin("MontageToPlay")


def insert_jump_branch(root):
    import BindBowLocomotionProfile as layer
    before = layer.graph(root)
    require(not layer.strip_weapon_jump(before)[1], "Bow jump graph already configured")
    fallback = next(s.get_editor_property("animation") for s in prop(load(layer.FALLBACK), "sample_data")
                    if abs(s.get_editor_property("sample_value").x) < .01)
    require(ue.Project_RPGEditorUtilities.add_bow_weapon_jump_pose(root, fallback), "Could not insert bow jump node")
    middle = layer.graph(root)
    ed = layer.layer_editor(root)
    nodes = {n.get_name(): n for n in ed.list_all_nodes()}
    additions = set(middle) - set(before)
    select, = [nodes[n] for n in additions if middle[n]["class"] == "AnimGraphNode_BlendListByBool"]
    evaluator, = [nodes[n] for n in additions if middle[n]["class"] == "AnimGraphNode_SequenceEvaluator"]
    for var, node, target in (("bUseWeaponJumpPose", select, "bActiveValue"), ("WeaponJumpTime", evaluator, "ExplicitTime"),
                              ("WeaponJumpAnimation", evaluator, "Sequence")):
        getter = ed.add_get_member_variable_node(var)
        require(getter and getter.find_output_pin(var).try_create_connection(node.find_input_pin(target)), "Cannot bind " + var)
    require(layer.strip_weapon_jump(layer.graph(root))[0] == before, "Original Bow gait graph changed")


def bind():
    import BindBowLocomotionProfile as layer
    guard(layer.BOW_ROOT, layer.BOW_CHILD, BOW, ROLL_BP)
    profile, bow = load(PROFILE), load(BOW)
    root, child, roll = load(layer.BOW_ROOT), load(layer.BOW_CHILD), load(ROLL_BP)
    insert_jump_branch(root)
    ed, target = roll_nodes(roll)
    require(not target.list_connected_pins() and target.get_pin_value() == load(BASE_MONTAGE).get_path_name(), "Roll graph changed")
    resolver = ed.add_call_function_node(ROLL_FN)
    fallback = resolver.find_input_pin("Fallback")
    fallback.set_pin_value(target.get_pin_value())
    require(fallback.get_pin_value() == target.get_pin_value()
            and resolver.find_output_pin("ReturnValue").try_create_connection(target), "Cannot bind Roll resolver")
    for bp in (root, child, roll, bow):
        layer.compile_bp(bp)
    ue.get_default_object(bow.generated_class()).set_editor_property("OptionalActionProfilePath", profile.get_path_name())
    for bp in (root, child, roll, bow):
        save(bp)
    return verify()


def verify():
    import BindBowLocomotionProfile as layer
    import BindBowDirectionalLocomotion as directional
    summary = verify_clips()
    profile = load(PROFILE)
    require([x.get_name() for x in prop(profile,"JumpClips")] == list(JUMPS), "Incorrect jump phase order")
    for k, n in (("draw","AM_BowDraw"),("stow","AM_BowStow"),("roll","AM_BowRoll")):
        require(prop(profile,k) == load(path(n)), "Missing action " + k)
    require(prop(ue.get_default_object(load(BOW).generated_class()), "OptionalActionProfilePath") == profile.get_path_name(),
            "Bow class missing action profile")
    require(layer.strip_weapon_jump(layer.graph(load(layer.BOW_ROOT)))[1], "Bow jump graph missing")
    directional.verify()
    ed, target = roll_nodes(load(ROLL_BP))
    source, = target.list_connected_pins()
    resolver = source.get_owning_node()
    require(str(resolver.get_node_title()).replace(" ", "").startswith("ResolveWeaponRollMontage")
            and resolver.find_input_pin("Fallback").get_pin_value() == load(BASE_MONTAGE).get_path_name(), "Invalid Roll override")
    for bp in (BOW, ROLL_BP, layer.BOW_ROOT, layer.BOW_CHILD):
        require(not any(p.startswith(("/Game/LocalRPGAnimations","/Game/Characters/Animations/Packs/RPG_Animations_Pack"))
                        for p in layer.public_dependencies(bp)), "Public BP acquired local pack dependency")
    return dict(summary, roll_bound=True, bow_profile=profile.get_path_name(), bow_jump=True)


def main():
    stage = os.environ.get("RPG_BOW_ACTION_STAGE", "verify")
    if stage == "clips":
        data = clips()
    elif stage == "profile":
        data = configure_profile()
    elif stage == "bind":
        data = bind()
    elif stage == "verify":
        data = verify()
    else:
        raise ValueError(stage)
    proof = os.environ.get("RPG_BOW_ACTION_PROOF")
    if proof:
        Path(proof).write_text(json.dumps(data,indent=2),encoding="utf-8")
    ue.log("RPG_BOW_ACTION_COMPLETE " + stage)


if __name__ == "__main__":
    main()
