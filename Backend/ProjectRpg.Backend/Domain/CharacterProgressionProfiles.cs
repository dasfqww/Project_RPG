namespace ProjectRpg.Backend.Domain;

public sealed class CharacterProgressionProfiles(params CharacterProgressionProfile[] profiles)
{
    // Every selectable job must be restorable. Retired profiles can be appended here
    // without putting a retired job back into the creation menu.
    public static CharacterProgressionProfiles Registered { get; } = new([.. CharacterCreationCatalog.Profiles]);

    public CharacterProgressionProfile Resolve(CharacterProgressionState state, bool allowLegacy = false) =>
        profiles.SingleOrDefault(profile => profile.Matches(state, allowLegacy))
        ?? throw new ProgressionConflictException("invalid_progression_state");

    internal bool AcceptsSkillCount(int count) => profiles.Any(profile => profile.AcceptsSkillCount(count));
}
