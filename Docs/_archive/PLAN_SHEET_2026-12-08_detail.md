# One thing at a time (proposed 8 Dec, waiting for your view)

**The rule:** one item is open. It is finished completely, you drive it and say yes, then the next starts. No new building in any chat for another item meanwhile.

**Finished means:** real size, solid or breakable, nothing in a lane, far versions, speed measured, rain and night work, seen in the game, you have looked.

## 1. Trees on the whole corridor (in work now)
You drive it and say what looks wrong. I fix that before anything else.

## 2. Your five models (house, shops, puncture shop, backhoe, hay stack)
Put them at real places beside the road, wet in rain, lit at night, speed measured.

## 3. Vehicles, one by one
First the two that wait for your look (small hatchback, state bus): into the game, you drive past them. Then the next.

## 4. Menu and job map
The private copy goes into the game; you click through it.

## 5. Trailer shot 1 (dawn from the Almora road)

## Later, not started
Truck damage, animals, terraced fields, rivers, ponytail from GitHub, skills.

---

# 7 Dec night: A3b and D1-D3 built, waiting for your look. B and C still wait for your view

Tell me what to change, add or drop, by number. Building starts only after you approve. Times are my guesses.

## A. Hills for the trailer (5)

### Why
The hills are smooth and bare. The satellite map (ESA WorldCover 2021, measured over our square) says 68 % is trees, 27 % grass, 4 % crops.

**Settings (set once):**
- Season: **October, greener** (your choice, 7 Dec)
- Forest in patches where the map says, not solid green
- Speed to keep at 1080p: 60 fps highway, 45 fps hairpin (`PERFORMANCE.md`)
- Trees stay off the road and verge, and do not break
- First place: the hairpin above Kosi (trailer spot)

**A1. Roadside grass** - it looks far too tall
- Measure the game's grass, compare with a real roadside photo, set the height.
- Test: before / after picture. About 1 hour.

**A2. Forest ground layer** - forest floor near, dark green canopy colour far
- Code is ready and passes its tests; it has never run on the real map.
- Changes one material file (backup first) and adds one texture, about 22 MB.
- Test: before / after next to a real photo, frame time. About 1 to 2 hours.

**A3. Real trees on one 2 km stretch**
- Tree models we have: 5 pine, 4 deodar, 3 hemlock, 5 spruce, 12 broadleaf.
- Pick the mix from a forest source first (my guess: mostly pine). Source read: chir pine 900-1,500 m, banj oak forest 1,000-2,500 m ([Frontiers 2023](https://www.frontiersin.org/journals/forests-and-global-change/articles/10.3389/ffgc.2023.1193792/full)). The exact pine : oak share in the game is a design value.
- Same method as the old map (instanced trees).
- Test: no tree in any lane, pictures, frame time against the speed target. About half a day.
- **You look at it before anything more.**
- **Done 7 Dec, waiting for your look:** 25,063 trees. At the hairpin 9.6 -> 17.7 ms a frame (about 56 fps: inside 45, below 60). No trunk within 4.6 m of a road, no branch in the truck space. Trees are **not solid yet**. Against the photo the pines look like fir: too dense and dark, no tall bare trunks.

**A3b. Real chir pine** (your order, 7 Dec)
- You make it in Leonardo: rows 104 to 107 in `LEONARDO_SHEET.md`. I check it in the game next to the photo.
- The plan from here is approved only after the tree is right.
- **Arrived 7 Dec:** shape and trunk are right; the leaves are jagged flat pieces up close (48,000 triangles). **My proposal, not approved:** keep your trunk and branches, put your needle pictures (106) in place of the leaves and your bark (107) on the trunk, cut to about 13,000 triangles with far versions, then you look at it in the game.
- **Built 7 Dec night (your night order):** your trunk and bark, your needle pictures; 8,460 triangles near, 268 far. Hairpin now 12.5 ms a frame (old pine 17.7). Still unlike the photo: more broadleaf trees than the real slope has.

**A4. Trees on the whole corridor** - only after you like A3
- If it is too slow, thin the far trees. Time unknown until A3 is measured.

**A5. Trailer shot 1** - dawn from the Almora road
- Camera path (the tool already works), picture next to a real photo. About half a day.

**Not in this plan:** terraced fields, rock texture, rivers.

## D. Make the new things real (D1-D3 built 7 Dec night, waiting for your look)

**D1. Trees solid - done.** The 1,101 trees within 12 m of a road block the truck and never break. Further out they are still not solid.

**D2. House, shop row, puncture shop, backhoe - done.** Real size (my estimates), the truck stops against each. Not placed on the map yet.

**D3. Hay stack - done.** Breaks into 12 pieces when hit.

**Missing on D2 and D3:** wet look in rain, lights at night, frame cost not measured.

**D4. Monkey, mule, goat** - stand off the road and are never broken apart. Moving out of the way would be a new feature.

**D5. Truck damage** - I found no code for it. It needs its own plan.

## B. Ponytail from GitHub (3)

### What you should know
- Version 5.3.3, MIT licence. Runs its own scripts at chat start, every message and every helper, and keeps a cost log.
- Author's test: 45 % fewer written tokens against **no rules**. You already have ponytail rules, so expect much less.
- This chat: about 342 million tokens, 335 million of them re-reading history, 1.1 million writing.

**B1. Read its remaining scripts** - to see nothing sends data out

**B2. Install it** - how to add it in the desktop app is not checked yet; you may need to click it yourself

**B3. Remove my copy of the rules** - so they load only once

## C. Skills for repeated work (3)

**C1. Build and test** - build the game and run the self test

**C2. Muted picture** - take the editor lock, run the game silently, save the picture

**C3. Safe commit** - commit only my own files

## Your point 3
Your rules message ended with an empty "3.". Send it when you like.
