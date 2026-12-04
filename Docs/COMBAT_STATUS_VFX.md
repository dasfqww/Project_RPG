# Combat status VFX

## Scope and authority

`URPGCombatStatusVFXComponent` is a non-replicated, presentation-only native
subobject of `ARPGBaseCharacter`. The existing GAS/CombatControl component owns
all approved hits, effects, durations, immunity, damage and movement. The
new component observes replicated snapshots and tags; it never grants effects,
changes gameplay attributes, sends RPCs, or spawns effects on a dedicated server.
The existing stun Niagara presentation remains unchanged. Stagger, knockback
and airborne are separate hit reactions and are deliberately outside the
debuff/CC visual component. Their existing gameplay and presentation are unchanged.

| Status | Presentation | Source |
| --- | --- | --- |
| Stun | Existing head-mounted stars | `NS_Status_Stun` |
| Slow | Cyan low-profile foot mark, optional restrained cold aura | `M_StatusDebuffMark`, optional `P_AuraCircle_Ice_Base_01` |
| Burn | Attached skeletal-mesh flame effect, one per status group | `NS_SampleSKFire` |
| Defense reduction | Three violet shields fracture along a bright seam and orbit the waist, with detached fragments along the rim | `M_StatDebuffBody` on the engine cylinder |
| Damage taken increase | Red barbs close around ruby-shaped cores at chest height, then pulse inward for the duration | `M_StatDebuffBody` on the engine cylinder |

Both body marks follow the capsule. The shields occupy a wider, lower band than
the curse. Each uses an unlit translucent material with a dark fill and bright
edges so the silhouette reads against light ground and dark armor. Local
position drives the animation around the cylinder from every viewing angle.
Slow uses its separate additive foot plane. All three meshes disable
collisions, overlaps, navigation and shadows.

## Lifetime and network behavior

* Slow and burn consume the existing replicated presentation states and server
  clock. Defense and vulnerability consume active GAS tags, including Minimal
  replication on NPCs. Stack count changes do not allocate additional persistent
  components. The first locally observed application plays a 0.56-second
  opening motion in the persistent material. A tag already present at initial
  observation enters the sustained pose.
* The local component refreshes from state/tag/health callbacks and ticks only
  when a visual or pending initialization needs it. Both body patterns animate
  on the GPU using game time.
* Expiry, cleanse, death, avatar reuse, recovery revision and EndPlay clear
  owned visual components; other effects and gameplay state are not touched.
* Assets are asynchronously requested from the existing packs. The local
  Fab cold aura remains optional: its absence uses the shipped fallback and
  does not cause a hard load dependency. See
  [the local Fab import manifest](../ContentAuthoring/DebuffVFX/Manifest.json).
  Do not publish the licensed raw packages in the public repository.
* Poison, bleed and freeze gameplay statuses are not introduced by this change.

## Verification boundary

The initial UE 5.8.4 implementation passed private UHT, compile and link. The native
`ProjectRPG.Combat.StatusVFX` tests cover current/stale clocks, hit-reaction subscription exclusion,
authoritative defense/slow/vulnerability grants, overlapping
stacks, cleanse and death teardown. A separate actual BP_Player/BP_RaidSwordMan
dedicated-server plus two-client Iris fixture (80-160 ms lag, 5% packet loss)
passed 14 observations per role. The late observer saw both stat marks; each
role observed removal and boss reset, while no dedicated-server marks existed.
The body-mark revision also checks the relative height, orbit radius and
material pattern for the two simultaneous effects. A D3D11 quarter-view
showcase applies each effect through CombatControl to an animated character,
shows both together, then exercises cleanse and death. The separate native
tests verify marker teardown.
