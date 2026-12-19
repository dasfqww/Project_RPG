namespace ProjectRpg.Backend.Domain;

public static class BowArcherProgression
{
    public const string ProfileId = "FirstSlice.BowArcher.v1";
    public const string ClassId = "RPGPlayerClassDefinition:BowArcher";
    public const string RetreatShot = "Player.Ability.Skill.Bow.RetreatShot";
    public const string RapidShot = "Player.Ability.Skill.Bow.RapidShot";
    public const string PiercingShot = "Player.Ability.Skill.Bow.PiercingShot";
    public const string SnareTrap = "Player.Ability.Skill.Bow.SnareTrap";

    // Focus Aim uses the class identity grant. No refinement IDs are authored for these skills yet.
    public static CharacterProgressionProfile Rules { get; } = CharacterProgressionProfile.FirstSlice(
        ProfileId, ClassId, legacyClassId: null, identityMilestone: 1,
        skills: [
            new(RetreatShot, 0, [[], []]),
            new(RapidShot, 0, [[], []]),
            new(PiercingShot, 1, [[], []]),
            new(SnareTrap, 2, [[], []])
        ]);
}
