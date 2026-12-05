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
| Poison | Six staggered yellow-green smoke puffs swell and drift upward around the body; occasional tiny bubbles appear within the vapour | `M_PoisonCloud` on camera-facing planes |
| Bleed | Brief outward spray from the torso on each periodic hit that reduces health, with no persistent world-space mark | `M_AdditionalDebuff`, optional `P_Grux_ApplyBleed` |
| Silence | Blue-violet crossed seal stays above the head | `M_AdditionalDebuff` |
| Root | Gold iron ankle links and short ground-anchor chains | `M_AdditionalDebuff` on cylinder and plane |

Both body marks follow the capsule. The shields occupy a wider, lower band than
the curse. Each uses an unlit translucent material with a dark fill and bright
edges so the silhouette reads against light ground and dark armor. Local
position drives the animation around the cylinder from every viewing angle.
Slow uses its separate additive foot plane. All three meshes disable
collisions, overlaps, navigation and shadows.
Poison uses independent asynchronous loading for its cloud material and plane.
Its six short-lived puffs reuse their components for the active status group
and are retired immediately at cleanse, expiry or death.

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
* Poison and bleed use the existing authority-only periodic-damage scheduler
  and guarded damage execution. Poison, bleed, silence and root each own a
  separate duration GE and tag. Each effect has an independent eight-stack
  cap, approved-hit receipt history, individual and group immunity, and
  receiver-owned cleanse. Source/target lifetime and encounter checks retire
  stale leases. Poison/bleed use fixed final damage and the existing incoming
  mitigation path. A replicated bleed sequence advances on a real health-loss
  tick; no damage is issued by the VFX component.
* Silence prevents new active skill casts (skill slots, identity, skill
  containers and tagged NPC combat abilities). Basic player attacks, movement,
  passive/reaction/death abilities and casts already in progress retain their
  behavior. Root restricts voluntary acceleration, speed, jump and horizontal
  animation root motion through the shared character movement component.
  Authorized knockback/airborne movement still takes precedence.
* In Player ability grants and SkillDefinition assets, configure
  `AdditionalDebuffs` with Poison/Bleed tick damage, interval and duration,
  and SilenceSeconds/RootSeconds. NPC startup assets use
  `AttackAdditionalDebuffs` keyed by attack class. Default zero values avoid
  changing existing attacks until an author chooses the status and parameters.
  Periodic damage has the same bounds as burn, and control durations use the
  stun duration bound (0.05–10 seconds, zero disables).
* The HUD projects all four new duration GEs. Freeze remains a future status.

## Cleanse action and burst

Authority-only `URPGCombatControlComponent::CleanseDebuffs()` removes all nine
receiver-owned debuff/CC kinds. `CleanseDebuff(Kind)` removes a single kind;
the existing burn, additional-debuff and stat-specific cleanse APIs use the
same path. The return value counts removed active effects, not status types.
External effects, hit reactions, immunity grants and unrelated buffs are not
removed. A successful cleanse coalesces its removals into one short target-local
presentation via a reliable multicast: `NS_Priest_Heal_Burst` and the shipped
`M_CleanseBurst` white-gold expanding wave and rising spark layer. The flash
vanishes in about one second; the optional Niagara layer is bounded to 1.8 s.
No burst is emitted for a no-op, natural expiry, death/reset or historical state on a late
join. Recovery revision and event age guard against stale presentation.
An authored skill may call these Blueprint authority APIs on the target;
this change does not assign a new hotbar ability, resource cost or cooldown.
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

The four additional statuses passed an isolated UE 5.8.4 Editor build and
11 native tests, including the previous burn and stat-VFX regressions. The
two-client dedicated-server fixture applied them through the real approved-hit
route on BP_Player and BP_RaidSwordMan. All three roles passed eight stages
with Iris, 80–160 ms simulated lag and 5% packet loss, including late observation,
per-status cleanse, immunity, expiry, bleed pulse replication and encounter
reset. The D3D11 showcase records the four effects and the brief bleed spray.

The shared cleanse and ActorInfo readiness guard passed the normal UE 5.8.4
Editor build (13 actions), all 37 combat and 10 animation native regressions,
and the actual BP_Player/BP_RaidSwordMan server/two-client Iris fixture with
80-160 ms lag and 5% packet loss. Five phases per role verified the two
successful target bursts, cleanup/no-op and dedicated-server exclusion. The
D3D11 showcase records the three simultaneous debuffs, successful white-gold
burst and clean character; the preloaded Niagara layer adds healing-style particles.
