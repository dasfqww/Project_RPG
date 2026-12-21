using ProjectRpg.Backend.Domain;

namespace ProjectRpg.Backend.Town;

// The game server plans against its installed definitions. A channel seat may
// rearrange its owner's existing items only. It is never a generic grant path.
internal static class TownInventoryRules
{
    public static bool InScope(ItemRepositoryCommitRequest request, Guid character)
    {
        if (request.Actor != new ItemOwnerRef(ItemOwnerType.Character, character.ToString("D"))
            || request.Mutations.Any(m => m.NewRecord.Owner != request.Actor)) return false;
        return request.Operation switch
        {
            "Item.Move" or "Item.Equip" or "Item.Unequip" => request.Mutations.Count == 1,
            "Item.Swap" or "Item.Split" or "Item.StackTransfer" => request.Mutations.Count == 2,
            InventoryBagLayout.SortOperation => true,
            _ => false
        };
    }

    public static ItemRepositoryCommitStatus? Reject(ItemRepositoryCommitRequest request,
        Dictionary<Guid, ItemRecord> items, string classId, DateTimeOffset now)
    {
        var mutations = request.Mutations;
        var operation = request.Operation;
        var count = request.AffectedQuantity;
        var first = mutations[0].NewRecord;
        var last = mutations[^1].NewRecord;
        foreach (var mutation in mutations)
        {
            var next = mutation.NewRecord;
            if (next.LifecycleState == ItemLifecycleState.Active)
            {
                if (next.Location.ContainerId != request.Actor.OwnerId ||
                    (operation == "Item.Equip" ? next.Location.ContainerType != ItemContainerType.Equipment
                                              : !InBag(next) || !InventoryBagLayout.CanStore(next)))
                    return ItemRepositoryCommitStatus.ValidationFailed;
            }
            else if (operation != "Item.StackTransfer" || next != first || next.LifecycleState != ItemLifecycleState.Consumed)
                return ItemRepositoryCommitStatus.ValidationFailed;

            var old = items.GetValueOrDefault(next.ItemId);
            if (operation == "Item.Split" && next == last)
            {
                if (old != null || mutation.ExpectedRevision != 0) return ItemRepositoryCommitStatus.RevisionConflict;
                continue;
            }
            if (old == null || old.Revision != mutation.ExpectedRevision)
                return ItemRepositoryCommitStatus.RevisionConflict;
            var metadata = old.Metadata;
            if (operation == "Item.Equip" && metadata.BindState == ItemBindState.BindOnEquip)
                metadata = metadata with { BindState = ItemBindState.CharacterBound };
            if ((operation == "Item.Unequip" ? old.Location.ContainerType != ItemContainerType.Equipment : !InBag(old))
                || metadata.IsLocked || metadata.ExpiresAtUtc <= now || metadata != next.Metadata
                || !SameValues(old, next)
                || (operation is not ("Item.Split" or "Item.StackTransfer") && old.State.Quantity != next.State.Quantity))
                return ItemRepositoryCommitStatus.ValidationFailed;
        }

        var source = items[first.ItemId];
        bool valid = operation switch
        {
            "Item.Move" => count == source.State.Quantity && source.Location != first.Location,
            "Item.Swap" => count == 0 && source.Location == last.Location && items[last.ItemId].Location == first.Location,
            "Item.Equip" => count == 1 && first.State.Quantity == 1 && CanEquip(first, classId),
            "Item.Unequip" => count == 1 && source.State.Quantity == 1,
            InventoryBagLayout.SortOperation => count == 0 &&
                mutations.All(m => InventoryBagLayout.IsSortMutation(items[m.NewRecord.ItemId], m.NewRecord)
                    && InventoryBagLayout.Tab(m.NewRecord.DefinitionName) == InventoryBagLayout.Tab(first.DefinitionName)),
            "Item.Split" or "Item.StackTransfer" => ValidStack(source, items.GetValueOrDefault(last.ItemId),
                first, last, count),
            _ => false
        };
        return valid ? null : ItemRepositoryCommitStatus.ValidationFailed;
    }

    private static bool InBag(ItemRecord item) => item.Location.ContainerType == ItemContainerType.Inventory
        && item.Location.ContainerId == item.Owner.OwnerId;

    private static bool SameValues(ItemRecord a, ItemRecord b) =>
        a.DefinitionType == b.DefinitionType && a.DefinitionName == b.DefinitionName
        && a.DefinitionVersion == b.DefinitionVersion && a.State.GenerationSeed == b.State.GenerationSeed
        && a.State.EquipmentProgression == b.State.EquipmentProgression
        && a.State.InstanceTags.SequenceEqual(b.State.InstanceTags, StringComparer.Ordinal)
        && a.State.StatValues.SequenceEqual(b.State.StatValues);

    private static bool ValidStack(ItemRecord source, ItemRecord? destination, ItemRecord first, ItemRecord last, int count)
    {
        if (count <= 0 || first.State.Quantity != source.State.Quantity - count
            || source.State.EquipmentProgression != null || InventoryBagLayout.Tab(source.DefinitionName) == 0
            || !SameValues(first, last)) return false;
        if (destination == null)
            return first.Location == source.Location && last.State.Quantity == count && first.Metadata == last.Metadata;
        // The audit source of each existing stack is preserved independently.
        return (first.State.Quantity == 0 || first.Location == source.Location)
            && last.Location == destination.Location && last.State.Quantity - destination.State.Quantity == count
            && first.Metadata == (last.Metadata with { CreationSource = first.Metadata.CreationSource });
    }

    private static bool CanEquip(ItemRecord item, string classId)
    {
        if (!FirstSliceEquipmentDefinitions.TryResolve(item.DefinitionType, item.DefinitionName,
            item.DefinitionVersion, out var gear))
        {
            return item.DefinitionType == StarterEquipment.DefinitionType && item.DefinitionVersion == 1
                && item.State.EquipmentProgression == null && (item.DefinitionName switch
                {
                    StarterEquipment.DefinitionName => item.Location.SlotIndex == StarterEquipment.PrimaryRightWeaponSlot
                        && classId is GreatSwordProgression.ClassId or GreatSwordProgression.LegacyClassId,
                    "GameItem.Equipment.Helm.Default" => item.Location.SlotIndex == 0,
                    _ => false
                });
        }
        if (item.Location.SlotIndex != gear.EquipmentSlotIndex) return false;
        if (gear.Slot != FirstSliceEquipmentSlot.Weapon) return true;
        return gear.Model switch
        {
            FirstSliceEquipmentModel.StarterBow => classId == BowArcherProgression.ClassId,
            FirstSliceEquipmentModel.StarterSpearShield => classId == SpearShieldKnightProgression.ClassId,
            FirstSliceEquipmentModel.StarterStaff => classId is ElementalistProgression.ClassId or PilgrimClericProgression.ClassId,
            FirstSliceEquipmentModel.StarterGreatSword or FirstSliceEquipmentModel.EnduranceGreatSword
                or FirstSliceEquipmentModel.CirculationGreatSword =>
                    classId is GreatSwordProgression.ClassId or GreatSwordProgression.LegacyClassId,
            _ => false
        };
    }
}
