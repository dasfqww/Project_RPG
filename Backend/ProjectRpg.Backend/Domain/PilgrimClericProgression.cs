namespace ProjectRpg.Backend.Domain;

public static class PilgrimClericProgression
{
    public const string ProfileId = "FirstSlice.PilgrimCleric.v1";
    public const string ClassId = "RPGPlayerClassDefinition:PilgrimCleric";
    public const string Mercy = "Player.Ability.Skill.PilgrimCleric.Mercy";
    public const string GuardianBell = "Player.Ability.Skill.PilgrimCleric.GuardianBell";
    public const string Judgment = "Player.Ability.Skill.PilgrimCleric.Judgment";

    // Training unlocks Companionship and Judgment without changing the saved bar.
    public static CharacterProgressionProfile Rules { get; } = CharacterProgressionProfile.FirstSlice(
        ProfileId, ClassId, legacyClassId: null, identityMilestone: 1,
        skills: [
            new(Mercy, 0, [[], []]),
            new(GuardianBell, 0, [[], []]),
            new(Judgment, 1, [[], []])
        ]);
}
