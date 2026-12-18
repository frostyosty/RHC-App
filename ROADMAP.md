# RHC roadmap


- Sculpt mode in the viewer. Run node tools/figures/viewer/serve.mjs, open http://localhost:5178, pick someone on the cast shelf and tick Sculpt. Each click on their face adds a soft blob; Alt-click carves one out. There are controls for size, softness and left/right mirroring, plus Undo (Ctrl+Z) and Clear. Each click saves to tools/figures/sculpts/<name>.json and rebuilds that person in about 1.5 seconds. When you're happy, press Cast → APK to put the faces in the game.


What to build next, across all three games. The detail is in each plan; this
file only says which step of which plan comes when, and why.

**The order below was proposed by Claude on 2026-10-03 and isn't agreed yet.**
When the user agrees or changes it, replace this paragraph with "agreed with
the user <date>".

## The plans

| Plan | Covers | Where it stands (2026-10-03) |
|---|---|---|
| `NETBEASTS_WEB_PLAN/` | **First (2026-11-12).** The Wilds in a browser in the user's website's Games tab: Kotlin 2.x, publishing on release, the battle rules into `world-core`, the web client, save and Aether in Supabase, multiplayer, in 6 steps | 01 built 2026-11-12: Kotlin 2.4.21, and `netbeasts-web` walks today's Wilds in desktop Chrome (Firefox, Safari and a phone still to try) |
| `NETBEASTS_PLAN.md` | The Wilds; Wilds phases 4-6 (its §2-4 moved to `NETBEASTS_WEB_PLAN/`) | Wilds phases 1-3 are built. Two loose notes from the user sit near the end of the file (see 1 and 5 below) |
| `HOMEVISITS_PLAN/` | The game in the female Gamers APK, in 12 steps | (2026-12-19) 01 built; 02 built, garden test passed, indoor test to do; the cores of 03, 04 and 06 built and tested. The APK still shows a placeholder: the first visit needs the app's beat runner (04) |
| `NETBEASTS_GO_PLAN/` | Netbeasts outdoors on foot, in 8 steps | Nothing built. The design is a proposal, with four questions to answer before its step 01 |

## What the games share

Build each of these once. This is where the plans would otherwise repeat each
other.

| Shared thing | Where it is today | Who needs it | Planned in |
|---|---|---|---|
| The camera and ARCore code | The AR kit, `app/src/ar/` (package `com.rockhard.blocker.ar`), built by both Gamers APKs | Homevisits, Netbeasts Go | Built (Go 05, 2026-10-16) |
| Drawing sprites over the camera | The AR kit: `QuadRenderer` (billboards, wall pictures, floor decals) and `FigureRenderer` (rigged 3D people) | Homevisits, Netbeasts Go | Built (Homevisits 02, 2026-12-19); works outdoors on grass |
| Asking for an Android permission past the Guardian | `PermissionGate` in `main`; `LocationEngine` and `CameraPermission` both use it | Location, camera, step counter | Built (Go 05, 2026-10-16) |
| Decoding the autogen GIFs | `world/SpriteBank.kt` | The Wilds, both camera games | Built; the kit reuses it |
| The fight rules | `engines/combat/`, Android only | The battle screen, the Wilds, Netbeasts Go, the web, multiplayer | `NETBEASTS_WEB_PLAN/` 03 moves them to `world-core` |
| Where you are | `LocationEngine`, one fix at a time | Weather, the Wilds' region, Netbeasts Go | Go 01 adds following |
| Daily play time and Nightfall | `AetherEngine` | All three games, and the web | Built on the phone; `NETBEASTS_WEB_PLAN/` 05 moves it to Supabase |
| A pure, tested core with a phone-free tool | `world-core` + `tools/world_preview`; `homevisits-core` | All three | Go's core goes inside `world-core`; `tools/homevisits_sim` and `tools/go_sim` are still to make |
| Art | `sprite_studio/autogen` | All three | Built; Homevisits adds people and furniture (its `art.md`) |

## The order

**First, before everything below (agreed with the user 2026-11-12): the
website version of Netbeasts, `NETBEASTS_WEB_PLAN/`.** The 3D Wilds in the
third tab of the Games page on the user's website, single-player then
multiplayer, updated by every release. It takes in what was item 10 below
(Netbeasts §2, §3, §4). Its step 03 (the battle rules into `world-core`) can
run alongside its steps 01-02. The rest of this list keeps its order after
it; the small sign-offs that wait on the user's phone can go alongside.

Two things decide the rest. First, a step that needs the user's phone at home or on
a walk waits on the user, so those tests are batched and put early. Second,
the female APK has no game until Homevisits 04, so that comes before the new
outdoor game.

1. **Sign off what's half-built.** Small.
   - Homevisits 01: built 2026-10-16 (the gaps are filled and the docs are
     written). Left: run its "Done when" checks in the Codespace, then mark it
     done in the plan's table.
   - ~~The second loose note in `NETBEASTS_PLAN.md`: are the poacher and the
     boss right in the 3D Wilds, and pinned?~~ Done 2026-10-16: both in
     `WorldVisitors.kt`, written up in `rhc-android/README.md` 5.1, and
     `DeterminismTest` has a poacher fight (`POACHER_PRINT`) and a boss fight
     (`BOSS_PRINT`). `BOSS_PRINT` was left at `0L` until 2026-11-12, when it
     was pinned to the JVM value (`452232951521158191L`).
2. **The shared AR kit** (Go 05). Small. Built 2026-10-16: the kit is in
   `app/src/ar/` and `PermissionGate` in `main`. Left: its "Done when" checks
   in the Codespace (all four flavors compile, the Homevisits AR test screen
   still opens, no camera in the Timesavers manifests, the location prompt
   past the Guardian).
3. **Homevisits 02, finished on the kit, then one test outing by the user.**
   The at-home checklist in that step, plus ten minutes in the yard: does the
   ground get found on grass, and does a sprite stay put in sunlight? How
   well AR works on the user's phone is the biggest unknown in two of the
   three plans, and this is the cheapest point to find out.
   **The yard part passed (2026-12-19):** the user tried the AR test screen
   in the garden and it "looks great": the lawn is found and figures stay put
   in daylight. The rest of 02 was built the same day (pictures over the
   camera, plain-wall fallbacks, floor height, surface kinds, stairs, the
   report). Left: the indoor checklist, with [Export report].
4. **Homevisits 03, then 04: the first visit.** The first playable
   Homevisits, and the end of the placeholder.
5. **The net thrown while you walk** (the first loose note in
   `NETBEASTS_PLAN.md`). Small. It's a Wilds feature, and it's also how you
   catch things outdoors, so it comes before Go 04.
6. **Go 02: the step bank.** Built 2026-10-16: coins and healing from steps.
   Left: its "Done when" checks (the tests and four-flavor compile in the
   Codespace, then a walk round the block by the user).
7. **Go 01, 03, 04: outdoors without the camera.** The first playable outdoor
   game. Each ends with a short walk by the user.
8. **Go 06: AR encounters.** By now the kit has had Homevisits 02 and 04 on
   top of it.
9. **Homevisits 05: coming back.** With this the camera track of Homevisits
   is done.
10. ~~**Netbeasts §2, §3, §4**: the battle rules into `world-core`, the web
    client, multiplayer.~~ Moved to the front as `NETBEASTS_WEB_PLAN/`
    (2026-11-12).
11. **Homevisits 10, 11, 12**, once the people track (below) has reached 08.
12. **Netbeasts phases 4-6** (fleeing, the colossus, mounts), then **Go 07**
    (streets and caches, optional) and **Go 08** (together outdoors, which
    needs multiplayer and the colossus).

## Work that can go alongside

None of these needs a phone, and none touches the same files as the steps
above. Pick them up whenever the main line is waiting on a test.

- **Homevisits' people track: 06, 07, 08, then 09.** The emotions engine,
  conversations, visits. It's the larger half of that plan, all pure code,
  and 09 (visits without AR) gives the female APK a game on phones that can't
  do AR.
- **Netbeasts §2** (the battle rules into `world-core`) can come forward from
  10 if the web client matters sooner. Go 04 and 06 reuse the Wilds fight
  whole, so they don't depend on it and don't make it harder.
- **Battle effects and Wilds art** (`NETBEASTS_PLAN.md`, "Any time"), and
  Homevisits' art and cast.


- also the desktop side of things is mostly separate so should be able to work on this independently. please see /workspaces/RHC-App/DESKTOP_PLAN.md for where we are at with that.

## The judgement calls in this order

These are the places where the user might reasonably want it the other way:

- **Homevisits' first visit before the outdoor game** (4 before 7). The
  reason is the female APK's placeholder. If the outdoor game is the more
  exciting one, 5-7 can go first: they don't depend on 4.
- **The outdoor game before the web client and multiplayer** (7 and 8 before
  10). This pushes back the order agreed on 2026-09-27. The case for it: the
  outdoor game is single-player and reuses what's built, while the web client
  starts with moving all the fight rules.
- **Go 07 last.** Real streets are what most makes it look like Pokémon Go,
  but they bring an outside service, and the game works without them. no we need the streets I think. Certain netbeasts in the park, certain netbeasts in the jungle, certain netbeasts by the beach.
  Can we get bus stops? those could periodically give nets and potions. things like that 

## Decisions waiting on the user

Soonest first. Each is an **Ask** in its plan, with a default there.

| Before | Decision | Where | user input
|---|---|---|
| 3 | Phones that can't run ARCore; camera permission denied for good | `HOMEVISITS_PLAN/02-ar-foundation.md` | answered
| 5 | How the net thrown while walking works: the odds, and what a miss costs | The loose note in `NETBEASTS_PLAN.md` | answered
| 6 | What steps buy, and the daily cap | `NETBEASTS_GO_PLAN/02-step-bank.md` | answered
| 7 | A mode in the Netbeasts APK or its own APK ANSWER a mode inside Netbeasts; beside the Wilds or instead ANSWER beside; shared Aether ANSWER shared; the name ANSWER netbeasts go is fine | `NETBEASTS_GO_PLAN/README.md` | dont know if i updated that file yet directly but ive answered here
| 10 | Where the save and identity live; host or server | `NETBEASTS_PLAN.md` §3, §4 | answered
| 12 | Whether to use OpenStreetMap data | `NETBEASTS_GO_PLAN/07-streets-and-caches.md` | the default answers here are fine




## Keeping this current

- When a step lands, strike it here (or move the numbering on) in the same
  change that marks it done in its plan.
- A new plan gets a row in the first table and its steps a place in the
  order. Shared code it needs goes in the second table before anyone builds a
  second copy.
- This file never holds a step's detail. If a line here grows past a few
  sentences, it belongs in the plan.
