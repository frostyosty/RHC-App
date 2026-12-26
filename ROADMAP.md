# RHC roadmap

What to build next across the games. The detail lives in each plan; this file
only says what's in focus, where each plan stands, and what's shared.

**Current focus (agreed with the user 2026-12-27): Homevisits (`HOMEVISITS_PLAN/`).**
The other plans stay parked until Homevisits reaches a good stopping point.

## The plans

| Plan | Covers | Where it stands (2026-12-27) |
|---|---|---|
| `HOMEVISITS_PLAN/` | **Active focus.** The game in the female Gamers APK, in 12 steps | 01 built; 02 built (garden test passed, indoor test next); pure cores of 03, 04 and 06 built and tested; 3D cast & sculpt viewer built. APK still shows a placeholder until 04's `ar/BeatRunner` is wired up |
| `NETBEASTS_WEB_PLAN/` | *Parked.* The 3D Wilds in the website's Games tab (wasm, publish pipeline, shared battle rules, Supabase save/Aether, multiplayer), in 6 steps | 01 built (walks in desktop Chrome; Firefox/Safari/phone untried); 03 code done (`world/battle/Fight.kt` in `world-core`, APK/preview check pending); 02, 04–06 not started |
| `NETBEASTS_PLAN.md` | *Parked.* The Wilds phases 4–6 (fleeing, colossus, mounts), net-throw while walking, and ongoing art/FX | Phases 1–3 done (poacher/boss verified and pinned). Net thrown while walking + phases 4–6 still to build |
| `NETBEASTS_GO_PLAN/` | *Parked.* Netbeasts outdoors on foot, in 8 steps | 02 (step bank) and 05 (shared AR kit) built, waiting on their "Done when" checks / a walk test. Framing questions answered; 01, 03–04, 06–08 not started |

Desktop (`rhc-desktop/`) is mostly separate and can be worked on independently
at any time.

## Active focus: Homevisits

### Already built

- **01 Groundwork** — flavor split (`Flavor.kt`), Momentum instead of coins,
  placeholder home screen, `homevisits-core`. Needs its Codespace/emulator
  "Done when" check to mark done.
- **02 AR foundation** — built on the shared AR kit (`app/src/ar/`, Go 05):
  3D figures (`FigureRenderer`), flat quads (`QuadRenderer`), planes, surface
  heights (`SurfaceHeights`), tracking hints, stairs watch, and the hidden AR
  test screen with `[Export report]`. **Garden test passed (2026-12-19).**
- **03 House map (core)** — `homevisits-core/house/` and `save/`, fake-house
  tests passing.
- **04 First visit (core)** — `homevisits-core/story/` (beat contract,
  `FirstVisit`, `SessionLog`), tests passing.
- **06 Emotions engine (core)** — `homevisits-core/mind/`, rule/scenario/soak
  tests passing.
- **3D cast & sculpt viewer** — `figure-core` + `tools/figures/` with GLBs for
  the cast (`rachel`, `alfred`, `aroha`, `maya`, `ruth`, `sione`, `test`).

### Next up (in order)

1. **Indoor AR test on your phone (Homevisits 02).** Walk lounge → kitchen →
   bedroom (and try evening lighting), drop the figure/parcel/painting, tap
   `[Export report]`, and feed the results back into `02-ar-foundation.md`.
   The checklist is built into the slide-out **Checks** tab on the right edge
   of the AR test screen (`ArChecklist.kt`). This settles whether surface
   heights or plain-wall fallbacks need tuning before wiring up the full visit.
2. **Playable first visit (`ar/BeatRunner`, Homevisits 04) + narrow App Info
   Guardian window.** Wire the already-built `FirstVisit` core onto the AR kit
   (including `OUTSIDE` rooms like the garden/deck, agreed 2026-12-27) and
   add the 3-minute narrow Guardian window to our own App Info page if camera
   permission is permanently denied (agreed 2026-12-27). Replaces the
   placeholder welcome screen with the real onboarding (parcel at the door →
   kitchen bench → hang painting → knock → Rachel's tour), then play it
   through at home.
3. **Coming back (Homevisits 05).** On-device spot signatures and re-alignment
   so tomorrow the painting is still on the wall. Finishes the camera track.
4. **People track (Homevisits 07 → 08 → 09).** Conversations, visits &
   calendar, and messages + 2D visits (pure code, no phone needed — can run
   alongside 04/05 whenever we're waiting on a phone test). Step 09 also makes
   Homevisits playable on phones without ARCore.
5. **Bringing both tracks together (Homevisits 10 → 11 → 12).** Visitors
   walking your rooms in AR, shop & deliveries (spending Momentum), and the
   Homevisits-styled Guardian block screen.

### Alongside / housekeeping

- **Phone-free sim tool (`tools/homevisits_sim`).** Draws generated house plans
  (03), first-visit routes (04), and emotions-engine soak charts (06).
- **Quick sign-offs.** Run the Codespace "Done when" checks for Homevisits 01
  and Go 05 (shared AR kit) and mark them done in their plans.
- **Tweaking 3D faces.** Run `node tools/figures/viewer/serve.mjs`, open
  `http://localhost:5178`, pick someone on the cast shelf and tick **Sculpt**
  (click adds a soft blob, Alt-click carves; size/softness/mirror/Ctrl+Z/Clear;
  saves to `tools/figures/sculpts/<name>.json` and rebuilds in ~1.5 s). Press
  **Cast → APK** when happy.

### Open decisions for Homevisits

Soonest first. Each is an **Ask** in its plan, with a default proposed there.

| Before | Decision | Where |
|---|---|---|
| 04 | **First visit defaults:** free visiting hours (yes), parcel from Rachel (yes), optional first name (yes) | `HOMEVISITS_PLAN/04-first-visit.md` |
| 07 / 08 | **Tone & cast:** romance (none), faith content (light, never preachy), drama (gentle with friction), notifications (none), up to 2 visitors/day, rest of cast | `HOMEVISITS_PLAN/06-emotions-engine.md`, `08-visits-and-calendar.md`, `cast.md` |

## Parked plans (after Homevisits)

When returning to Netbeasts, the previously agreed priority order is:

1. **Netbeasts on the website (`NETBEASTS_WEB_PLAN/`):** verify step 03
   (`world/battle/` APK + preview build) and browser compatibility on step 01,
   then **02** (publish + website tab), **04** (full single-player web client),
   **05** (save/QR sync/Aether in Supabase), **06** (multiplayer server).
2. **Netbeasts outdoor game (`NETBEASTS_GO_PLAN/`):**
   - Finish the "Done when" checks and a short walk test for **Go 02** (step
     bank).
   - Build **net thrown while walking** (`NETBEASTS_PLAN.md` loose note) before
     Go 04.
   - **Go 01, 03, 04** (outdoors without camera) → **Go 06** (AR encounters on
     the shared kit) → **Go 07** (real streets/parks/jungles/beaches + caches
     including churches and bus stops; user wants streets included).
3. **Wilds phases 4–6 (`NETBEASTS_PLAN.md`):** fleeing, the red-wall colossus,
   mounts — then **Go 08** (together outdoors, which needs multiplayer + the
   colossus).

## What the games share

Build each of these once rather than duplicating across plans.

| Shared thing | Where it is today | Who needs it | Status |
|---|---|---|---|
| Camera & ARCore kit | `app/src/ar/` (`com.rockhard.blocker.ar`), built by both Gamers APKs | Homevisits, Netbeasts Go | Built (Go 05, 2026-10-16); needs Codespace checks |
| Drawing over the camera | `QuadRenderer` (billboards, wall pictures, floor decals) + `FigureRenderer` (`figure-core`, rigged 3D people) | Homevisits, Netbeasts Go | Built (Homevisits 02, 2026-12-19); verified outdoors on grass |
| Permissions past the Guardian | `PermissionGate` in `main` (`LocationEngine`, `CameraPermission`, `StepCounter`) | Location, camera, steps | Built (Go 05, 2026-10-16) |
| Decoding autogen GIFs | `world/SpriteBank.kt` | The Wilds, both camera games | Built |
| The fight rules | `world-core`'s `world/battle/` (`Fight.kt`) | Battle screen, Wilds, Go, web, multiplayer | Code done (Web 03, 2026-11-12); needs APK/preview check |
| Location fixes | `LocationEngine` (one fix at a time) | Weather, Wilds region, Go | Built; Go 01 adds continuous following |
| Daily play time & Nightfall | `AetherEngine` | All three games, web | Built on phone; Web 05 moves it to Supabase |
| Pure, tested cores & phone-free tools | `world-core` + `tools/world_preview`; `homevisits-core`; `figure-core` | All three | Cores built; `tools/homevisits_sim` and `tools/go_sim` still to make |
| Art & 3D cast | `sprite_studio/autogen`, `tools/figures/` | All three | Built; ongoing per game |

## Keeping this current

- When a step lands, update its status here in the same change that marks it
  done in its plan.
- A new plan gets a row in **The plans** and any shared code goes in **What the
  games share** before anyone builds a second copy.
- Keep step detail in the plan files, not here.
