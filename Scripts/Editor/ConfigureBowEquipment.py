"""Author the temporary, non-functional archer prop and equipment Blueprint.

The prop is an intentionally abstract, rigid game silhouette, not a functional
bow. It has no string, projectile, simulation, collision or fabrication data.
Stages: mesh (standalone editor), equipment (private RPG project), verify.
The default stage only validates existing packages. Authoring requires an
explicit physical RPG_BOW_PRIVATE_ROOT and never overwrites content.
"""
import json
import math
import os
import sys
from pathlib import Path
import unreal as ue

MESH = "/Game/Items/Weapons/Bow/SM_BowPlaceholder"
ACTOR = "/Game/Blueprints/Weapon/BP_PlayerBow"
ITEM = "/Game/Blueprints/GameData/Item/Weapons/DA_Item_BowPlaceholder"
ITEM_TAG = "GameItem.Equipment.Weapon.Bow"
LAYER = "/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_Bow"
PLAYER_MESH = "/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny"
ASSETS = ue.EditorAssetLibrary


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def load(path):
    result = ASSETS.load_asset(path)
    require(result is not None, "Missing asset: " + path)
    return result


def guard(path):
    value = os.environ.get("RPG_BOW_PRIVATE_ROOT")
    require(value, "Authoring requires an explicit private project")
    root = Path(value).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    out = root / "Content" / (path.removeprefix("/Game/") + ".uasset")
    require(out.resolve() == out.absolute() and not out.exists() and not ASSETS.does_asset_exist(path),
            "Refusing to overwrite or follow a linked package: " + path)
    return root


def author_mesh():
    root = guard(MESH)
    # A solid, faceted crescent ornament, drawn only for the in-game silhouette.
    # Arbitrary visual coordinates, no string, mechanics, living materials or
    # physical load-bearing construction. Center pivot is the cosmetic hand hold.
    outline = [(-4, -45), (10, -26), (15, -12), (16, 12), (10, 26), (-4, 45),
               (-1, 26), (3, 10), (3, -10), (-1, -26)]
    # Triangulate each half as a separate convex panel to avoid concave n-gons.
    panels = [(0, 1, 9), (1, 2, 8, 9), (2, 3, 7, 8), (3, 4, 6, 7), (4, 5, 6)]
    vertices = [(x, depth, z) for depth in (-2, 2) for x, z in outline]
    lines = ["o CosmeticCrescent"] + [f"v {x} {y} {z}" for x, y, z in vertices]
    # Interchange requires valid OBJ UV indices even on an untextured placeholder.
    lines += [f"vt {(x+20)/40} {(z+50)/100}" for x, _, z in vertices]
    count = len(outline)
    faces = []
    for poly in panels:
        faces.append(poly)
        faces.append(tuple(i+count for i in reversed(poly)))
    for i in range(count):
        j = (i+1) % count
        faces.append((j, i, i+count, j+count))
    for normal_index, face in enumerate(faces, 1):
        a, b, c = (vertices[i] for i in face[:3])
        u, v = [b[i]-a[i] for i in range(3)], [c[i]-a[i] for i in range(3)]
        n = (u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0])
        length = math.sqrt(sum(k*k for k in n))
        require(length > 0, "Degenerate decorative face")
        lines.append("vn " + " ".join(str(k/length) for k in n))
        lines.append("f " + " ".join(f"{i+1}/{i+1}/{normal_index}" for i in face))
    source = root / "Saved" / "BowPlaceholder.obj"
    source.parent.mkdir(parents=True, exist_ok=True)
    source.write_text("\n".join(lines) + "\n", encoding="ascii")
    task = ue.AssetImportTask()
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", MESH.rsplit("/", 1)[0])
    task.set_editor_property("destination_name", MESH.rsplit("/", 1)[1])
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", False)
    options = ue.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("mesh_type_to_import", ue.FBXImportType.FBXIT_STATIC_MESH)
    options.get_editor_property("static_mesh_import_data").set_editor_property("auto_generate_collision", False)
    task.set_editor_property("options", options)
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = load(MESH)
    require(isinstance(mesh, ue.StaticMesh), "Expected static cosmetic mesh")
    require(ASSETS.save_loaded_asset(mesh, only_if_is_dirty=False), "Mesh save failed")
    return verify_mesh()


def verify_mesh():
    mesh = load(MESH)
    require(isinstance(mesh, ue.StaticMesh), "Expected cosmetic static mesh")
    bounds = mesh.get_bounding_box()
    require(bounds.max != bounds.min, "Empty decorative mesh")
    return {"path": mesh.get_path_name(), "cosmetic_only": True,
            "bounds_min": [bounds.min.x, bounds.min.y, bounds.min.z],
            "bounds_max": [bounds.max.x, bounds.max.y, bounds.max.z]}


def make_tag(name):
    value = ue.GameplayTag()
    require(value.import_text(f'(TagName="{name}")'), "Missing gameplay tag: " + name)
    return value


def author_equipment():
    guard(ACTOR)
    guard(ITEM)
    factory = ue.BlueprintFactory()
    factory.set_editor_property("parent_class", ue.RPGPlayerWeapon.static_class())
    folder, name = ACTOR.rsplit("/", 1)
    bp = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Blueprint, factory)
    require(bp is not None, "Failed to create independent cosmetic weapon BP")
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = ue.get_default_object(bp.generated_class())
    mesh_component = cdo.get_editor_property("weapon_mesh")
    mesh_component.set_static_mesh(load(MESH))
    mesh_component.set_collision_profile_name("NoCollision")
    mesh_component.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
    box = cdo.get_editor_property("weapon_collision_box")
    box.set_collision_profile_name("NoCollision")
    box.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
    cdo.set_editor_property("weapon_type", ue.RPGGladiatorWeaponType.BOW)
    cdo.set_editor_property("weapon_hand_type", ue.WeaponHandType.TWO_HAND)
    cdo.set_editor_property("drawn_presentation_socket", "hand_l")
    cdo.set_editor_property("stowed_presentation_socket", "WeaponBackSocket")
    cdo.set_editor_property("use_legacy_stow_montage", False)
    # The cosmetic prop follows the animated left-hand bone. Choose an upright
    # preview orientation from the local idle pose if installed; no asset reference.
    idle_path = "/Game/LocalRPGAnimations/Bow/A_BowIdle"
    if ASSETS.does_asset_exist(idle_path):
        pose = ue.AnimPoseExtensions.get_anim_pose_at_time(load(idle_path), 0., ue.AnimPoseEvaluationOptions())
        left = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_l", ue.AnimPoseSpaces.WORLD)
        rotation = ue.MathLibrary.inverse_transform_rotation(left, ue.Rotator())
        cdo.set_editor_property("drawn_presentation_offset", ue.Transform(rotation=rotation))
    data = cdo.get_editor_property("player_weapon_data")
    data.set_editor_property("weapon_anim_layer_to_link", load(LAYER).generated_class())
    cdo.set_editor_property("player_weapon_data", data)
    require(ASSETS.save_loaded_asset(bp, only_if_is_dirty=False), "Bow BP save failed")

    folder, name = ITEM.rsplit("/", 1)
    definition = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.RPGItemDefinition, ue.DataAssetFactory())
    require(definition is not None, "Could not create development Bow definition")
    definition.set_editor_property("item_tag", make_tag(ITEM_TAG))
    definition.set_editor_property("item_category", ue.ItemCategory.EQUIP)
    definition.set_editor_property("display_name", ue.Text("Training Bow (Placeholder)"))
    fragment = ue.new_object(ue.RPGItemEquipmentDefinitionFragment, outer=definition, name="Equipment")
    fragment.set_editor_property("compatible_slots", [ue.EquipmentSlotType.WEAPON_PRIMARY_R, ue.EquipmentSlotType.WEAPON_SECONDARY_R])
    fragment.set_editor_property("weapon_type", ue.RPGGladiatorWeaponType.BOW)
    fragment.set_editor_property("weapon_hand_type", ue.WeaponHandType.TWO_HAND)
    fragment.set_editor_property("equipped_actor_class", bp.generated_class())
    fragment.set_editor_property("attach_socket", "WeaponBackSocket")
    definition.set_editor_property("fragments", [fragment])
    require(ASSETS.save_loaded_asset(definition, only_if_is_dirty=False), "Bow definition save failed")
    return verify_equipment()


def verify_equipment():
    bp, definition = load(ACTOR), load(ITEM)
    require(bp.get_blueprint_parent_class() == ue.RPGPlayerWeapon.static_class(), "Bow must not inherit GreatSword BP")
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    require(bp.get_editor_property("status") == ue.BlueprintStatus.BS_UP_TO_DATE, "Bow BP compile failed")
    cdo = ue.get_default_object(bp.generated_class())
    require(cdo.get_editor_property("weapon_type") == ue.RPGGladiatorWeaponType.BOW
            and cdo.get_editor_property("weapon_hand_type") == ue.WeaponHandType.TWO_HAND, "Bow identity mismatch")
    require(str(cdo.get_editor_property("drawn_presentation_socket")) == "hand_l"
            and str(cdo.get_editor_property("stowed_presentation_socket")) == "WeaponBackSocket"
            and not cdo.get_editor_property("use_legacy_stow_montage"), "Bow carry policy mismatch")
    mesh = cdo.get_editor_property("weapon_mesh").get_editor_property("static_mesh")
    require(mesh and mesh.get_path_name().split(".")[0] in
            (MESH, "/Game/Items/Weapons/Bow/SM_AstralCrescent"), "Wrong cosmetic mesh")
    for name in ("weapon_mesh", "weapon_collision_box"):
        require(cdo.get_editor_property(name).get_collision_enabled() == ue.CollisionEnabled.NO_COLLISION, "Cosmetic prop must have no collision")
    data = cdo.get_editor_property("player_weapon_data")
    require(data.get_editor_property("weapon_anim_layer_to_link") == load(LAYER).generated_class(), "Wrong equipment layer")
    # Stage 2 remains reproducible in a fresh private project. Stage 4 extends
    # the same cosmetic actor with one actual weapon-granted basic shot.
    attack_grants = data.get_editor_property("default_weapon_abilities")
    if attack_grants:
        sys.path.insert(0, str(Path(__file__).parent))
        from ConfigureBowBasicShot import verify_equipment as verify_basic_shot
        verify_basic_shot()
    else:
        require(not data.get_editor_property("special_weapon_abilities")
                and data.get_editor_property("weapon_input_mapping_context") is None,
                "Unconfigured placeholder must not grant attack/input")
    require(definition.get_editor_property("item_tag").export_text() == make_tag(ITEM_TAG).export_text()
            and definition.get_editor_property("item_category") == ue.ItemCategory.EQUIP
            and definition.get_editor_property("max_stack_size") == 1, "Wrong development item identity")
    fragments = definition.get_editor_property("fragments")
    require(len(fragments) == 1 and isinstance(fragments[0], ue.RPGItemEquipmentDefinitionFragment), "Wrong definition fragments")
    fragment = fragments[0]
    reference = fragment.get_editor_property("equipped_actor_class")
    path = reference.get_path_name() if isinstance(reference, ue.Object) else str(reference)
    require(path == bp.generated_class().get_path_name() and fragment.get_editor_property("weapon_type") == ue.RPGGladiatorWeaponType.BOW
            and fragment.get_editor_property("weapon_hand_type") == ue.WeaponHandType.TWO_HAND
            and str(fragment.get_editor_property("attach_socket")) == "WeaponBackSocket"
            and set(fragment.get_editor_property("compatible_slots")) == {ue.EquipmentSlotType.WEAPON_PRIMARY_R, ue.EquipmentSlotType.WEAPON_SECONDARY_R}
            and not fragment.get_editor_property("granted_ability_sets"), "Wrong Bow definition equipment policy")
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([ACTOR.rsplit("/", 1)[0], ITEM.rsplit("/", 1)[0]], True)
    opts = ue.AssetRegistryDependencyOptions()
    opts.set_editor_property("include_hard_package_references", True)
    opts.set_editor_property("include_soft_package_references", True)
    for package in (ACTOR, ITEM):
        deps = registry.get_dependencies(package, opts)
        require(deps is not None and not any(str(p).startswith(("/Game/Characters/Animations/Packs/RPG_Animations_Pack", "/Game/LocalRPGAnimations")) or
                                            "GreatSword" in str(p) or str(p).endswith("/BP_PlayerWeapon") for p in deps),
                "Unexpected licensed or sword-family dependency")
    settings = ue.ValidateAssetsSettings()
    settings.set_editor_property("validation_usecase", ue.DataValidationUsecase.SCRIPT)
    settings.set_editor_property("show_if_no_failures", False)
    asset_data = registry.get_asset_by_object_path(definition.get_path_name())
    problems, validation = ue.get_editor_subsystem(ue.EditorValidatorSubsystem).validate_assets_with_settings([asset_data], settings)
    require(not problems and validation.get_editor_property("num_valid") == 1, "Bow item definition failed engine validation")
    return {"actor": ACTOR, "item": ITEM, "layer": LAYER, "drawn": "hand_l", "stowed": "WeaponBackSocket",
            "legacy_sword_montage": False, "attack_abilities": len(attack_grants), "server_catalog_registered": False,
            "definition_valid": True}


def main():
    stage = os.environ.get("RPG_BOW_STAGE", "verify")
    require(stage in {"mesh", "verify-mesh", "equipment", "verify"}, "Unknown equipment authoring stage")
    result = author_mesh() if stage == "mesh" else verify_mesh()
    # The Blueprint stage is implemented alongside the native per-weapon carry contract.
    if stage in {"equipment", "verify"}:
        result["equipment"] = verify_equipment() if stage == "verify" else author_equipment()
    if os.environ.get("RPG_BOW_PROOF"):
        Path(os.environ["RPG_BOW_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_EQUIPMENT_COMPLETE " + stage)


if __name__ == "__main__":
    main()
