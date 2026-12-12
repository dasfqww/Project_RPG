using System.Text.Json;

namespace ProjectRpg.Backend.Domain;

public sealed record CharacterCreationOption(string ClassId, string DisplayName, string Description,
    string FamilyId, string FamilyName);

// Classification is presentation data. Membership alone never unlocks a creation recipe.
public sealed record ClassFamily(string Id, string Name)
{
    private sealed record Entry(string Id, string Name, string[] Jobs);
    private static readonly Dictionary<string, ClassFamily> ByClass = Load();

    public static ClassFamily? Find(string classId) => ByClass.GetValueOrDefault(classId);

    private static Dictionary<string, ClassFamily> Load()
    {
        using var stream = typeof(ClassFamily).Assembly.GetManifestResourceStream("Domain.ClassFamilies.json")
            ?? throw new InvalidDataException("Missing class families.");
        var entries = JsonSerializer.Deserialize<Entry[]>(stream, JsonSerializerOptions.Web)
            ?? throw new InvalidDataException("Empty class families.");
        Dictionary<string, ClassFamily> result = new(StringComparer.Ordinal);
        HashSet<string> ids = new(StringComparer.OrdinalIgnoreCase);
        foreach (var entry in entries)
        {
            if (string.IsNullOrWhiteSpace(entry.Id) || !ids.Add(entry.Id) || string.IsNullOrWhiteSpace(entry.Name)
                || entry.Jobs is not { Length: > 0 })
                throw new InvalidDataException("Invalid or duplicate class family.");
            var family = new ClassFamily(entry.Id, entry.Name);
            foreach (var job in entry.Jobs)
            {
                if (string.IsNullOrWhiteSpace(job) || !result.TryAdd($"RPGPlayerClassDefinition:{job}", family))
                    throw new InvalidDataException($"Invalid or duplicate job {job}.");
            }
        }
        return result;
    }
}

public sealed record CharacterCreationRecipe(
    CharacterCreationOption Option,
    Func<Guid, CharacterProgressionState> CreateProgression,
    Func<Guid, IReadOnlyList<ItemRecord>> CreateEquipment);

/// <summary>Only creation recipes implemented by the current storage providers are offered.</summary>
public static class CharacterCreationCatalog
{
    public const string LegacyDefaultClassId = FirstSliceProgression.ClassId;
    public static CharacterCreationRecipe Default { get; } = new(
        CreateOption(LegacyDefaultClassId, "대검 전사",
            "대검의 차지 공격과 회전 공격으로 빈틈을 공략하는 근접 전투 직업입니다."),
        GreatSwordProgression.Rules.Create, FirstSliceStarterEquipment.Create);

    private static readonly CharacterCreationRecipe[] Recipes = [Default];
    public static IReadOnlyList<CharacterCreationOption> Options { get; } =
        Array.AsReadOnly(Recipes.Select(recipe => recipe.Option).ToArray());

    // A missing field preserves the existing name-only creation contract.
    // Explicit empty, unknown, draft alias or differently cased IDs are rejected.
    public static CharacterCreationRecipe? Resolve(string? classId) => Recipes.SingleOrDefault(recipe =>
        string.Equals(recipe.Option.ClassId, classId ?? LegacyDefaultClassId, StringComparison.Ordinal));

    public static bool IsSupported(string? classId) => Resolve(classId) is not null;

    private static CharacterCreationOption CreateOption(string classId, string name, string description)
    {
        var family = ClassFamily.Find(classId) ?? throw new InvalidDataException($"No family for {classId}.");
        return new(classId, name, description, family.Id, family.Name);
    }
}
