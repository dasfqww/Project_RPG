# Combat status VFX

## Scope and authority

`URPGCombatStatusVFXComponent` is a non-replicated, presentation-only native
subobject of `ARPGBaseCharacter`. The existing GAS/CombatControl component owns
all approved hits, effects, durations, immunity, damage and movement. The
new component observes replicated snapshots and tags; it never grants effects,
changes gameplay attributes, sends RPCs, or spawns effects on a dedicated server.
The existing stun Niagara presentation remains unchanged.

| Status | Presentation | Source |
| --- | --- | --- |
| Stun | Existing head-mounted stars | `NS_Status_Stun` |
| Stagger | One small body impact per execution | `NS_TrollImpact` |
| Knockback | Directional floor impact per execution | `NS_Warrior_HeavyImpact` |
| Airborne / ground fall | Launch impact, then separate landing rocks | Optional `P_Crunch_Uppercut_Impact`; `NS_Warrior_EarthSlam` fallback; `NS_GroundBurstRocks` |
| Slow | Cyan low-profile foot mark, optional restrained cold aura | `M_StatusDebuffMark`, optional `P_AuraCircle_Ice_Base_01` |
| Burn | Attached skeletal-mesh flame effect, one per status group | `NS_SampleSKFire` |
| Defense reduction | Break burst, persistent purple segmented mark | `NS_HolyShieldShards`, `M_StatusDebuffMark` |
| Damage taken increase | Curse burst, persistent red angular mark | `NS_CursedArrow_Hit`, `M_StatusDebuffMark` |

The marker is an original, unlit additive plane material; `StatusTint` and
`Pattern` distinguish the three persistent marks. Separate small radii minimize
overlap with combat telegraphs. The plane is visual only, with collisions,
overlaps, navigation and shadows disabled.

## Lifetime and network behavior

* Existing Stagger/Knockback/Airborne execution ids and recovery revisions
  deduplicate one-shot impacts; only snapshots within a 0.65-second freshness
  window can trigger the impact. Old snapshots do not replay on late join.
* Slow and burn consume the existing replicated presentation states and server
  clock. Defense and vulnerability consume active GAS tags, including Minimal
  replication on NPCs. Stack count changes do not allocate additional persistent
  components. A rising stat-tag edge may play a short application burst; initial
  active observation only builds the persistent mark.
* The local component refreshes from state/tag/health callbacks and ticks only
  when a visual or pending initialization needs it. One-shot components are
  explicitly retired after 1.5 seconds if they have not self-destroyed.
* Expiry, cleanse, death, avatar reuse, recovery revision and EndPlay clear
  owned visual components; other effects and gameplay state are not touched.
* Assets are asynchronously requested from the existing packs. The two local
  Fab packages remain optional: their absence uses the shipped fallback and
  does not cause a hard load dependency. See
  [the local Fab import manifest](../ContentAuthoring/DebuffVFX/Manifest.json).
  Do not publish the licensed raw packages in the public repository.
* Poison, bleed and freeze gameplay statuses are not introduced by this change.

## Verification boundary

UE 5.8.4 private UHT, seven compile actions and link succeeded. The native
`ProjectRPG.Combat.StatusVFX` tests cover current/stale clocks and execution
deduplication, authoritative defense/slow/vulnerability grants, overlapping
stacks, cleanse and death teardown. A separate actual BP_Player/BP_RaidSwordMan
dedicated-server plus two-client Iris fixture (80-160 ms lag, 5% packet loss)
passed 14 observations per role. The late observer saw both stat marks; each
role observed removal and boss reset, while no dedicated-server marks existed.
These are component/lifetime checks with NullRHI, not a final GPU art review,
all-CC natural attack replay, or Shipping/cook proof.
