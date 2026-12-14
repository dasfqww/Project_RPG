"""Author the public staff on a physical private copy and check equipment on reload.

Set RPG_PACK_PRIVATE_ROOT and run RPG_PACK_STAGE=meshes, then equipment once
the local idle has been retargeted. Use upgrade on a stage-one copy.
The default stage only verifies assets.
"""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from BindBowLocomotionProfile import public_dependencies
from BindElementalistLocomotion import CHILD
from ConfigureBowBasicShot import ACTION, INPUT_ROOT, JUMP_ACTION, LOCK_ABILITY, mappings, weapon_mappings
from ConfigureBowEquipment import make_tag
from ConfigureBowVisuals import Facets
from ConfigureCommonLocomotionPack import ASSETS, load, prop, require, sample_pose, save
from ConfigureSpearShieldEquipment import BACK, PLAYER_MESH, create, guard, import_mesh, palm, relative, spindle

ART = "/Game/Items/Weapons/Elementalist"
STAFF = ART + "/SM_TrainingStaff"
AMBER = ART + "/M_SolarAmber"
ACTOR = "/Game/Blueprints/Weapon/BP_PlayerStaff"
ITEM = "/Game/Blueprints/GameData/Item/Weapons/DA_Item_TrainingStaff"
TAG = "GameItem.Equipment.Weapon.Staff"
CONTEXT = INPUT_ROOT + "/IMC_Staff"
ABILITY = "/Script/Project_RPG.RPGFireBoltAbility"
GAIT = "/Game/LocalRPGAnimations/Elementalist/A_Elementalist"
CAST = "/Game/LocalRPGAnimations/Elementalist/Attack/A_FireBolt"
DAMAGE = 25.
CONFIG = INPUT_ROOT + "/DA_InputConfig"
SKILLS = {"FrostWave": "RightMouseButton", "FireZone": "X", "IceSpear": "LeftShift"}
ACTIONS = {name: INPUT_ROOT + "/IA_" + name for name in SKILLS}
PROFILE = "/Game/LocalRPGAnimations/Elementalist/Actions/DA_ElementalistActions.DA_ElementalistActions"
GRANTS = [("InputTag.LightAttack.GreatSword", ABILITY), ("InputTag.Toggleable.TargetLock", LOCK_ABILITY)]
GRANTS.extend(("InputTag." + name, "/Script/Project_RPG.RPG" + name + "Ability") for name in SKILLS)


def material():
    mat = create(AMBER, ue.Material, ue.MaterialFactoryNew())
    edit = ue.MaterialEditingLibrary

    def node(cls, x, y, **settings):
        expression = edit.create_material_expression(mat, cls, x, y)
        for key, value in settings.items():
            expression.set_editor_property(key, value)
        return expression

    def wire(source, target, pin):
        require(edit.connect_material_expressions(source, "", target, pin), "Material input " + pin)

    uv = node(ue.MaterialExpressionTextureCoordinate, -800, 0)
    # U selects indigo lacquer or gold. V lights only the crystal and inlaid bands.
    mix = node(ue.MaterialExpressionLinearInterpolate, -180, 0)
    glow = node(ue.MaterialExpressionMultiply, -180, 340)
    for channel, target, pin, y in (("r", mix, "Alpha", 50), ("g", glow, "B", 410)):
        mask = node(ue.MaterialExpressionComponentMask, -500, y, r=channel == "r", g=channel == "g", b=False, a=False)
        wire(uv, mask, "")
        wire(mask, target, pin)
    for target, pin, rgb, y in ((mix, "A", (.022, .014, .082), -250),
                                (mix, "B", (.89, .49, .13), -100), (glow, "A", (4., .72, .04), 240)):
        wire(node(ue.MaterialExpressionConstant3Vector, -500, y, constant=ue.LinearColor(*rgb, 1)), target, pin)
    for data, output in ((mix, ue.MaterialProperty.MP_BASE_COLOR), (glow, ue.MaterialProperty.MP_EMISSIVE_COLOR),
                         (node(ue.MaterialExpressionConstant, -180, 140, r=.33), ue.MaterialProperty.MP_ROUGHNESS),
                         (node(ue.MaterialExpressionConstant, -180, 220, r=.55), ue.MaterialProperty.MP_METALLIC)):
        require(edit.connect_material_property(data, "", output), "Missing staff shader input")
    save(mat)
    return mat


def meshes():
    root = guard(STAFF, AMBER, root_env="RPG_PACK_PRIVATE_ROOT")
    art = Facets()
    ink, gold, fire = (.01, .99), (.99, .99), (.96, .01)
    spindle(art, [(-125, 1.6), (-114, 2.), (-16, 1.55), (10, 1.55), (25, 2.6)], ink)
    spindle(art, [(-131, .6), (-125, 3.2), (-120, 2.1)], gold)
    for z in (-118, -81, -77, -14, 9, 14, 20):
        spindle(art, [(z, 2.45), (z+1.6, 2.55)], gold)
    spindle(art, [(23, 2.7), (28, 5.), (31, 3.1)], gold)
    for z in (-123, 17, 27):
        r = 5.1 if z == 27 else 2.7
        spindle(art, [(z, r), (z+.7, r)], fire)
    crown = len(art.vertices)
    # A split gilded halo around a suspended, faceted sunstone.
    for side in (-1, 1):
        for points, width, color in (
                ([(0, 48), (4, 44), (12, 53), (9, 56)], 1.65, gold),
                ([(9, 54), (12, 52), (14, 62), (10, 61)], 1.6, ink),
                ([(10, 60), (14, 61), (7, 71)], 1.5, gold)):
            art.panel([(x * side, z) for x, z in points], width, color)
        art.crystal((12*side, 0, 55), (12*side, 0, 61), (12*side, 0, 58), (1.6, 0, 0), (0, 2.4, 0), fire)
    art.crystal((0, 0, 50), (0, 0, 74), (0, 0, 61), (6.5, 0, 0), (0, 5.5, 0), fire, 8)
    art.vertices[crown:] = [(x, y, z - 19) for x, y, z in art.vertices[crown:]]
    import_mesh(root, STAFF, art, material())


def check_mesh():
    staff, mat = load(STAFF), load(AMBER)
    size = staff.get_bounding_box().max - staff.get_bounding_box().min
    require(staff.get_material(0) == mat and 185 < size.z < 187 and size.x > size.y > 8, "Staff scale or material")
    for output in (ue.MaterialProperty.MP_BASE_COLOR, ue.MaterialProperty.MP_EMISSIVE_COLOR,
                   ue.MaterialProperty.MP_ROUGHNESS, ue.MaterialProperty.MP_METALLIC):
        require(ue.MaterialEditingLibrary.get_material_property_input_node(mat, output), "Missing material property")


def set_offsets(actor):
    pose = sample_pose(load(GAIT + "Idle"), 0.)
    right = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_r", ue.AnimPoseSpaces.WORLD)
    actor.set_editor_property("drawn_presentation_offset", relative(right, palm(pose, "r"), ue.Rotator()))
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    preview = actors.spawn_actor_from_class(ue.SkeletalMeshActor, ue.Vector(), ue.Rotator(), transient=True)
    require(preview, "Missing equipment preview")
    try:
        mesh = prop(preview, "skeletal_mesh_component")
        mesh.set_skeletal_mesh_asset(load(PLAYER_MESH))
        require(mesh.does_socket_exist(BACK), "Missing stow socket")
        space = ue.RelativeTransformSpace.RTS_COMPONENT
        back = mesh.get_socket_transform(BACK, space)
        spine = mesh.get_socket_transform("spine_03", space).translation
        require(spine.z > 30., "Missing player reference pose")
        stow = relative(back, spine + ue.Vector(-13, -19, 23), ue.Rotator(pitch=24))
        actor.set_editor_property("stowed_presentation_offset", stow)
    finally:
        actors.destroy_actor(preview)


def rows(basic=False):
    actions = {load(ACTION), load(INPUT_ROOT + "/Actions/IA_TargetLock")}
    if not basic:
        actions.add(load(JUMP_ACTION))
    result = [row for row in weapon_mappings() if prop(row, "action") in actions]
    if basic:
        return result
    used = {prop(row, "key").export_text() for row in result}
    for context in ("IMC_Default", "IMC_TargetLock"):
        used.update(prop(row, "key").export_text() for row in mappings(load(INPUT_ROOT + "/" + context)))
    for name, key_name in SKILLS.items():
        key = ue.Key()
        require(key.import_text(key_name) and key.export_text() not in used, "Conflicting key " + key_name)
        used.add(key.export_text())
        row = ue.EnhancedActionKeyMapping()
        row.set_editor_property("action", load(ACTIONS[name]))
        row.set_editor_property("key", key)
        result.append(row)
    return result


def register_actions():
    config = load(CONFIG)
    entries = list(prop(config, "ability_input_actions"))
    changed = False
    for name, path in ACTIONS.items():
        tag = "InputTag." + name
        matches = [e for e in entries if prop(e, "input_tag").export_text() == make_tag(tag).export_text()]
        if matches or ASSETS.does_asset_exist(path):
            require(len(matches) == 1 and prop(matches[0], "input_action") == load(path), "Existing binding " + name)
            continue
        factory = ue.InputAction_Factory()
        factory.set_editor_property("input_action_class", ue.InputAction)
        action = create(path, ue.InputAction, factory)
        save(action)
        entry = ue.WarriorInputActionConfig()
        require(entry.import_text(f'(InputTag=(TagName="{tag}"),InputAction="{action.get_path_name()}",'
                                  'bShowInInputOptionMenu=False)'), "Cannot register " + name)
        entries.append(entry)
        changed = True
    if changed:
        config.set_editor_property("ability_input_actions", entries)
        save(config)


def bind(bp, context, upgrade):
    root = guard(root_env="RPG_PACK_PRIVATE_ROOT")
    for path in (ACTOR, CONTEXT, CONFIG, *ACTIONS.values()):
        output = root / "Content" / (path[6:] + ".uasset")
        require(output.resolve() == output, "Refusing linked output " + path)
    actor = ue.get_default_object(bp.generated_class())
    data = prop(actor, "player_weapon_data")
    if upgrade:
        require(prop(data, "weapon_input_mapping_context") == context and not prop(actor, "OptionalActionProfilePath")
                and [prop(g, "ability_to_grant").get_path_name() for g in prop(data, "default_weapon_abilities")]
                == [ABILITY, LOCK_ABILITY] and sorted(m.export_text() for m in mappings(context))
                == sorted(m.export_text() for m in rows(True)), "Expected stage-one staff")
    register_actions()
    actor.set_editor_property("OptionalActionProfilePath", PROFILE)
    grants = []
    for tag, path in GRANTS:
        grant = ue.RPGPlayerAbilitySet()
        cls = ue.load_class(None, path)
        require(cls and grant.import_text(f'(InputTag=(TagName="{tag}"),AbilityToGrant="{path}")')
                and prop(grant, "ability_to_grant") == cls, "Missing staff ability " + path)
        grants.append(grant)
    data.set_editor_property("default_weapon_abilities", grants)
    actor.set_editor_property("player_weapon_data", data)
    group = prop(context, "default_key_mappings")
    group.set_editor_property("mappings", rows())
    context.set_editor_property("default_key_mappings", group)
    save(context)
    save(bp)


def equipment():
    guard(ACTOR, ITEM, CONTEXT, root_env="RPG_PACK_PRIVATE_ROOT")
    context = ASSETS.duplicate_asset(INPUT_ROOT + "/IMC_GreatSword", CONTEXT)
    context.set_editor_property("mapping_profile_overrides", {})

    factory = ue.BlueprintFactory()
    factory.set_editor_property("parent_class", ue.RPGPlayerWeapon.static_class())
    bp = create(ACTOR, ue.Blueprint, factory)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    actor = ue.get_default_object(bp.generated_class())
    prop(actor, "weapon_mesh").set_static_mesh(load(STAFF))
    for name in ("weapon_mesh", "weapon_collision_box"):
        part = prop(actor, name)
        part.set_collision_profile_name("NoCollision")
        part.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
    actor.set_editor_property("weapon_type", ue.RPGGladiatorWeaponType.STAFF)
    actor.set_editor_property("weapon_hand_type", ue.WeaponHandType.TWO_HAND)
    actor.set_editor_property("drawn_presentation_socket", "hand_r")
    actor.set_editor_property("stowed_presentation_socket", BACK)
    actor.set_editor_property("use_legacy_stow_montage", False)
    set_offsets(actor)
    data = prop(actor, "player_weapon_data")
    data.set_editor_property("weapon_anim_layer_to_link", load(CHILD).generated_class())
    data.set_editor_property("weapon_input_mapping_context", context)
    damage = prop(data, "weapon_base_damage")
    damage.set_editor_property("value", DAMAGE)
    data.set_editor_property("weapon_base_damage", damage)
    actor.set_editor_property("player_weapon_data", data)
    bind(bp, context, False)

    item = create(ITEM, ue.RPGItemDefinition, ue.DataAssetFactory())
    item.set_editor_property("item_tag", make_tag(TAG))
    item.set_editor_property("item_category", ue.ItemCategory.EQUIP)
    item.set_editor_property("display_name", ue.Text("Training Staff"))
    fragment = ue.new_object(ue.RPGItemEquipmentDefinitionFragment, outer=item, name="Equipment")
    fragment.set_editor_property("compatible_slots", [ue.EquipmentSlotType.WEAPON_PRIMARY_R, ue.EquipmentSlotType.WEAPON_SECONDARY_R])
    fragment.set_editor_property("weapon_type", ue.RPGGladiatorWeaponType.STAFF)
    fragment.set_editor_property("weapon_hand_type", ue.WeaponHandType.TWO_HAND)
    fragment.set_editor_property("equipped_actor_class", bp.generated_class())
    fragment.set_editor_property("attach_socket", BACK)
    item.set_editor_property("fragments", [fragment])
    save(item)


def verify():
    bp, item, context = load(ACTOR), load(ITEM), load(CONTEXT)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    actor = ue.get_default_object(bp.generated_class())
    data = prop(actor, "player_weapon_data")
    require(prop(bp, "status") == ue.BlueprintStatus.BS_UP_TO_DATE and bp.get_blueprint_parent_class() == ue.RPGPlayerWeapon.static_class()
            and prop(actor, "weapon_type") == ue.RPGGladiatorWeaponType.STAFF
            and prop(actor, "weapon_hand_type") == ue.WeaponHandType.TWO_HAND, "Wrong staff actor")
    require(str(prop(actor, "drawn_presentation_socket")) == "hand_r" and str(prop(actor, "stowed_presentation_socket")) == BACK
            and not prop(actor, "use_legacy_stow_montage") and prop(prop(actor, "weapon_mesh"), "static_mesh") == load(STAFF),
            "Wrong staff presentation")
    require(prop(data, "weapon_anim_layer_to_link") == load(CHILD).generated_class()
            and prop(data, "weapon_input_mapping_context") == context
            and abs(prop(prop(data, "weapon_base_damage"), "value") - DAMAGE) < .001, "Wrong staff data")
    require(prop(actor, "OptionalActionProfilePath") == PROFILE
            and [(prop(g, "input_tag").export_text(), prop(g, "ability_to_grant").get_path_name())
                 for g in prop(data, "default_weapon_abilities")] == [(make_tag(t).export_text(), p) for t, p in GRANTS]
            and sorted(m.export_text() for m in mappings(context)) == sorted(m.export_text() for m in rows()),
            "Wrong staff grants or bindings")
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    entries = prop(load(CONFIG), "ability_input_actions")
    for name, path in ACTIONS.items():
        entry, = [e for e in entries if prop(e, "input_tag").export_text() == make_tag("InputTag." + name).export_text()]
        require(prop(entry, "input_action") == load(path), "Wrong action " + name)
    packages = (STAFF, AMBER, ACTOR, ITEM, CONTEXT, CONFIG, *ACTIONS.values())
    registry.scan_paths_synchronous(sorted({path.rsplit("/", 1)[0] for path in packages}), True)
    for package in packages:
        require(not any(p.startswith(("/Game/LocalRPGAnimations", "/Game/Characters/Animations/Packs/RPG_Animations_Pack"))
                        for p in public_dependencies(package)), "Private package dependency: " + package)
    settings = ue.ValidateAssetsSettings()
    settings.set_editor_property("validation_usecase", ue.DataValidationUsecase.SCRIPT)
    settings.set_editor_property("show_if_no_failures", False)
    asset = registry.get_asset_by_object_path(item.get_path_name())
    issues, validation = ue.get_editor_subsystem(ue.EditorValidatorSubsystem).validate_assets_with_settings([asset], settings)
    require(not issues and prop(validation, "num_valid") == 1, "Invalid training staff definition")

    offset = prop(actor, "drawn_presentation_offset")
    errors = {}
    for path in [GAIT + name for name in ("Idle", "Walk", "Run", "Sprint")] + [CAST]:
        if not ASSETS.does_asset_exist(path):
            continue
        clip = load(path)
        error = 0.
        for i in range(21):
            pose = sample_pose(clip, clip.get_play_length() * i / 20)
            hand = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_r", ue.AnimPoseSpaces.WORLD)
            pivot = ue.MathLibrary.transform_location(hand, offset.translation)
            error = max(error, (pivot - palm(pose, "r")).length())
        errors[path] = error
        require(error < 1., "Right palm slipped: " + path + " " + str(error))
    return dict(packages=packages, grip_errors_cm=errors)


if __name__ == "__main__":
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    if stage == "meshes":
        meshes()
    check_mesh()
    if stage != "meshes":
        if stage == "equipment":
            equipment()
        elif stage == "upgrade":
            bind(load(ACTOR), load(CONTEXT), True)
        report = verify()
        if os.environ.get("RPG_PACK_PROOF"):
            Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("RPG_ELEMENTALIST_EQUIPMENT_COMPLETE")
