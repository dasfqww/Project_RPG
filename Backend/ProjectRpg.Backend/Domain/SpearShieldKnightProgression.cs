namespace ProjectRpg.Backend.Domain;

public static class SpearShieldKnightProgression
{
    public const string ProfileId = "FirstSlice.SpearShieldKnight.v1";
    public const string ClassId = "RPGPlayerClassDefinition:SpearShieldKnight";
    public const string Advance = "Player.Ability.Skill.SpearShield.Advance";
    public const string Counter = "Player.Ability.Skill.SpearShield.Counter";
    public const string Flurry = "Player.Ability.Skill.SpearShield.Flurry";
    public const string Barrier = "Player.Ability.Skill.SpearShield.Barrier";

    // Shield stance is the identity. The weapon supplies the basic thrust.
    public static CharacterProgressionProfile Rules { get; } = CharacterProgressionProfile.FirstSlice(
        ProfileId, ClassId, legacyClassId: null, identityMilestone: 1,
        skills: [
            new(Advance, 0, [[], []]),
            new(Counter, 0, [[], []]),
            new(Flurry, 1, [[], []]),
            new(Barrier, 2, [[], []])
        ]);
}
