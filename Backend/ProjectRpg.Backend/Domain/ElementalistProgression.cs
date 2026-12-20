namespace ProjectRpg.Backend.Domain;

public static class ElementalistProgression
{
    public const string ProfileId = "FirstSlice.Elementalist.v1";
    public const string ClassId = "RPGPlayerClassDefinition:Elementalist";
    public const string FrostWave = "Player.Ability.Skill.Elementalist.FrostWave";
    public const string FireZone = "Player.Ability.Skill.Elementalist.FireZone";
    public const string IceSpear = "Player.Ability.Skill.Elementalist.IceSpear";

    // Elemental Fusion is an automatic identity. The staff supplies the basic fireball.
    public static CharacterProgressionProfile Rules { get; } = CharacterProgressionProfile.FirstSlice(
        ProfileId, ClassId, legacyClassId: null, identityMilestone: 1,
        skills: [
            new(FrostWave, 0, [[], []]),
            new(FireZone, 0, [[], []]),
            new(IceSpear, 1, [[], []])
        ]);
}
