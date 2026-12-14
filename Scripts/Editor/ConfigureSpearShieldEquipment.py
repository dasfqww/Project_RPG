"""Author or verify the knight's public training weapon, shield and equipment definition.

Set RPG_KNIGHT_STAGE to meshes or equipment in a physical RPG_KNIGHT_PRIVATE_ROOT.
The equipment stage samples the locally installed knight idle to place both grips.
The default verify stage reads the public packages and samples any installed gait clips.
"""
import json
import math
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from BindBowLocomotionProfile import public_dependencies
from ConfigureBowEquipment import make_tag
from ConfigureBowVisuals import Facets
from ConfigureCommonLocomotionPack import ASSETS, get_position, load, prop, require, sample_pose, save

ART = "/Game/Items/Weapons/SpearShield"
SPEAR = ART + "/SM_TrainingSpear"
SHIELD = ART + "/SM_TrainingShield"
ENAMEL = ART + "/M_TrainingHeraldry"
ACTOR = "/Game/Blueprints/Weapon/BP_PlayerSpearShield"
ITEM = "/Game/Blueprints/GameData/Item/Weapons/DA_Item_TrainingSpearShield"
LAYER = "/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_SpearShield"
TAG = "GameItem.Equipment.Weapon.SpearShield"
GAIT = "/Game/LocalRPGAnimations/SpearShield/A_SpearShield"
PLAYER_MESH = "/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny"
BACK = "WeaponBackSocket"
BLUE, BRASS, SILVER = (.04, .96), (.78, .96), (.99, .96)


def guard(*packages, root_env="RPG_KNIGHT_PRIVATE_ROOT"):
    value = os.environ.get(root_env)
    root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(value and Path(value).absolute() == root and root.resolve() == root, "Expected private project")
    for package in packages:
        output = root / "Content" / (package.removeprefix("/Game/") + ".uasset")
        require(output.resolve() == output and not output.exists() and not ASSETS.does_asset_exist(package),
                "Expected an unused physical output: " + package)
    return root


def create(package, cls, factory):
    folder, name = package.rsplit("/", 1)
    obj = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory)
    require(obj, "Could not create " + package)
    return obj


def material():
    mat = create(ENAMEL, ue.Material, ue.MaterialFactoryNew())
    edit = ue.MaterialEditingLibrary
    uv = edit.create_material_expression(mat, ue.MaterialExpressionTextureCoordinate, -650, 0)
    mask = edit.create_material_expression(mat, ue.MaterialExpressionComponentMask, -450, 0)
    for channel in "rgba":
        mask.set_editor_property(channel, channel == "r")
    require(edit.connect_material_expressions(uv, "", mask, ""), "Palette coordinate")
    palette = edit.create_material_expression(mat, ue.MaterialExpressionLinearInterpolate, -160, 0)
    for pin, color, y in (("A", (.018, .065, .14), -180), ("B", (.8, .59, .31), -60)):
        node = edit.create_material_expression(mat, ue.MaterialExpressionConstant3Vector, -450, y)
        node.set_editor_property("constant", ue.LinearColor(*color, 1))
        require(edit.connect_material_expressions(node, "", palette, pin), "Palette color " + pin)
    require(edit.connect_material_expressions(mask, "", palette, "Alpha")
            and edit.connect_material_property(palette, "", ue.MaterialProperty.MP_BASE_COLOR), "Enamel color")
    for output, value in ((ue.MaterialProperty.MP_ROUGHNESS, .36), (ue.MaterialProperty.MP_METALLIC, .68)):
        node = edit.create_material_expression(mat, ue.MaterialExpressionConstant, -160, int(460 * value))
        node.set_editor_property("r", value)
        require(edit.connect_material_property(node, "", output), "Enamel finish")
    # These graph inputs serialize in a headless editor. Rendering and cooking compile them on demand.
    save(mat)
    return mat


def spindle(art, rings, band):
    sides = 8
    vertices = [(radius * math.cos(i * math.tau / sides), radius * math.sin(i * math.tau / sides), z)
                for z, radius in rings for i in range(sides)]
    last = len(vertices) - sides
    faces = [tuple(range(sides)), tuple(range(last, last + sides))]
    for ring in range(len(rings) - 1):
        start = ring * sides
        for i in range(sides):
            j = (i + 1) % sides
            faces.append((start + i, start + j, start + sides + j, start + sides + i))
    art.solid(vertices, faces, band)


def spear():
    art = Facets()
    spindle(art, [(-65, 1.1), (-64, 2.1), (79, 1.6)], BLUE)
    for z in (-59, -9, 8, 70, 77):
        spindle(art, [(z, 2.1), (z+2, 2.1)], BRASS)
    art.crystal((0, 0, 77), (0, 0, 109), (0, 0, 88), (4.8, 0, 0), (0, 1.8, 0), SILVER, 4)
    return art


def shield():
    art = Facets()
    outline = [(-21, 15), (-15, 26), (15, 26), (21, 15), (18, -7), (10, -22), (0, -30), (-10, -22), (-18, -7)]
    # Offset the face from the palm pivot. Place the heraldic motif on both faces.
    art.panel(outline, 1.5, BRASS)
    art.panel([(x*.89, z*.89) for x, z in outline], 1.8, BLUE)
    art.panel([(-11, 7), (-8, 12), (0, 4), (0, -5)], 2., BRASS)
    art.panel([(0, 4), (8, 12), (11, 7), (0, -5)], 2., BRASS)
    art.panel([(-5, -4), (0, -9), (5, -4), (0, -18)], 2., SILVER)
    for side in (-1, 1):
        art.crystal((0, 1.9*side, 11), (0, 4.5*side, 11), (0, 2.1*side, 11),
                    (3.6, 0, 0), (0, 0, 4.1), SILVER, 6)
    # Model pivot is the hand contact. A narrow bar spans it behind the shield face.
    art.vertices = [(x, y + 5.5, z) for x, y, z in art.vertices]
    art.panel([(-1.6, -7.), (1.6, -7.), (1.6, 7.), (-1.6, 7.)], 1.45, BLUE)
    for z in (-7, 7):
        art.solid([(x,y,z+dz) for dz in (-1,1) for x,y in ((-2,0),(2,0),(2,5),(-2,5))],
                  [(0,1,2,3),(4,7,6,5),(0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)], BRASS)
    return art


def import_mesh(root, package, art, mat):
    name = package.rsplit("/", 1)[1]
    source = root / "Saved" / (name + ".obj")
    source.parent.mkdir(parents=True, exist_ok=True)
    art.write(source)
    options = ue.FbxImportUI()
    for key, val in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False,
                         mesh_type_to_import=ue.FBXImportType.FBXIT_STATIC_MESH).items():
        options.set_editor_property(key, val)
    prop(options, "static_mesh_import_data").set_editor_property("auto_generate_collision", False)
    task = ue.AssetImportTask()
    for key, val in dict(filename=str(source), destination_path=package.rsplit("/", 1)[0], destination_name=name, automated=True,
                         replace_existing=False, save=False, options=options).items():
        task.set_editor_property(key, val)
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = load(package)
    mesh.set_material(0, mat)
    save(mesh)


def meshes():
    root = guard(SPEAR, SHIELD, ENAMEL)
    mat = material()
    import_mesh(root, SPEAR, spear(), mat)
    import_mesh(root, SHIELD, shield(), mat)


def palm(pose, side):
    return (get_position(pose, "middle_01_" + side) + get_position(pose, "middle_03_" + side)) * .5


def grip_errors(actor, sequence):
    errors = {"r": 0., "l": 0.}
    offsets = {"r": prop(actor, "drawn_presentation_offset"), "l": prop(actor, "shield_drawn_offset")}
    for index in range(21):
        pose = sample_pose(sequence, sequence.get_play_length() * index / 20)
        for side, offset in offsets.items():
            hand = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_" + side, ue.AnimPoseSpaces.WORLD)
            pivot = ue.MathLibrary.transform_location(hand, offset.translation)
            errors[side] = max(errors[side], (pivot - palm(pose, side)).length())
    return errors


def relative(frame, location, rotation):
    return ue.Transform(location=ue.MathLibrary.inverse_transform_location(frame, location),
                        rotation=ue.MathLibrary.inverse_transform_rotation(frame, rotation))


def carry(actor):
    pose = sample_pose(load(GAIT+"Idle"), 0.)
    right = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_r", ue.AnimPoseSpaces.WORLD)
    left = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_l", ue.AnimPoseSpaces.WORLD)
    shaft = get_position(pose, "index_01_r") - get_position(pose, "pinky_01_r")
    spear_rotation = ue.MathLibrary.make_rot_from_z(shaft)
    actor.set_editor_property("drawn_presentation_offset", relative(right, palm(pose, "r"), spear_rotation))
    # The imported face lies on one side of the handle. Manny faces mesh-space +Y.
    shield_bounds = load(SHIELD).get_bounding_box()
    face_yaw = 0. if shield_bounds.max.y > -shield_bounds.min.y else 180.
    actor.set_editor_property("shield_drawn_offset", relative(left, palm(pose, "l"), ue.Rotator(yaw=face_yaw)))
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    preview = actors.spawn_actor_from_class(ue.SkeletalMeshActor, ue.Vector(), ue.Rotator(), transient=True)
    require(preview, "Missing equipment preview actor")
    try:
        mesh = prop(preview, "skeletal_mesh_component")
        mesh.set_skeletal_mesh_asset(load(PLAYER_MESH))
        require(mesh.does_socket_exist(BACK), "Missing stow socket")
        space = ue.RelativeTransformSpace.RTS_COMPONENT
        back = mesh.get_socket_transform(BACK, space)
        spine = mesh.get_socket_transform("spine_03", space).translation
        require(spine.z > 30., "Missing Manny reference pose")
        actor.set_editor_property("stowed_presentation_offset", relative(back, spine + ue.Vector(-7,-18,2), ue.Rotator(roll=-16)))
        actor.set_editor_property("shield_stowed_offset", relative(back, spine + ue.Vector(2,-24,3), ue.Rotator(yaw=face_yaw+180.)))
    finally:
        actors.destroy_actor(preview)


def equipment():
    guard(ACTOR, ITEM)
    factory = ue.BlueprintFactory()
    factory.set_editor_property("parent_class", ue.RPGSpearShieldWeapon.static_class())
    bp = create(ACTOR, ue.Blueprint, factory)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    actor = ue.get_default_object(bp.generated_class())
    for component, mesh in (("weapon_mesh", SPEAR), ("shield_mesh", SHIELD)):
        part = prop(actor, component)
        part.set_static_mesh(load(mesh))
        part.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
    actor.set_editor_property("drawn_presentation_socket", "hand_r")
    actor.set_editor_property("stowed_presentation_socket", BACK)
    actor.set_editor_property("use_legacy_stow_montage", False)
    data = prop(actor, "player_weapon_data")
    data.set_editor_property("weapon_anim_layer_to_link", load(LAYER).generated_class())
    actor.set_editor_property("player_weapon_data", data)
    carry(actor)
    save(bp)
    item = create(ITEM, ue.RPGItemDefinition, ue.DataAssetFactory())
    item.set_editor_property("item_tag", make_tag(TAG))
    item.set_editor_property("item_category", ue.ItemCategory.EQUIP)
    item.set_editor_property("display_name", ue.Text("Training Spear and Shield"))
    fragment = ue.new_object(ue.RPGItemEquipmentDefinitionFragment, outer=item, name="Equipment")
    fragment.set_editor_property("compatible_slots", [ue.EquipmentSlotType.WEAPON_PRIMARY_R, ue.EquipmentSlotType.WEAPON_SECONDARY_R])
    fragment.set_editor_property("weapon_type", prop(actor, "weapon_type"))
    fragment.set_editor_property("weapon_hand_type", ue.WeaponHandType.TWO_HAND)
    fragment.set_editor_property("equipped_actor_class", bp.generated_class())
    fragment.set_editor_property("attach_socket", BACK)
    item.set_editor_property("fragments", [fragment])
    save(item)


def verify():
    bp, item = load(ACTOR), load(ITEM)
    actor = ue.get_default_object(bp.generated_class())
    require(bp.get_blueprint_parent_class() == ue.RPGSpearShieldWeapon.static_class()
            and prop(actor, "weapon_hand_type") == ue.WeaponHandType.TWO_HAND, "Wrong knight weapon")
    require(str(prop(actor, "drawn_presentation_socket")) == "hand_r" and str(prop(actor, "stowed_presentation_socket")) == BACK
            and not prop(actor, "use_legacy_stow_montage"), "Wrong carry policy")
    mat = load(ENAMEL)
    for channel in (ue.MaterialProperty.MP_BASE_COLOR, ue.MaterialProperty.MP_ROUGHNESS, ue.MaterialProperty.MP_METALLIC):
        require(ue.MaterialEditingLibrary.get_material_property_input_node(mat, channel), "Missing enamel material input")
    for component, path in (("weapon_mesh", SPEAR), ("shield_mesh", SHIELD)):
        mesh = load(path)
        require(prop(prop(actor, component), "static_mesh") == mesh and mesh.get_material(0) == mat,
                "Equipment mesh or material binding: " + component)
        require(prop(actor,component).get_collision_enabled() == ue.CollisionEnabled.NO_COLLISION, "Visual mesh collision")
        bounds = mesh.get_bounding_box()
        size = bounds.max - bounds.min
        require(size.z > size.x > size.y > 0, "Unexpected geometry at " + path)
    require(prop(prop(actor, "player_weapon_data"), "weapon_anim_layer_to_link") == load(LAYER).generated_class(),
            "Wrong equipment layer")
    fragment, = prop(item, "fragments")
    reference = prop(fragment, "equipped_actor_class")
    class_path = reference.get_path_name() if isinstance(reference, ue.Object) else str(reference)
    require(prop(item, "item_tag").export_text() == make_tag(TAG).export_text()
            and class_path == bp.generated_class().get_path_name()
            and prop(fragment, "weapon_type") == prop(actor, "weapon_type")
            and prop(fragment, "weapon_hand_type") == ue.WeaponHandType.TWO_HAND
            and set(prop(fragment, "compatible_slots")) == {ue.EquipmentSlotType.WEAPON_PRIMARY_R, ue.EquipmentSlotType.WEAPON_SECONDARY_R}
            and str(prop(fragment, "attach_socket")) == BACK, "Wrong training equipment definition")
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([ART, ACTOR.rsplit("/",1)[0], ITEM.rsplit("/",1)[0]], True)
    for package in (SPEAR, SHIELD, ENAMEL, ACTOR, ITEM):
        require(not any(p.startswith(("/Game/LocalRPGAnimations", "/Game/Characters/Animations/Packs/RPG_Animations_Pack"))
                        for p in public_dependencies(package)), "Private package dependency: " + package)
    settings = ue.ValidateAssetsSettings()
    settings.set_editor_property("validation_usecase", ue.DataValidationUsecase.SCRIPT)
    settings.set_editor_property("show_if_no_failures", False)
    asset = registry.get_asset_by_object_path(item.get_path_name())
    issues, validation = ue.get_editor_subsystem(ue.EditorValidatorSubsystem).validate_assets_with_settings([asset], settings)
    require(not issues and prop(validation, "num_valid") == 1, "Invalid training equipment definition")
    errors = {}
    for gait in ("Idle", "Walk", "Run", "Sprint"):
        if ASSETS.does_asset_exist(GAIT+gait):
            for side, cm in grip_errors(actor, load(GAIT+gait)).items():
                errors[gait+"_"+side] = cm
    require(all(cm < 4. for cm in errors.values()), "Gait grip lost hand contact")
    return dict(actor=ACTOR, item=ITEM, linked_layer=LAYER, max_contact_error_cm=errors)


if __name__ == "__main__":
    stage = os.environ.get("RPG_KNIGHT_STAGE", "verify")
    if stage == "meshes":
        meshes()
        report = dict(meshes=[SPEAR, SHIELD], material=ENAMEL)
    elif stage in ("equipment", "verify"):
        if stage == "equipment":
            equipment()
        report = verify()
    else:
        raise ValueError(stage)
    if os.environ.get("RPG_KNIGHT_PROOF"):
        Path(os.environ["RPG_KNIGHT_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("RPG_KNIGHT_EQUIPMENT_COMPLETE " + stage)
