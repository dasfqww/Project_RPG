"""Install the Bow identity on the optional licensed class definition, then verify from a fresh editor."""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import load, prop, require, save
from ConfigureBowBasicShot import guard, make_tag
from ConfigureBowRetreatShot import CLASS, PROFILE

INPUT = "InputTag.IdentitySkill"
NATIVE_CLASS = "/Script/Project_RPG.RPGBowFocusAimAbility"


def configure(stage):
    archer = load(CLASS)
    dev = load(PROFILE)
    native = ue.load_class(None, NATIVE_CLASS)
    require(native and str(prop(archer, "class_id")) == "BowArcher"
            and prop(dev, "class_definition") == archer, "Expected installed Bow class and development profile")
    tag = make_tag(INPUT)
    if stage == "author":
        guard(CLASS)
        previous = prop(archer, "identity_ability")
        require(not previous or previous == native, "Bow already has a different identity")
        archer.set_editor_property("identity_ability", native)
        archer.set_editor_property("identity_input_tag", tag)
        save(archer)
    else:
        require(stage == "verify", "Unknown focus stage")
    require(prop(archer, "identity_ability") == native
            and prop(archer, "identity_input_tag").export_text() == tag.export_text(), "Incorrect Bow identity binding")
    settings = ue.ValidateAssetsSettings()
    settings.set_editor_property("validation_usecase", ue.DataValidationUsecase.SCRIPT)
    settings.set_editor_property("show_if_no_failures", False)
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    assets = [registry.get_asset_by_object_path(obj.get_path_name()) for obj in (archer, dev)]
    problems, validation = ue.get_editor_subsystem(ue.EditorValidatorSubsystem).validate_assets_with_settings(
        assets, settings)
    require(not problems and prop(validation, "num_valid") == 2, "Bow class/development validation failed")
    return {"stage": stage, "identity": NATIVE_CLASS, "input": INPUT, "validated_assets": 2,
            "skills": len(prop(archer, "skills")), "development_slots": len(prop(dev, "skill_slots"))}


if __name__ == "__main__":
    result = configure(os.environ.get("RPG_BOW_FOCUS_STAGE", "verify"))
    if os.environ.get("RPG_BOW_FOCUS_PROOF"):
        Path(os.environ["RPG_BOW_FOCUS_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_FOCUS_COMPLETE " + str(result))
