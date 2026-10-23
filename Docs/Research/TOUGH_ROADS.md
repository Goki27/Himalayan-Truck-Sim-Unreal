# Toughest roads of the Himalaya: where to put the hard missions and which region comes next

Written 2026-10-23 by the tough-roads research session (read-only web research plus our own map data; nothing downloaded, installed or pushed). Companions: [TOUGH_ROADS_DETAILS.md](TOUGH_ROADS_DETAILS.md) (one block per road with every fact and its source), pictures in `TOUGH_ROADS_pictures/`, scripts in `scratch/tough/` (`build_doc.py` rebuilds this file from the research files and the map numbers).

## Summary for the producer (10 lines)

1. **What we did.** We scored 58 roads (49 in the Himalaya, 9 world benchmarks) on one 0-100 "toughness" ruler: meeting oncoming trucks on a narrow road (20), grade and hairpins (20), drops beside the road (15), altitude and weather (15), landslides and closures (15), surface (10), remoteness (5). T5 = 70+, T4 = 55-70, T3 = 40-55, T2 = 25-40, T1 under 25.
2. **The worst road we found** is the Sach Pass road, Chamba - Killar in Pangi, Himachal (T 83.5): unmetalled above Bairagarh, 4,414 m, snow-shut about 7 months, and an SUV fell 500 m on 31 May 2026 (8 dead).
3. **Next come** Gunji - Lipulekh in Uttarakhand (78.5), Simikot - Hilsa in Nepal (78.5), Killar - Gulabgarh (77.5), then Zoji La, Shinku La, Spiti, Baralacha and Darchula - Tinkar (73-74): 11 Himalayan roads score 70 or more. For scale: old Yungas road 75, Dalton Highway 61, Stelvio 48, Transfagarasan 43.5; 25 of our 49 Himalayan roads are tougher than the Dalton Highway.
4. **Which area:** Himachal's Pangi - Lahaul - Spiti belt (4 of the 11 roads at 70+) and Uttarakhand's Kali - Vyas - Johar - Dhauli border valleys (3) are the toughest; Ladakh is hard through altitude and distance (5,000 m passes, 345 km without a fuel pump; 2 at 70+) rather than width; western Nepal has the unbuilt army tracks (2 at 70+) and the deadliest road, the Karnali Highway (917 deaths since 2014/15).
5. **How sure:** for 55 of 58 roads no source gave a steepest grade, and almost none gave a width or hairpin count, so those scores are judgement. The top group is robust, the order inside it is not: treat differences under 8 points as noise. Best-evidenced hard roads: Sach Pass, Zoji La, Baralacha - Sarchu, Spiti, Karnali Highway.
6. **Our own map:** we scored the prepared Uttarakhand network (30,139 km at real scale, 10-km stretches). Toughest districts: Chamoli, Himachal strip, Uttarkashi, Rudraprayag, Tehri; the plains districts stay at T1-T2. The toughest stretches are the Niti / Malari valley, the Nelong road and the Tibet-border tracks above 4,500 m.
7. **Real roads on the map:** the hardest Uttarakhand roads are in the data and the map index orders them like the research does (rank correlation 0.94 on 6 clean roads), but it reads about 31 points lower because widths come from road class and hazards are not in the data. Not usable yet: Lipulekh lies beyond the map's east edge, Munsiyari - Milam stops at Lilam, NH7 above Joshimath is cut off by a 16 km gap, Bhowali - Nainital has no direct link.
8. **Biggest finding about our own data:** the map's mountain roads are about 6 times straighter than the real ones (80-118 degrees of turning per km against 529-772 in OpenStreetMap; 90 hairpin-like bends in the whole network against at least 7,388 real hairpins on the same roads), and the carve flattens the ground beside them (median side slope 1.7 degrees against 22.5 natural). Hard roads will not feel hard until that is addressed.
9. **Region order:** Himachal first (Kinnaur - Spiti - Lahaul - Pangi, Manali - Baralacha, Sach Pass: the hardest road, real freight, and it touches our map at Kinnaur), Ladakh second (Zoji La, Manali - Leh; it needs two 309 km squares), western Nepal last (sparse data, few trucks). Only Himachal's height tiles needed a download (done 2026-10-23: all 64 SRTM tiles of the four regions are on D:, void-free).
10. **Hazards to build:** single-lane meetings with reversing, hairpin swing, slide debris and washouts with one-way gate windows, fords and snow by calendar, thin-air power loss, brake fade on long descents, fuel and rescue gaps (section 4 has the list).

## 1. The ruler: how toughness is measured

Same seven factors and weights for the real roads (Part 1) and for our map (Part 2). Each factor is rated 0-5 from fixed anchors; T = sum of weight x score / 5 (0 = a motorway, 100 = everything at its worst).

| Factor | Weight | Why it counts for a truck | 0 | 5 |
|---|---|---|---|---|
| W width and meeting | 20 | two-way traffic where two trucks cannot pass: reversing, lay-bys, stand-offs | 7 m+ two-lane with shoulders | under 3.5 m, no passing places, or convoy system |
| G grade and hairpins | 20 | gearbox, clutch and brake workload, brake fade, rollback | max grade under 5 %, no hairpins | 14 %+ or 50+ hairpins or over 10 per km on a climb |
| E exposure | 15 | what a mistake costs: unguarded drop beside the road | none | near-continuous sheer drop of 500 m+, no barrier |
| A altitude and weather | 15 | thin air (power loss), cold, ice, snow, fog | under 1,500 m, no snow | over 5,000 m or snow in most months |
| H hazards and closures | 15 | landslide, rockfall, flash flood, fords, avalanche; closures that strand a truck | rare | closed for months every year plus several active hazards |
| S surface | 10 | grip, tyre and suspension damage | smooth asphalt | unbuilt track, boulders, ice sheet |
| R remoteness | 5 | rescue time, fuel, repair, mobile network | within 30 km of a town | over 150 km, no network, permits |

Weights: meeting an oncoming truck on a road that cannot hold two is the thing that decides whether a hill road is playable, so width and grade / hairpins carry 20 each; the cost of a mistake (drop), the physics of altitude and the chance that the road is simply gone (slides, floods, snow) carry 15 each; surface 10 and remoteness 5 because they mostly multiply the others. Tiers: **T1** under 25 valley highway, **T2** 25-40 hill highway, **T3** 40-55 hard mountain road, **T4** 55-70 extreme, **T5** 70+ legendary. Roads are scored on their toughest continuous section of at least 20 km (named in the details file). The full anchor table is in `scratch/tough/research/SCHEME_AND_TEMPLATE.md`.

## 2. Part 1: real roads, ranked

Four research agents read the web in parallel (Uttarakhand, Himachal + Kishtwar, Ladakh + Kashmir, western Nepal + world benchmarks; about 110 searches and 200 page reads). Each road block has start / end coordinates, length, altitude, width, steepest grade, hairpins, surface, exposure, hazards, what trucks really do there and the sources: see [TOUGH_ROADS_DETAILS.md](TOUGH_ROADS_DETAILS.md). The columns W to R are the 0-5 factor ratings. Conf. = the agent's own confidence.

| # | ID | Road | Region | T | Tier | W | G | E | A | H | S | R | Conf. | Key fact |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | HP5 | Chamba - Sach Pass - Killar (Pangi) | Himachal | **83.5** | T5 | 4.5 | 3.5 | 4 | 4 | 5 | 4 | 4.5 | medium | unmetalled above Bairagarh, 4,414 m, snow-shut about 7 months; SUV fell 500 m on 31 May 2026 (8 dead) |
| 2 | NP3 | Simikot - Nara La - Hilsa (Humla) | W Nepal | **78.5** | T5 | 4.5 | 3 | 3 | 4.5 | 4.5 | 4 | 4.5 | low-medium | army track to 4,600 m; first linked to the national network 6 Jul 2025; snow-shut over 5 months |
| 3 | UK3 | Gunji - Kalapani - Lipulekh pass | Uttarakhand | **78.5** | T5 | 4 | 3 | 4 | 5 | 4.5 | 3 | 4 | low | BRO road to about 5,100 m, opened 2020; how far trucks go in 2026 is unclear; winter closed; 61 hairpins on one sector (single tourist source) |
| 4 | HP6 | Killar - Gulabgarh link + Kishtwar - Paddar | Himachal / J&K | **77.5** | T5 | 5 | 3 | 4.5 | 2.5 | 4 | 4 | 4.5 | low-medium | "as wide as an SUV", no guardrails, reversing hundreds of metres; yatra road alone scores 63 |
| 5 | WB1 | North Yungas Road, Bolivia (old road) | World | **75.0** | T5 | 5 | 2.5 | 5 | 4 | 3 | 4 | 1 | medium | about 3 m wide, 600 m drop, no barrier; trucks use the 2006 bypass (T about 43) |
| 6 | HP2 | Spiti: Kaza - Kunzum La - Batal - Chhatru | Himachal | **73.5** | T5 | 3.5 | 3 | 3 | 4 | 5 | 4 | 3.5 | medium-low | Kunzum 4,551 m, 15 hairpins Batal - Kunzum, runs on the riverbed, closed 6-9 months |
| 7 | LK1 | Zoji La: Srinagar - Sonamarg - Drass (NH1) | Ladakh / Kashmir | **73.5** | T5 | 4.5 | 3 | 4 | 4 | 4.5 | 2.5 | 1 | medium | 3,528 m; one-way date / time windows, trucks are the last to be let through; 27 Mar 2026 avalanches killed 7; tunnel due about 2028 |
| 8 | LK12 | Padum - Shinku La - Darcha (Zanskar road) | Ladakh / Kashmir | **73.5** | T5 | 4 | 3 | 3 | 5 | 4 | 2.5 | 4.5 | low-medium | 5,091 m, single lane; opened to all vehicles 10 May 2026; tunnel due 2028 |
| 9 | NP5a | Darchula - Tusarpani - Tinkar army track | W Nepal | **73.5** | T5 | 4.5 | 3 | 3.5 | 2.5 | 4 | 4.5 | 4.5 | low | 79 km, mostly unbuilt; vehicles reached Rangthal by Jan 2026 |
| 10 | HP4 | Darcha - Baralacha La - Sarchu (Manali-Leh, HP end) | Himachal | **73.0** | T5 | 4 | 2 | 3 | 4.5 | 5 | 3.5 | 4.5 | medium | to 4,850 m, mostly single lane, alternate-day one-way, 26 avalanche sites; fuel gap about 345 km |
| 11 | UK4 | Gunji - Kuti - Jolingkong (Adi Kailash) | Uttarakhand | **71.0** | T5 | 4 | 3 | 3.5 | 4 | 3.5 | 3 | 4 | low | about 33 km to 4,500 m; snow still on the road 30 Sep - 2 Oct 2026; supply spur |
| 12 | UK5 | Munsiyari - Bilju - Milam (Johar valley) | Uttarakhand | **70.5** | T5 | 4 | 3 | 4 | 2.5 | 4 | 3.5 | 4 | low-medium | 65 km planned, only part built; Bilju nala flood stopped army trucks 10 Jul 2026 |
| 13 | NP1b | Kagbeni - Lo Manthang - Korala (Mustang) | W Nepal | **69.0** | T4 | 3.5 | 3 | 3 | 4 | 3.5 | 4 | 3.5 | low-medium | 4,660 m; gravel and stream beds; container trucks to the China border since 2023 |
| 14 | UK2 | Dharchula - Gunji (BRO Kailash road) | Uttarakhand | **68.5** | T4 | 4 | 3 | 4.5 | 2 | 4 | 3 | 3 | low-medium | about 75 km, mostly single lane cut into near-vertical rock; slides 3 Aug + 2 Oct 2026 held 350+ pilgrims at Dharchula |
| 15 | HP12 | Tandi - Udaipur - Tindi - Killar (Pangi lifeline) | Himachal | **68.0** | T4 | 4 | 2 | 3.5 | 3 | 5 | 3 | 3.5 | low-medium | single lane, hanging rocks, cut off 6-7 months by snow and nullahs |
| 16 | NP4 | Tallu - Tripurakot - Dunai (Dolpo) | W Nepal | **67.5** | T4 | 4 | 2.5 | 3.5 | 2 | 4.5 | 4 | 3.5 | low-medium | army earth road; unbridged rivers cut it about 6 months a year |
| 17 | LK8 | Darbuk - Shyok - Daulat Beg Oldi | Ladakh / Kashmir | **67.0** | T4 | 3 | 2.5 | 3 | 5 | 4 | 2 | 5 | low | T-70 bridges, to 5,000 m+, landslide stretch at Shyok; army logistics |
| 18 | NP2 | Karnali Highway Surkhet - Jumla | W Nepal | **66.5** | T4 | 4 | 3 | 4 | 2 | 4 | 3 | 2.5 | medium | 232 km, about 5 m wide, 917 deaths since FY 2071/72, 39-49 closure days a year |
| 19 | LK4 | Leh - Chang La - Tangtse (Pangong) | Ladakh / Kashmir | **66.0** | T4 | 3 | 3 | 3 | 5 | 3 | 3 | 3 | low | 5,360 m; steep asphalt, slush and dirt 10-15 km each side |
| 20 | UK6 | Joshimath - Malari - Niti (Dhauli valley) | Uttarakhand | **66.0** | T4 | 3.5 | 2.5 | 4 | 3 | 4.5 | 2.5 | 2.5 | low-medium | Tamak Nala bridge lost Aug 2025 and again 10 Aug 2026 (17 villages cut) |
| 21 | LK2 | Leh - Manali highway, Ladakh half | Ladakh / Kashmir | **64.0** | T4 | 2 | 3 | 3 | 5 | 3 | 3 | 5 | medium-low | 21 Gata Loops, Tanglang La 5,328 m, 345-365 km without a fuel pump, open about mid-May to Nov |
| 22 | LK10a | Bandipora - Razdan Pass - Gurez | Ladakh / Kashmir | **64.0** | T4 | 3.5 | 3 | 3 | 3.5 | 4 | 2 | 2.5 | low-medium | 3,556 m; shut 3-4+ months; no network, no medical |
| 23 | WB8 | G318 Nu River "72 bends", Tibet | World | **64.0** | T4 | 2.5 | 4 | 3.5 | 4 | 3.5 | 1.5 | 2 | low | freight artery; trucks sweep the whole road at the bends; Yela pass 4,600+ m |
| 24 | LK3 | Leh - Khardung La - Diskit | Ladakh / Kashmir | **63.0** | T4 | 3 | 3 | 3 | 5 | 3 | 2.5 | 1 | medium-low | 5,359 m (the 5,602 m on signs is wrong); army trucks, buses, taxis; snow stopped traffic 25 Aug 2025 |
| 25 | NP6 | Nagma - Gamgadhi (Rara) | W Nepal | **63.0** | T4 | 3.5 | 3 | 3 | 3 | 3.5 | 3 | 2.5 | low | gravel; Bulbule snow and slide closures |
| 26 | LK5 | Pangong shore + Merak - Chushul - Tsaga La | Ladakh / Kashmir | **62.5** | T4 | 4 | 2 | 1.5 | 4 | 3 | 4 | 5 | low-medium | dirt, quicksand, no network; army only |
| 27 | LK11 | Likaru - Mig La - Fukche | Ladakh / Kashmir | **61.5** | T4 | 3 | 2.5 | 2.5 | 5 | 3 | 1.5 | 5 | low | 5,913 m, 64 km, BRO "highest road" Oct 2025; almost no geometry published |
| 28 | HP3 | Old Rohtang road (Manali - Rohtang La - Koksar) | Himachal | **61.0** | T4 | 3 | 2.5 | 3 | 3.5 | 4.5 | 2.5 | 1 | low-medium | 3,978 m, continuous hairpins; the Atal Tunnel (T 23.5) now takes most heavy traffic |
| 29 | LK7 | Kargil - Pensi La - Padum (NH301, Zanskar) | Ladakh / Kashmir | **61.0** | T4 | 4 | 1.5 | 2.5 | 3 | 4 | 3 | 4.5 | low-medium | 230 km without fuel, mostly unpaved, open about 6-7 months |
| 30 | NP1 | Beni - Jomsom - Muktinath (Kali Gandaki) | W Nepal | **61.0** | T4 | 3 | 2.5 | 3.5 | 3 | 4 | 3 | 1.5 | medium | Sep 2026 floods: 50+ blocked places, 10 washouts, about 500 containers waiting |
| 31 | WB5 | Dalton Highway (Haul Road), Alaska | World | **61.0** | T4 | 2 | 3.5 | 1.5 | 4.5 | 3.5 | 3 | 4.5 | medium | 666 km, mostly gravel, 160-250 trucks a day, 12 % at Atigun, 240 miles without services |
| 32 | LK10b | Kishtwar - Sinthan Top - Kokernag (NH244) | Ladakh / Kashmir | **60.5** | T4 | 3 | 3 | 3 | 3.5 | 4 | 2 | 1 | low | 3,784 m; open 10:00-14:00 only in Jan 2026, closed 5-6 months |
| 33 | WB3 | Tibet - Nepal Friendship Highway | World | **59.5** | T4 | 1.5 | 3 | 3 | 5 | 4 | 1.5 | 2.5 | low-medium | four passes above 5,000 m, 3,600 m descent to the border; freight corridor |
| 34 | WB4 | Pamir Highway M41, Tajikistan | World | **58.5** | T4 | 2 | 2 | 3 | 4.5 | 3.5 | 3 | 3.5 | low-medium | Ak-Baital 4,655 m; Chinese cargo trucks; 310 km Khorog - Murghob |
| 35 | LK6 | Chisumle - Umling La - Demchok | Ladakh / Kashmir | **58.0** | T4 | 3 | 2 | 2 | 5 | 3 | 1.5 | 5 | low | 5,798 m, 52 km paved, Guinness record 2021; border zone |
| 36 | WB9 | Kolyma "Road of Bones", Russia | World | **57.5** | T4 | 2 | 1.5 | 2 | 5 | 3.5 | 3.5 | 5 | low-medium | about 2,000 km gravel; trucks run in groups of 4-5; minus 70 C |
| 37 | HP11 | Chamba - Bharmour - Holi | Himachal | **57.0** | T4 | 3 | 2 | 3.5 | 2 | 4.5 | 2.5 | 2 | low-medium | 2025 flood: stretches of road "disappeared into the Ravi"; Holi cut off two months in 2024 |
| 38 | HP7 | Karcham - Sangla - Chitkul (Baspa valley) | Himachal | **56.5** | T4 | 3.5 | 2 | 3 | 3 | 3.5 | 2 | 2 | low-medium | to 3,450 m, sharp turns, widening needed; single access road |
| 39 | HP8 | Khab - Nako - Sumdo - Tabo (NH505) | Himachal | **56.5** | T4 | 3 | 2.5 | 3 | 3 | 3.5 | 2 | 2 | medium-low | switchbacks to Nako; the only apple / LPG diversion when NH5 shuts |
| 40 | UK8 | NH7 Joshimath - Badrinath - Mana | Uttarakhand | **56.5** | T4 | 3 | 2 | 3.5 | 3 | 4 | 2 | 1 | low-medium | one-way gate system; 28 Feb 2025 avalanche at Mana killed 8; closed in winter |
| 41 | UK9 | NH34 Uttarkashi - Gangotri (+ Nelong spur) | Uttarakhand | **55.0** | T4 | 2.5 | 2 | 3.5 | 3 | 4 | 2 | 1.5 | medium | Dharali flood 5 Aug 2025 cut the road 12 days to Dharali, 3+ weeks to Harsil; Nelong spur SUV-only |
| 42 | HP13 | Banjar - Jalori Pass (NH305) | Himachal | **54.0** | T3 | 3 | 2.5 | 3 | 2.5 | 3 | 2.5 | 1.5 | low | tourist road: narrow, potholes, no crash barriers |
| 43 | UK13 | Chakrata - Tuni - Hanol, Mori - Sankri | Uttarakhand | **53.0** | T3 | 3.5 | 2.5 | 3.5 | 1.5 | 2.5 | 2.5 | 1.5 | low | narrow district road; repeated 70-100 m vehicle falls (13 dead in one crash) |
| 44 | HP1 | NH5 Kinnaur cliff road (Nigulsari - Peo - Pooh) | Himachal | **52.0** | T3 | 3 | 1 | 4 | 2 | 4 | 2 | 2 | medium-low | cliff-cut Sutlej gorge; night ban 20:00-05:00; closed 10 days in Sep 2023, 6 days Oct 2023; apple and LPG trucks |
| 45 | UK11 | Pithoragarh - Berinag - Thal - Munsiyari | Uttarakhand | **51.0** | T3 | 3 | 2.5 | 3 | 1 | 3.5 | 2.5 | 1.5 | low | 3 Aug 2025: 28 roads shut, Munsiyari tehsil cut off; scored from closures and road class only |
| 46 | WB2 | Karakoram Highway to Khunjerab | World | **50.5** | T3 | 1.5 | 1.5 | 3 | 4 | 4 | 1.5 | 2.5 | medium | 4,714 m; China - Pakistan trade trucks; heavy vehicles barred 30 Nov - 1 May |
| 47 | UK15 | NH134 Dharasu - Barkot - Jankichatti (Yamunotri) | Uttarakhand | **50.5** | T3 | 2.5 | 2 | 3.5 | 1.5 | 4 | 2 | 1.5 | low-medium | Silai Bend cloudburst Jun 2025; Syanachatti slide closed it 3 days on 12 Jul 2026 |
| 48 | NP5b | Dadeldhura - Baitadi - Khalanga (Mahakali Hwy) | W Nepal | **48.5** | T3 | 3 | 2.5 | 3 | 1.5 | 3 | 1.5 | 1 | low | narrow paved road; a bus fell 200 m killing 13 (Feb 2026) |
| 49 | WB7 | Stelvio Pass, Italy | World | **48.0** | T3 | 2.5 | 4 | 2.5 | 2 | 2 | 1 | 0.5 | medium | 48 hairpins on the north side, 7.5 % mean, 2,757 m; truck rules unverified |
| 50 | UK1 | NH9 Tanakpur - Pithoragarh - Dharchula | Uttarakhand | **47.5** | T3 | 2.5 | 2.5 | 3 | 1 | 3.5 | 2 | 1 | low-medium | Kali gorge; 2021 Dobat washout, slides Dec 2024 / Aug 2025; being widened to two lanes |
| 51 | UK10 | Rudraprayag - Gaurikund (Kedarnath road) | Uttarakhand | **47.0** | T3 | 2.5 | 2 | 3 | 1 | 4 | 2 | 1 | medium | Munkatiya slide zone: 30 Jul 2025 washout, three slides 19 May 2026, pilgrims walked up to 22 km |
| 52 | UK14 | Bageshwar - Kapkot - Khatariya (Pindari) | Uttarakhand | **45.5** | T3 | 3.5 | 2 | 2.5 | 1 | 2 | 2.5 | 2 | low | PMGSY village road, almost no road facts found |
| 53 | LK9 | Leh - Mahe - Nyoma - Loma - Hanle | Ladakh / Kashmir | **44.5** | T3 | 2.5 | 1 | 1 | 4 | 2.5 | 1.5 | 5 | low-medium | paved plains road at 4,500 m; remote, little network |
| 54 | WB6 | Transfagarasan, Romania | World | **43.5** | T3 | 2 | 3 | 3 | 2 | 2 | 1 | 0.5 | low | tourist road, closed Nov - Jun; trucks over 3.5 t barred (unverified) |
| 55 | UK7 | NH7 Rishikesh - Joshimath (Char Dham) | Uttarakhand | **39.5** | T2 | 1.5 | 1.5 | 3 | 1 | 4 | 1.5 | 0.5 | medium | 55 slide-prone zones (UDMA 2024); closures of hours to a day every monsoon |
| 56 | HP9 | Shimla - Rampur - Wangtu (NH5, reference) | Himachal | **38.0** | T2 | 1.5 | 1.5 | 2.5 | 2 | 3.5 | 1 | 0 | low-medium | mostly wide; slide closures 2023 and 2025 |
| 57 | UK12 | NH109 Kathgodam - Nainital / Almora (baseline) | Uttarakhand | **31.5** | T2 | 1.5 | 1.5 | 2.5 | 1 | 2 | 1.5 | 0 | low-medium | the gentle hero road of the traffic plan; good asphalt, tourist traffic, a few slide closures |
| 58 | HP10 | Kullu - Manali (calibration) | Himachal | **27.0** | T2 | 1 | 0.5 | 1.5 | 1 | 3.5 | 1.5 | 0 | medium | two-lane since 2019; Manali was cut off 21 days in 2025 |

Notes: WB = world benchmark; HP6 mixes the Killar link (T 77.5) and the Kishtwar - Paddar yatra road (63); HP3 is the old Rohtang road, the Atal Tunnel route scores 23.5; WB1 is the old Yungas road, trucks use the 2006 bypass (about 43). Where a number was not found the agent rated from the terrain class and marked it [est] / [mem] in the details file.

### By region

| Region | Roads | Mean T of the top 3 | Roads at 70+ | Roads at 65+ | Toughest | Toughest with medium+ confidence |
|---|---|---|---|---|---|---|
| Uttarakhand | 15 | 73.3 | 3 | 5 | UK3 Gunji - Kalapani - Lipulekh pass (78.5) | UK9 NH34 Uttarkashi - Gangotri (+ Nelong spur) (55.0) |
| Himachal + Kishtwar / Paddar | 13 | 78.2 | 4 | 5 | HP5 Chamba - Sach Pass - Killar (Pangi) (83.5) | HP5 Chamba - Sach Pass - Killar (Pangi) (83.5) |
| Ladakh + Kashmir | 13 | 71.3 | 2 | 4 | LK1 Zoji La: Srinagar - Sonamarg - Drass (NH1) (73.5) | LK1 Zoji La: Srinagar - Sonamarg - Drass (NH1) (73.5) |
| Western Nepal | 8 | 73.7 | 2 | 5 | NP3 Simikot - Nara La - Hilsa (Humla) (78.5) | NP2 Karnali Highway Surkhet - Jumla (66.5) |

The world ruler for the game: Transfagarasan 43.5, Stelvio 48.0, Dalton Highway 61.0, Friendship Highway 59.5, Pamir 58.5, Kolyma 57.5, Karakoram 50.5, G318 Nu River 64.0, old Yungas road 75.0. A famous tourist pass is therefore about 45-50, a hard working truck route 55-65, an army track or unbuilt border road 70-80. The benchmark agent also gave plausible ranges (for example Yungas 62.5-85, Dalton 52-71): see the details file.

### What the research says about trucks on these roads

- **Time windows decide who drives.** Zoji La: one-way by date and time, odd / even days, heavy goods vehicles are the last class let through after a closure (23 Mar 2026: light vehicles only); Joshimath - Badrinath: 30-minute alternating gate windows since 30 May 2026; Nigulsari on NH5: closed 20:00-05:00; Kishtwar - Sinthan Top: 10:00-14:00 in Jan 2026; Darcha - Sarchu: alternate days after the mid-May 2026 connection; Nelong valley: back at the check post before about 17:00.
- **Seasons are a calendar, not a weather roll.** Manali - Leh connected mid-May 2026, unrestricted from 1 Jun, winter closure order 20 Nov 2025; Sach Pass operational until 15 Oct; Shinku La opened to all vehicles on 10 May 2026; Kunzum, Razdan and Sinthan close for 3-9 months.
- **Army and BRO are the traffic** on the highest roads (Zoji La convoys, Lipulekh, DS-DBO, Mig La), civilians follow after joint inspection; the real freight is on the lower ones: apple and LPG trucks on NH5 / NH505, food and fuel on the Karnali Highway (917 deaths since FY 2071/72), containers to the China border on the Mustang road (about 500 waiting after the Sept 2026 floods).
- **Nobody tows you.** No civilian recovery network was found on any high road: BRO is the de facto rescue, fuel gaps are 345-365 km (Manali - Leh) and 230 km (Kargil - Padum), mobile network is absent on most border roads.
- **Single bridges and nullahs are the weak links:** Tamak Nala bridge (Malari road) lost twice, Chishoti bridge replaced by a Bailey bridge in 12 days, Limchigad Bailey bridge after the Dharali flood, unbridged fords on Sach Pass, Baralacha and the Dolpo road.

## 3. Part 2: our own map (prepared Uttarakhand network)

### 3.1 Method

Input: `scratch/uk_out/uk68/net_prepared.json` (25,954 roads, 18,168 junctions), the carved and the natural height grids of `Data/Generated/uttarakhand/`, OSM places / admin / rivers and the original OSM geometry (`Data/Raw/osm/uttarakhand/roads.json`). Pure Python + numpy; scripts `tough_samples.py`, `tough_osm_curve.py`, `tough_score.py`, `tough_report.py`, `tough_compare.py` in `scratch/tough/`.

- Roads are joined into 8,735 through roads (at every junction the two ends with the smallest turn, same ref and class first, at most 50 degrees), sampled every 1 game metre (19 m real): 1,586,243 samples = 30,139 km real.
- Every 10 km real (526 game m, step 2 km) of every through road is a **stretch**; its T is computed from the same seven factors. A sample gets the mean T of the stretches that cover it. Districts and valleys use the samples of NH, SH, MDR, ODR and VIL roads (tracks are listed separately).

| Factor | Map input | Rating 0-5 |
|---|---|---|
| W width | real carriageway by class from `Tools/roads/roadspec.py` (IRC:73, IRC:SP:48, PMGSY): NH 7.0, SH 5.5, MDR 3.75, ODR 3.75, VIL 3.0, TRK 2.6 m; OSM `lanes` and dual carriageways override. The width stored in `net_prepared.json` is the widened game width and is not used | 5 x (7 - width) / 4, clamped |
| G grade and hairpins | max of: P90 of the real grade (profile of the prepared road, over +-76 m) rated 3 % = 0, 7 % = 2, 12 % = 4, 15 % = 5; hairpins per km and sharp bends per km from the **original OSM geometry** (hairpin = 150 degrees of turning inside 80 m, sharp bend = 60 degrees inside 40 m) rated 0.25 hairpins/km = 2, 0.75 = 3, 1.5 = 4, 2.5 = 5 and 5 bends/km = 2, 10 = 3, 20 = 4, 35 = 5 | max of the three |
| E exposure | steepest falling side slope of the **natural** ground (base height grid) 76 and 152 real m to either side of the road: 10 degrees = 0, 30 = 2, 45 = 4, 55 = 5; tunnels 0 | stretch mean |
| A altitude | P90 of the road altitude (game z x 10): 1,200 m = 0, 3,000 m = 2, 4,000 m = 3, 5,250 m = 5 | per stretch |
| H hazards | 10 parts steepest rising slope above the road (rockfall / landslide proxy: 20 degrees = 0, 36 = 3, 52 = 5) + 5 parts bridge / tunnel density per km (0.3 per km = 1.5, 1 = 4) | weighted |
| S surface | OSM `surface` tag (asphalt 1, paved 1.2, gravel 3.2, unpaved 3.8, ground 4), otherwise class default (NH 1.0 ... VIL 3.0, TRK 4.2) | stretch mean |
| R remoteness | road distance to the nearest town or city (OSM place, 140 of them) over the junction graph; 15 km = 0, 45 = 1, 80 = 2, 125 = 3, 175 = 4 | stretch mean |

Why the natural ground and the original geometry are used: the carve flattens the ground beside every road (median steepest side slope within 150 m real: 1.7 degrees carved against 22.5 natural on 5,961 km of mountain road) and the prepared roads keep one vertex every 95 m real and smoothing of 3-6 game m, which erases hairpins. The carved slope is kept as a second number (column E-game in `report.json`).

Known limits of the index: class-based width (a BRO road tagged primary scores W 2, the real road is single lane), no hazard data (slides, floods, snow), no weather, grade is design-limited in the prepared profile, only 140 towns for remoteness. The map index therefore reads low on the roads that matter most (see 3.5); use it to rank and to find places, not as an absolute difficulty.

### 3.2 The map

![map overview](TOUGH_ROADS_pictures/map_overview.png)

Whole 309 km square, roads coloured by tier (green T1, yellow T2, orange T3, red T4, violet T5; NH to ODR always drawn, VIL and TRK only from T 40), numbers = the top stretches below (white squares 1-20 roads NH to ODR, blue squares 21-30 village lanes). Road km at real scale by tier (NH to VIL): T1 9,278, T2 13,672, T3 4,592, T4 105, T5 0. Window T: median 29.4, P90 42.0, P99 52.8, maximum 62.0. Nothing reaches T5 on the map and only 105 km reach T4.

North-east quarter (Kali, Johar, Dhauli, Niti valleys and the Tibet-border tracks), 8 game m per pixel:

![north east](TOUGH_ROADS_pictures/map_north_east.png)

North-west quarter (Garhwal: Bhagirathi, Alaknanda, Mandakini, Yamuna, Tons):

![north west](TOUGH_ROADS_pictures/map_north_west.png)

### 3.3 Top 20 stretches of 10 km (NH, SH, MDR, ODR; 20 km apart)

| # | T | Where (lat, lon) | Near | Road | Alt max m | Hairpins per 10 km | W | G | E | A | H | S | R | Researched road on it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | **52.6** | 30.917, 79.980 | Barahoti (8.5 km), pass Tunjun La (4.3 km); (outside India polygons: Nepal / Tibet) | ODR Tunjun La road | 4957 | 10.8 | 4.1 | 3.4 | 0.7 | 4.3 | 0.5 | 2.2 | 1.7 | - |
| 2 | **52.0** | 29.998, 80.571 | Chhirkala (2.1 km) | ODR Narayan Ashram Road | 2011 | 0.2 | 4.3 | 2.4 | 2.7 | 0.9 | 3.0 | 2.4 | 0.4 | UK2 |
| 3 | **50.7** | 31.166, 79.498 | Nilapani (33.6 km); (outside India polygons: Nepal / Tibet) | ODR Mana Pass road | 5285 | 1.0 | 4.1 | 1.2 | 1.1 | 5.0 | 0.7 | 3.8 | 1.4 | - |
| 4 | **49.6** | 31.301, 79.127 | Pulam Sumda (0.7 km) | ODR NH134A | 4517 | 0.0 | 4.2 | 2.4 | 0.1 | 3.6 | 2.0 | 2.4 | 1.3 | - |
| 5 | **49.0** | 31.012, 79.379 | Raj Paro (13.9 km), peak Balbala West (3.4 km) | MDR Mana Pass Road | 5424 | 5.4 | 4.1 | 2.6 | 0.2 | 5.0 | 0.8 | 1.8 | 0.8 | - |
| 6 | **48.0** | 30.579, 79.776 | Markura (0.8 km), pass Nandi Kund Khal (6.3 km) | ODR NH107B | 2552 | 7.5 | 4.1 | 3.0 | 0.7 | 1.5 | 2.8 | 2.2 | 0.5 | - |
| 7 | **47.6** | 31.273, 77.998 | Pokhar (0.6 km), peak Holondi 1 (4.1 km) | ODR  | 2679 | 6.2 | 4.1 | 2.7 | 1.8 | 1.6 | 1.9 | 2.2 | 0.1 | - |
| 8 | **47.5** | 30.027, 80.038 | Liti (2.2 km), pass Pass (2.8 km) | ODR  | 2146 | 6.9 | 4.1 | 2.9 | 2.0 | 1.1 | 1.7 | 2.3 | 0.2 | - |
| 9 | **47.1** | 30.166, 79.618 | Kuling (0.7 km), pass Pass (3.6 km) | ODR  | 2434 | 3.2 | 4.1 | 2.1 | 2.2 | 1.4 | 1.5 | 3.2 | 0.4 | - |
| 10 | **46.3** | 29.492, 79.378 | Rikholi (1.5 km), peak Badantoll (1.5 km) | ODR Kunjakharak Road | 2437 | 2.0 | 4.1 | 1.9 | 2.3 | 1.4 | 1.2 | 3.8 | 0.0 | - |
| 11 | **46.2** | 31.075, 78.956 | Hindoligad (0.6 km), peak Chagle (5.4 km) | ODR NH134A | 3389 | 3.1 | 4.1 | 2.1 | 0.9 | 2.4 | 2.5 | 2.2 | 0.0 | - |
| 12 | **46.1** | 30.121, 80.846 | Chhiyalekh (0.8 km) | SH NH9 Adi Kailash Parvat road | 3226 | 13.7 | 1.9 | 5.0 | 1.3 | 2.2 | 1.6 | 1.2 | 1.1 | UK2 |
| 13 | **46.0** | 30.620, 78.495 | Chaundiyargaon (0.6 km), pass Chaurangi Khal (2.9 km) | MDR SH 15 | 2308 | 2.0 | 4.1 | 3.6 | 1.2 | 1.3 | 1.9 | 1.0 | 0.3 | UK15 |
| 14 | **45.5** | 30.749, 78.182 | Badhina (0.3 km), peak Bahak (4.2 km) | ODR  | 2103 | 7.6 | 4.1 | 3.0 | 1.8 | 1.1 | 1.4 | 2.2 | 0.0 | - |
| 15 | **45.5** | 30.391, 78.831 | Chirbhattiya (0.6 km), peak Ratkot Tibba रतकोट तिब्बा (0.3 km) | MDR SH 15 | 2060 | 5.1 | 4.3 | 3.2 | 1.5 | 1.0 | 1.1 | 1.9 | 0.7 | - |
| 16 | **45.0** | 29.535, 79.832 | Tikar (0.5 km) | ODR  | 1643 | 8.5 | 4.1 | 3.1 | 1.3 | 0.5 | 0.6 | 3.8 | 1.4 | - |
| 17 | **44.5** | 29.638, 79.068 | Basnauli (0.3 km), pass Bironkhal (3.8 km) | MDR  | 1394 | 9.3 | 4.3 | 3.2 | 1.7 | 0.2 | 1.5 | 2.1 | 0.0 | - |
| 18 | **44.3** | 30.653, 77.930 | Tagari (0.4 km), pass Birmau Kandi pass (2.6 km) | ODR  | 1981 | 7.5 | 4.1 | 3.0 | 1.8 | 0.9 | 1.2 | 2.2 | 0.0 | - |
| 19 | **44.1** | 29.966, 78.592 | Musthakhal (0.6 km), pass Musthakhal (0.6 km) | MDR  | 1782 | 2.4 | 4.3 | 2.4 | 1.8 | 0.7 | 0.9 | 2.1 | 2.5 | - |
| 20 | **44.0** | 29.306, 80.507 | Chanali (3.0 km); (outside India polygons: Nepal / Tibet) | ODR 73DR001 | 1499 | 16.9 | 4.3 | 4.2 | 0.7 | 0.3 | 0.8 | 2.4 | 0.0 | - |

Reading it: the list is the toughest places of the data, not the toughest named roads: #2 is the Narayan Ashram road above Tawaghat, #4 and #11 the Nelong road (NH134A, UK9), #5 the BRO road to Mana Pass (5,424 m, UK8 spur), #6 the Malari road (NH107B, UK6), #12 the Adi Kailash road at Chhiyalekh (UK2 / UK4); #1 and #3 are Tibet-side roads (Tunjun La, Mana Pass) that exist in OpenStreetMap beyond the border and score on altitude. Stretches in the list are 44-53 because no road on the map reaches T4 over 10 km (class-based width and no hazard data, see 3.1).

Village lanes (VIL, 21-30) and tracks (TRK) in the same way:

| # | T | Where (lat, lon) | Near | Class | Alt max m | Hairpins per 10 km | W | G | E | A | H | S | R |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 21 | 62.0 | 30.703, 79.962 | Girthi Dobala (2.4 km), pass Surans Ka Dura (3.9 km); Chamoli | VIL | 3374 | 5.4 | 5.0 | 2.6 | 1.4 | 2.3 | 3.9 | 3.7 | 1.4 |
| 22 | 58.7 | 30.838, 79.814 | Raj Shin (6.8 km), peak Geldhung (7.0 km); Chamoli | VIL | 4179 | 5.9 | 5.0 | 2.7 | 1.8 | 3.2 | 2.0 | 3.0 | 1.0 |
| 23 | 56.3 | 31.300, 78.535 | Rani Kanda (3.4 km), peak P. 6465 (5.9 km); Himachal Pradesh | VIL | 4072 | 0.0 | 5.0 | 2.4 | 1.3 | 3.1 | 1.4 | 3.8 | 1.8 |
| 24 | 55.6 | 30.427, 79.210 | Thalgarh (0.4 km), peak Chandrasila (6.6 km); Chamoli | VIL | 2202 | 15.6 | 5.0 | 4.1 | 1.5 | 1.1 | 1.3 | 3.8 | 0.0 |
| 25 | 55.5 | 30.677, 80.293 | Sumnath (13.9 km), pass Kio Dhura (6.4 km); (outside India polygons: Nepal / Tibet) | VIL | 5069 | 7.7 | 5.0 | 3.0 | 0.5 | 4.5 | 0.0 | 3.0 | 2.4 |
| 26 | 54.8 | 30.125, 79.685 | Ukhaldhar (1.0 km), pass Pass (2.6 km); Chamoli | VIL | 2025 | 2.2 | 5.0 | 2.4 | 2.7 | 1.0 | 2.3 | 3.0 | 1.2 |
| 27 | 54.3 | 31.103, 78.079 | Deval (0.5 km); Uttarkashi | VIL | 1767 | 6.4 | 5.0 | 2.8 | 1.6 | 0.6 | 2.7 | 3.8 | 0.8 |
| 28 | 54.1 | 30.588, 77.992 | Uhonka (0.2 km), pass Bharat Khai pass (4.9 km); Dehradun | VIL | 1445 | 9.4 | 5.0 | 3.3 | 2.5 | 0.2 | 2.2 | 3.0 | 0.2 |
| 29 | 53.9 | 30.376, 79.513 | Durmi (0.5 km), pass Baigna Khal (5.2 km); Chamoli | VIL | 1850 | 9.6 | 5.0 | 3.3 | 1.6 | 0.8 | 2.3 | 3.3 | 0.2 |
| 30 | 53.5 | 30.580, 78.821 | Bheta Kharak (0.6 km), peak Paula Hill (4.4 km); Tehri Garhwal | VIL | 2426 | 3.9 | 5.0 | 2.5 | 2.3 | 1.3 | 1.9 | 3.0 | 0.8 |
| 31 | 61.0 | 31.305, 78.720 | Nithal Thaur (5.3 km), pass Yamrang La (6.0 km); Himachal Pradesh | TRK | 5074 | 6.6 | 5.0 | 3.2 | 0.6 | 4.5 | 1.2 | 4.2 | 1.3 |
| 32 | 59.7 | 31.337, 79.188 | Tinktia Changdum (3.3 km), pass Tsang Chok La (4.0 km); Uttarkashi | TRK | 5061 | 3.4 | 5.0 | 3.1 | 0.4 | 4.4 | 1.0 | 4.0 | 1.5 |
| 33 | 58.2 | 30.284, 79.590 | Pari (0.7 km), pass Khajralaai Kharak (5.1 km); Chamoli | TRK | 2344 | 2.5 | 5.0 | 3.2 | 2.7 | 1.3 | 1.6 | 4.2 | 0.1 |
| 34 | 57.8 | 29.392, 80.755 | Jasulikhali (12.1 km); (outside India polygons: Nepal / Tibet) | TRK | 1714 | 13.1 | 5.0 | 3.8 | 2.4 | 0.5 | 1.7 | 4.2 | 0.3 |
| 35 | 57.7 | 30.183, 80.575 | Nagling (0.4 km); Pithoragarh | TRK | 3088 | 1.1 | 5.0 | 3.1 | 1.1 | 2.1 | 2.0 | 4.2 | 1.1 |
| 36 | 50.8 | 30.597, 77.969 | Gion (0.6 km), pass Singhori Pass (2.6 km); Dehradun | TRK | 1853 | 7.7 | 5.0 | 3.0 | 1.8 | 0.7 | 1.1 | 3.8 | 0.2 |
| 37 | 44.5 | 30.520, 80.580 | Khumling (20.9 km), pass Limpiyadhura Pass (5.8 km); (outside India polygons: Nepal / Tibet) | TRK | 5090 | 0.0 | 5.0 | 0.0 | 0.1 | 4.7 | 0.1 | 3.8 | 2.1 |

(31-37 are tracks; they are not on the picture.) The top of both lists is the high Chamoli / Uttarkashi / Pithoragarh border country at 3,300-5,100 m.

### 3.4 Districts and valleys

![districts](TOUGH_ROADS_pictures/map_districts.png)

Colour = share of road km (NH to VIL) with T of 40 or more (white 0 %, violet 60 % and more); numbers are the `#` of the table. Ranked by the 90th percentile of T:

| # | District | Road km (real) | Mean T | P90 T | km with T 40+ | % of km | km with T 50+ | Best stretch | Hairpins per km | Altitude P90 m | Centre of the hard part |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 5 | Chamoli | 785 | 38.0 | 52.8 | 403 | 51 | 126 | 62.0 | 0.48 | 3,416 | 30.42 N 79.57 E |
| 1 | Himachal Pradesh | 258 | 38.5 | 51.4 | 146 | 57 | 33 | 61.0 | 0.31 | 3,619 | 31.18 N 78.00 E |
| 4 | Uttarkashi | 694 | 35.9 | 50.6 | 324 | 47 | 74 | 59.7 | 0.37 | 2,760 | 30.93 N 78.40 E |
| 8 | Rudraprayag | 435 | 37.8 | 49.5 | 263 | 60 | 27 | 57.0 | 0.42 | 1,971 | 30.40 N 79.02 E |
| 9 | Tehri Garhwal | 1,224 | 37.9 | 49.2 | 615 | 50 | 108 | 55.7 | 0.43 | 1,816 | 30.38 N 78.46 E |
| 6 | Pithoragarh | 931 | 33.4 | 47.7 | 289 | 31 | 55 | 59.6 | 0.43 | 2,184 | 29.93 N 80.28 E |
| 0 | (outside India polygons: Nepal / Tibet) | 2,296 | 32.7 | 47.5 | 626 | 27 | 113 | 61.5 | 0.30 | 1,905 | 29.74 N 80.48 E |
| 15 | Dehradun | 896 | 31.4 | 46.9 | 247 | 28 | 39 | 58.5 | 0.27 | 1,922 | 30.67 N 77.95 E |
| 13 | Pauri Garhwal | 2,214 | 36.1 | 46.3 | 803 | 36 | 29 | 56.8 | 0.50 | 1,758 | 30.00 N 78.76 E |
| 10 | Almora | 1,510 | 34.4 | 45.8 | 452 | 30 | 14 | 52.2 | 0.51 | 1,753 | 29.64 N 79.48 E |
| 11 | Champawat | 604 | 33.5 | 45.2 | 162 | 27 | 2 | 51.7 | 0.47 | 1,806 | 29.33 N 80.04 E |
| 7 | Bageshwar | 535 | 31.4 | 43.7 | 148 | 28 | 0 | 53.2 | 0.50 | 1,798 | 29.94 N 79.90 E |
| 16 | Nainital | 1,270 | 29.9 | 42.7 | 218 | 17 | 2 | 55.3 | 0.25 | 1,903 | 29.38 N 79.56 E |
| 14 | Haridwar | 1,287 | 23.2 | 30.9 | 0 | 0 | 0 | 35.8 | 0.03 | 302 | 29.85 N 77.97 E |
| 2 | Uttar Pradesh | 11,327 | 23.6 | 30.5 | 0 | 0 | 0 | 38.9 | 0.02 | 250 | 29.02 N 78.56 E |
| 12 | Udham Singh Nagar | 1,382 | 22.7 | 30.2 | 0 | 0 | 0 | 39.1 | 0.02 | 250 | 29.04 N 79.43 E |

Gaps to know: the Uttarakhand polygon is cut into 13 districts; "outside India polygons" is western Nepal and Tibet (one group, it holds the Darma / Tinkar side and the high Tibetan tracks); `Himachal Pradesh` is only the strip inside the square (Baspa valley, Rupin, Pabbar). Haridwar, Uttar Pradesh and Udham Singh Nagar are plains and never reach T3.

Valleys = nearest named river within about 1.5 km (Kali, Mahakali and Sharda merged; at least 60 km of road). Unnamed rivers are not listed, which is why the Dhauli, Johar and Darma tracks of the list above are missing here:

| Valley | Road km (real) | Mean T | P90 T | km with T 40+ | % of km | Best stretch | Altitude P90 m | Centre of the hard part |
|---|---|---|---|---|---|---|---|---|
| Bhilangna | 82 | 39.5 | 52.8 | 35 | 43 | 53.5 | 1,951 | 30.51 N 78.74 E |
| Pindar | 121 | 34.1 | 51.2 | 60 | 50 | 51.6 | 1,593 | 30.15 N 79.38 E |
| Tons | 241 | 29.5 | 49.9 | 51 | 21 | 52.8 | 1,532 | 30.95 N 78.03 E |
| Mandakini | 122 | 31.9 | 49.5 | 55 | 45 | 52.8 | 1,709 | 30.46 N 79.03 E |
| Pabbar | 124 | 36.9 | 49.0 | 73 | 58 | 59.1 | 2,462 | 31.19 N 77.84 E |
| Yamuna | 208 | 31.4 | 49.0 | 53 | 25 | 55.7 | 1,632 | 30.62 N 78.02 E |
| Goriganga | 62 | 23.4 | 48.5 | 11 | 18 | 59.6 | 1,798 | 30.12 N 80.25 E |
| Parry | 94 | 43.3 | 47.6 | 63 | 67 | 53.7 | 1,344 | 29.96 N 78.51 E |
| Pashchimi Nayar | 109 | 35.2 | 46.8 | 44 | 41 | 50.7 | 1,397 | 30.11 N 78.92 E |
| Gagas | 98 | 35.9 | 46.7 | 34 | 35 | 51.7 | 1,520 | 29.70 N 79.33 E |
| Alaknanda | 286 | 31.9 | 46.2 | 80 | 28 | 57.2 | 1,807 | 30.29 N 79.01 E |
| Purvi Nayar | 145 | 33.9 | 45.7 | 34 | 23 | 47.8 | 1,757 | 29.95 N 78.98 E |
| Sarju | 137 | 31.3 | 45.5 | 44 | 32 | 47.9 | 1,277 | 29.72 N 79.92 E |
| Bhagirathi | 270 | 30.0 | 45.4 | 57 | 21 | 49.3 | 2,480 | 30.39 N 78.49 E |
| Bino | 68 | 37.3 | 45.4 | 38 | 55 | 50.8 | 1,517 | 29.87 N 79.21 E |

### 3.5 Researched roads against the map

Each researched road with a start or end inside the square was laid on the network: its named places were looked up in `kumaon_places.json`, snapped to the nearest NH-VIL road (within 2.3 km real), joined by the shortest route over the junction graph (free road ends within 60 game m count as joined, like the generator's own linking), and the route described. Roads outside the square are listed after the table.

| ID | Road | Research T | Status on the map | Places on the network | Route km real | Map T mean (max) | Altitude max real / map m | What is missing or broken |
|---|---|---|---|---|---|---|---|---|
| UK1 | NH9 Tanakpur - Pithoragarh - Dharchula | 47.5 | partly connected (1 break) | 8 of 9 | 114.1 | 18.8 (32.8) | 1861 | NH9 from Tanakpur to Jauljibi is there; Lohaghat - Pithoragarh has no direct link in the prepared graph (detour). |
| UK2 | Dharchula - Gunji (BRO Kailash road) | 68.5 | connected | 9 of 9 | 145.9 | 34.0 (51.4) | 3234 | All nine places on the network and connected; route is 146 km real against 85 km straight (it follows the gorge). Best match for the real road. |
| UK3 | Gunji - Kalapani - Lipulekh pass | 78.5 | connected | 2 of 2 | 0.0 | 35.9 (35.9) | 3207 | Cut by the map edge: the square ends at 80.89 E, Kalapani is about 80.9 E and Lipulekh 81.03 E, so only the first kilometres beyond Gunji exist. |
| UK4 | Gunji - Kuti - Jolingkong (Adi Kailash) | 71.0 | connected, 1 point(s) off the network | 5 of 6 | 20.4 | 35.0 (38.1) | 3787 | Gunji - Nabi - Kuti are on the map (SH class); Jolingkong / Adi Kailash itself is not a road point. |
| UK5 | Munsiyari - Bilju - Milam (Johar valley) | 70.5 | connected, 8 point(s) off the network | 2 of 10 | 10.6 | 42.0 (59.6) | 2247 | Only Munsiyari - Lilam exists; the rest of the road (Laspa - Bugdiyar - Martoli - Milam, about 40 km) is not in OpenStreetMap, as the road is still under construction. |
| UK6 | Joshimath - Malari - Niti (Dhauli valley) | 66.0 | partly connected (1 break) | 3 of 5 | 0.4 | 26.5 (26.5) | 1855 | Cut: the Joshimath piece (98 roads) is not joined to the rest, gap 16 km real near 30.540 N 79.527 E; Tapovan and the road up to Niti are not reachable from the south. |
| UK7 | NH7 Rishikesh - Joshimath (Char Dham) | 39.5 | partly connected (2 breaks) | 4 of 5 | 0.0 | 22.5 (22.8) | 654 | Cut twice: Rishikesh end (gap 1.8 km at 30.174 N 78.295 E) and the Joshimath gap above. |
| UK8 | NH7 Joshimath - Badrinath - Mana | 56.5 | connected | 7 of 7 | 51.9 | 28.0 (30.5) | 3324 | Joshimath - Badrinath - Mana is connected inside its own piece, but that piece is cut from the south (the 16 km gap). |
| UK9 | NH34 Uttarkashi - Gangotri (+ Nelong spur) | 55.0 | connected | 12 of 12 | 83.7 | 22.0 (40.3) | 3012 | Connected, 12 of 12 places, Uttarkashi - Gangotri; the Nelong spur is NH134A. |
| UK10 | Rudraprayag - Gaurikund (Kedarnath road) | 47.0 | connected | 13 of 13 | 78.2 | 19.6 (49.5) | 1971 | Connected with free-end links (13 of 13 places). |
| UK11 | Pithoragarh - Berinag - Thal - Munsiyari | 51.0 | connected | 6 of 6 | 124.8 | 25.8 (48.5) | 2391 | Connected; the route is longer than the straight line because it follows the Ramganga and Gori valleys. |
| UK12 | NH109 Kathgodam - Nainital / Almora (baseline) | 31.5 | partly connected (3 breaks) (route is a long detour: T unreliable) | 10 of 10 | 209.6 | 28.8 (47.6) | 2343 | The NH109 pieces near Bhowali and Nainital are not joined: the shortest route Bhowali - Nainital in the prepared graph runs about 185 km real around (NH109 end at (835, 3351) game m stops 43 game m = about 0.82 km real short of the next road; the gap list is from uk68, re-measure on uk71 with the `run_accuracy.py` gates). |
| UK13 | Chakrata - Tuni - Hanol, Mori - Sankri | 53.0 | partly connected (2 breaks) (route is a long detour: T unreliable) | 10 of 12 | 223.3 | 31.9 (50.6) | 2098 | Chakrata - Tuni - Hanol - Mori are there; Taluka and Sankri sit in small separate pieces (gaps 8.3 and 1.7 km). |
| UK14 | Bageshwar - Kapkot - Khatariya (Pindari) | 45.5 | partly connected (1 break) | 3 of 4 | 22.7 | 17.3 (38.6) | 1192 | Bageshwar - Kapkot - Loharkhet there; Kapkot - Song has a 1.7 km gap (Pindari road head). |
| UK15 | NH134 Dharasu - Barkot - Jankichatti (Yamunotri) | 50.5 | connected, 1 point(s) off the network (route is a long detour: T unreliable) | 4 of 5 | 249.1 | 32.8 (48.4) | 2369 | Connected with a long detour; Jankichatti end is off the network. |
| NP5a | Darchula - Tusarpani - Tinkar army track | 73.5 | partly connected (1 break) | 3 of 3 | 29.4 | 42.5 (56.1) | 1919 | Khalanga - Tusarpani - Rangthal are on the map (MDR class, route 29 km real); the army track beyond Rangthal is not a road in the data. |
| NP5b | Dadeldhura - Baitadi - Khalanga (Mahakali Hwy) | 48.5 | on the map but no route found | 6 of 6 | 0.0 | - | - | On the map as separate pieces with gaps of 1-4.5 km (Syaule, Baitadi, Gokuleshwar, Khalanga). |

Outside the Uttarakhand square: all HP and LK roads, NP1-NP4 and NP6, and the world benchmarks (their regions are planned in `Data/Regions/regions.json`: Himachal square 30.45-33.25 N, 75.7-79.0 E, Ladakh square 32.75-35.55 N, 75.9-79.3 E, western Nepal square 27.2-30.0 N, 80.4-83.6 E, each 309 km at the region centre). Shapes that do not fit their planned square: Zoji La (75.5 E) and Gurez are west of the Ladakh square, Umling La, Mig La and Demchok (79.3-79.5 E) east of it (Zoji La to Demchok is about 366 km, more than one 309 km square), Mustang with Jomsom, Lo Manthang and Korala (83.7-84.0 E) lies east of the Nepal square, and the Kishtwar - Paddar road is just north of the Himachal square.

Map index against research: on the 6 roads that are connected without a big detour (UK2, UK4, UK8, UK9, UK10, UK11) the rank correlation between the research T and the mean map T along the route is **0.94**; a straight-line fit through them is T_research = 19 + 1.4 x T_map (indicative only, 6 points). The map reads about 31 points low on these roads.

### 3.6 What the map data says about the game

- **The roads are too straight.** Total turning along the mountain roads (north of 30.3 N): 529/612/535/674/704/772 degrees per real km in the original OSM geometry (NH, SH, MDR, ODR, VIL, TRK) against 80/102/98/105/116/118 in the prepared network; hairpin-like bends (150 degrees in 80 m real) in OSM: 28,660 in the square, 7,388 of them within 150 m of a prepared road of the same class; in the prepared roads only 90 bends of 120 degrees within 150 m real (a looser test). Cause: one vertex every 95 m real and smoothing sigma 3-6 game m in `roadspec.py` (the generator re-adds switchbacks only where the grade is too high).
- **The drop-offs are carved away.** On 5,961 km of mountain road the steepest side slope within 150 m real has a median of 1.7 degrees in the game and 22.5 natural; 1.4 % of the road has more than 35 degrees in the game, 10.1 % naturally. On the roads we want to feel hard (T4+), keep the natural ground beside the road and let the bench be narrow.
- **Highways are cut in pieces.** In the prepared network 142 pieces remain after joining free ends within 60 game m (108 with 5 or more roads); the biggest holds 23,318 of the 25,954 roads and 2,636 roads sit in the others. NH7 is split at Helang - Joshimath (16 km real), the Joshimath - Badrinath piece has 98 roads; Bhowali - Nainital, Lohaghat - Pithoragarh, Kapkot - Song, Sankri, Tinkar and the Johar road have gaps. The generator links some free ends later (its log: 2,711 linked, 91 free highway ends left), so check these in the editor before hero routes rely on them.
- **The map edge cuts the best hero road:** Lipulekh (81.03 E) and Kalapani are outside the square (80.89 E).

## 4. Part 3: recommendations for the game

### Hero routes and tiers

- **Tier ladder for the career** (T of the researched roads; the chains on the map need the fixes listed at the end of this section):
  - T1 under 25: plains highways of the map (Haridwar, Udham Singh Nagar, Uttar Pradesh), the Atal Tunnel route (23.5): tutorial.
  - T2 25-40: NH109 Kathgodam - Nainital / Almora (31.5, the traffic-plan hero road), NH7 Rishikesh - Devprayag (39.5), Shimla - Wangtu (38), Kullu - Manali (27).
  - T3 40-55: NH9 Tanakpur - Pithoragarh - Dharchula (47.5), Kedarnath road (47), Yamunotri (50.5), Pithoragarh - Munsiyari (51), NH5 Kinnaur (52), Chakrata - Mori (53).
  - T4 55-70: Gangotri (55), Joshimath - Badrinath - Mana (56.5), Joshimath - Niti (66), Dharchula - Gunji (68.5), Spiti link Khab - Tabo (56.5), Karnali Highway (66.5), old Rohtang road (61).
  - T5 70+: Gunji - Jolingkong (71), Munsiyari - Milam (70.5), Gunji - Lipulekh (78.5), Sach Pass (83.5), Spiti Kunzum (73.5), Baralacha - Sarchu (73), Zoji La (73.5), Shinku La (73.5): endgame, needs low range, chains, high-altitude kit and a rescue budget.
- **Hero routes on the map today (Uttarakhand):**
  1. *Kailash road* Tanakpur - Pithoragarh - Dharchula - Tawaghat - Gunji - Kuti: one chain that climbs from T3 (47.5) to T4 (68.5) to T5 (71); the data holds it except the last kilometres to Lipulekh, and NH9 has a break at Lohaghat - Pithoragarh in the prepared graph. Best candidate for the trailer and for the career spine.
  2. *Badrinath road* Rishikesh - Joshimath - Badrinath - Mana (T 39.5 - 56.5): gates, winter avalanche, slide zones; needs the Helang - Joshimath gap closed.
  3. *Gangotri - Nelong* (T 55, spur about 60): flood-cut road with a Bailey-bridge story; connected today.
  4. *Niti road* Joshimath - Malari - Niti (T 66): bridge-loss events; broken in the data.
  5. *Johar valley* Munsiyari - Milam (T 70.5): the "road that is not finished yet" mission; only half exists in the data.
  6. *Kedarnath road* (T 47) as the event road: slide closures, pilgrims on foot, walk-the-last-km.
- **Hero routes for later regions:** Himachal: *Spiti loop* Kinnaur NH5 (52) - Nako - Kaza - Losar - Kunzum - Batal (73.5), *Sach Pass* (83.5) as the endgame, *Manali - Keylong - Sarchu* with the choice Atal Tunnel (23.5) or Rohtang (61), *Pangi lifeline* Tandi - Killar (68). Ladakh: *Zoji La* with convoy windows (73.5), *Manali - Leh* (73 / 64), *Padum - Shinku La* (73.5). Nepal: *Karnali Highway* (66.5), *Mustang to Korala* (69).

### Which region after Uttarakhand

1. **Himachal first.** It holds the hardest road found (Sach Pass 83.5) and 4 of the 11 roads at 70+, real freight (apple, LPG and tanker trucks on NH5 / NH505 diverted between them in Sept 2023), a ready-made choice between tunnel and pass (Atal Tunnel against Rohtang), and it touches our map: the south-west edge of Kinnaur (Baspa valley up to Chitkul, Pabbar, Rupin) is already inside the Uttarakhand square, which ends at 31.35 N. The Himachal square (30.45-33.25 N, 75.7-79.0 E) fits Shimla to Sach Pass; Kishtwar - Paddar is just outside. Data: the `northern-zone` PBF is already on D:, height tiles N30-N33 E075-E079 would need your yes for a download (D: only).
2. **Ladakh second:** Zoji La, Manali - Leh and the 5,000 m passes bring altitude, convoys and fuel logistics. One 309 km square cannot hold it (Zoji La to Demchok about 366 km); take a western square centred near 33.9 N 77.0 E (Zoji La, Leh, Khardung La, Sarchu, Padum) and leave Pangong - Umling La - Mig La to an eastern one. Same PBF as Himachal.
3. **Western Nepal last:** the hardest roads there are army tracks that barely exist (Humla 78.5, Tinkar 73.5), trucks are few, and OSM coverage is thin; but the Karnali Highway (deaths) and the Mustang road (container trucks to Korala) are strong missions. Mustang lies east of the planned square.

### Hazards the driving model needs on these roads

- **Single-lane meeting and reversing:** uphill vehicle has priority, the downhill one backs to the last lay-by or outcrop (Killar link: reverse "a couple of hundred metres"; Karnali Highway: drivers reverse at bends; Yungas); passing-place spacing as data on the road.
- **Hairpin swing:** trucks sweep both lanes and the verge on hairpins; three-point turns, trailer off-tracking, "wait for the truck before the bend" (G318).
- **Brake fade and engine braking on long descents:** brake temperature and gear choice are the mastery loop (Kathgodam, Gangotri, Rohtang, Friendship Highway 3,600 m descent); smoking brakes, runaway truck, no escape ramps.
- **Thin air:** engine power loss and turbo lag with altitude (3,000 m mild, 4,000 m+ strong, 5,000 m+ severe), slower climbs, driver fatigue; cold start and diesel gelling at minus 20 C and below.
- **Landslide debris, washouts, bridge loss:** road blocked for hours to weeks, a way round or a Bailey bridge after N days (Chishoti 12 days), BRO clearing, walking pilgrims; per-event closure with an explained penalty, never an invisible wall.
- **Gates, windows, bans:** alternating one-way windows (Joshimath, Zoji La, Sinthan), night ban (Nigulsari 20:00-05:00), convoy departure times, permits and check posts (Inner Line, Nelong, Satrundi); all driven by a calendar and a clock the HUD shows.
- **Water crossings:** fords and nullahs whose depth grows during the day with snow melt (best before noon), unbridged streams on Sach Pass, Baralacha, the Dolpo road; river-bed driving (Batal - Chhatru, Kali Gandaki).
- **Snow, ice, avalanche:** season calendar per pass (open / alternate days / closed), chains mandatory, snow walls that narrow the road to one lane, avalanche warnings, whiteout, ice sheets above 4,500 m.
- **Surface:** potholed asphalt, gravel, quicksand, rock and mud with traction, damage and tyre-puncture models; slush on the high passes.
- **Remoteness:** fuel range planning (345-365 km without a pump on Manali - Leh, 230 km Kargil - Padum), no mobile network, recovery by BRO or army only and very expensive.

### Hazards the traffic system needs

- Single-lane etiquette for AI: uphill priority, lay-by squeeze, buses and shared jeeps pushing through, overloaded trucks slow on climbs; the traffic plan's meeting tests apply as written (`Docs/TRAFFIC_SYSTEM.md`).
- **Army convoys** as a priority traffic class on border roads (Zoji La, Lipulekh, Manali - Leh) with their own windows; **gate queues** and one-way windows on Joshimath - Badrinath, Zoji La, Sinthan Top, Nigulsari.
- **Closures with consequences for AI:** debris blocks both directions, AI turns back or queues, pilgrims and walkers appear on the road (Munkatiya), trucks stranded at a washout, fuel tankers flown over.
- Seasonal density: pilgrim traffic dominates Char Dham roads May-Oct (Kedarnath, Badrinath, Gangotri, Yamunotri), apple trucks on NH5 in season, container trucks on the Mustang road, very few vehicles above 4,500 m.

### Data and map fixes before the hard missions

- Put the natural ground and real hairpins back on the T4 / T5 stretches (3.6): add the hairpin geometry from OSM to the prepared roads (the density field of `tough_osm_curve.py` shows where), narrow the carve bench beside them.
- Close the NH7 gap at Helang - Joshimath (30.540 N 79.527 E), check Bhowali - Nainital, Lohaghat - Pithoragarh, Kapkot - Song, Sankri and the Niti road in the editor; list in `scratch/tough/cache/compare.json`.
- Move or extend the Uttarakhand square east (80.89 E) or add a small "Kailash" region so Kalapani and Lipulekh exist.
- Use this index (`scratch/tough/cache/windows.npz`, `sampleT.npy`) as the difficulty layer for the job generator: pay and deadline margin by T, tier unlocks by licence.

## 5. What is weak in this research

- **Geometry numbers are missing.** For 55 of 58 roads no steepest grade was found; width in metres, hairpin counts and drop heights are almost never published for these roads, so G, W and E are mostly judgement from descriptions, accident reports and road class (the details file tags them [est] / [mem]).
- **Many 2025-2026 facts come through search summaries or travel blogs** (Discover with Dheeraj, Travel Coffee, ChalBanjare); official pages (PIB, BRO, NHIDCL, Greater Kashmir, Statesman) often returned 403 / 404. The fetch tool summarises pages with a small model, so figures are as reported by that summary. The details file marks "snippet" and "search summary" items. Confidence counts: low-medium 24, low 16, medium 13, medium-low 5.
- **Conflicting numbers are kept, not resolved** (Zojila closure length 2024, DS-DBO 255 vs 322 km, Tanglang La 5,328 vs 5,359 m, Razdan 3,556 vs 3,300 m, Shimla - Peo 225 vs 246 km).
- **What trucks reach in 2026 is unclear** for Lipulekh (last km), Jolingkong, Milam and the Humla and Tinkar tracks.
- **The scheme does not weigh traffic:** NP1 carries the freight, NP2 the deaths, NP3 and NP5a almost no trucks. Read T as the road, not the load.
- **Map side:** class-based width, no hazard layer, 140 towns, design-limited grade; stretches are 10 km windows, so a 2 km killer bend is averaged out; district and valley tables cover NH-VIL roads only; free-end linking in `tough_compare.py` is an approximation of the generator's own.
- **Search budget:** the four agents used about 110 WebSearch calls (limit 200 shared per turn, memory `feedback-research-before-building`); not covered: Reddit, Fab and similar pages that cannot be fetched, Chinese and Nepali-language local news beyond what search summaries showed.

## 6. Sources

Every road block in [TOUGH_ROADS_DETAILS.md](TOUGH_ROADS_DETAILS.md) lists its sources with publisher, title, date (as shown on the page) and URL; the deduplicated list of all of them follows (publisher, title, date, URL; road ids that cite it). "search summary" means the page itself was not opened. Map data: OpenStreetMap contributors (Geofabrik extracts), SRTM 1 arc-second (AWS Open Data), all from `Data/Raw` on D:.

- The Tribune, "Kinnaur landslide kills 10 bus passengers among 50 trapped" (14 dead per body text), 2021-08-12, https://www.tribuneindia.com/news/himachal/kinnaur-landslide-kills-10-bus-passengers-among-50-trapped-296437  _(HP1, HP9)_
- The Tribune, "Landslide sweeps away 400m stretch, Kinnaur cut off", 2023-09-09, https://www.tribuneindia.com/news/himachal/landslide-sweeps-away-400m-stretch-kinnaur-cut-off-542570  _(HP1)_
- The Tribune, "Road connectivity to Kinnaur via NH-5 restored after 10 days", 2023-09-17, https://www.tribuneindia.com/news/himachal/road-connectivity-to-kinnaur-via-nh-5-restored-after-10-days-545298  _(HP1)_
- The Tribune, "National Highway 5 to remain shut from 8 pm to 5 am in Kinnaur district", updated 2025-08-31, https://www.tribuneindia.com/news/himachal/national-highway-5-to-remain-shut-from-8-pm-to-5-am-in-kinnaur-district  _(HP1)_
- Discover with Dheeraj (blog), "NH-5 Road Status 2026: Shimla to Spiti via Kinnaur", updated 2026-10-20, https://discoverwithdheeraj.com/nh-5-road-status-kinnaur-shimla-spiti-driving-guide/  _(HP1, HP8, HP9)_
- Wikipedia, "Spiti Valley", n.d., https://en.wikipedia.org/wiki/Spiti_Valley  _(HP1, HP8)_
- WebSearch summary of travel sites on Tranda Dhank (cliff-cut road "built in the 1850s", "India's Most Dangerous Road"), 2026, results from kinnaur.co.in / justwravel.com (pages not fetched)  _(HP1)_
- The Tribune, "Tibet Road opens to traffic after six days", 2023-11-02, https://www.tribuneindia.com/news/himachal/tibet-road-opens-to-traffic-after-six-days-558935  _(HP1)_
- The Tribune, "Keep Gramphu-Kaza NH open, BRO told", 2023-09-11, https://www.tribuneindia.com/news/himachal/keep-gramphu-kaza-nh-open-bro-told-543231  _(HP1, HP2, HP8)_
- Discover with Dheeraj (blog), "Delhi - Kinnaur - Spiti Valley road status and conditions", header updated 2026-10-20 (internal dates inconsistent: July / August 2026), https://discoverwithdheeraj.com/delhi-kinnaur-spiti-valley-road-status-conditions/  _(HP1, HP2, HP8)_
- Wikipedia, "National Highway 505 (India)", n.d., https://en.wikipedia.org/wiki/National_Highway_505_(India)  _(HP1, HP2, HP8)_
- Travel Coffee (blog), "Kinnaur road status", status as of 2026-09-28, page dated 2026-10-09, https://travelcoffee.in/blog/kinnaur-road-status  _(HP1, HP7)_
- The Tribune, "25 national highways damaged in Himachal this monsoon season", 2025-08-21, https://www.tribuneindia.com/news/himachal/25-national-highways-damaged-in-himachal-this-monsoon-season  _(HP1, HP10)_
- WebSearch summary of The Statesman, "Kinnaur landslide: Experts visit accident site to suggest remedial measures", 2021-08 (page returned 403) and Outlook India / Deccan Herald 2021 reports (28 killed, 13 injured)  _(HP1)_
- The Tribune, "3rd landslide on NH-5 at Kinnaur in a month, debris cleared, traffic restored", 2023-10-07/08, https://www.tribuneindia.com/news/himachal/3rd-landslide-on-nh-5-at-kinnaur-in-a-month-debris-cleared-traffic-restored-551399  _(HP1)_
- kinnaur.co.in (commercial travel guide), "Travel guide", n.d., https://www.kinnaur.co.in/pages/travel-guide.html (Shimla to Narkanda 65 km, Rampur 130 km, Wangtu 205 km, Reckong Peo 246 km; "HRTC buses do not run on days when the road is blocked"; apple trucks move day and night in the season)  _(HP1, HP9)_
- CycleBlaze (Racpat RTW journal), "To Pooh - 2811m: rough roads make for tough going", 2016-05-21, https://cycleblaze.com/journals/racpatrtw/to-pooh-2811m-rough-roads-make-for-tough-going  _(HP1)_
- Wikipedia, "Chandratal", n.d., https://en.wikipedia.org/wiki/Chandratal  _(HP2)_
- Wikipedia, "Kunzum Pass" and "Spiti Valley", n.d., https://en.wikipedia.org/wiki/Kunzum_Pass , https://en.wikipedia.org/wiki/Spiti_Valley  _(HP2)_
- The Tribune, "Himachal: Kaza-Gramphu stretch in Lahaul and Spiti blocked due to landslide", 2023-06-16, https://www.tribuneindia.com/news/himachal/himachal-kaza-gramphu-stretch-in-lahaul-and-spiti-blocked-due-to-landslide-517627  _(HP2)_
- The Tribune, "Key routes restored in Lahaul-Spiti after four-day snow blockade", 2025-10-11, https://www.tribuneindia.com/news/himachal/key-routes-restored-in-lahaul-spiti-after-four-day-snow-blockade/amp  _(HP12, HP2, HP4)_
- travelcoffee.in (blog), "Spiti bike trip road closure guide", 2026, https://travelcoffee.in/blog/spiti-bike-trip-road-closure-guide (seen via search summary only) and StayVista blog "Spiti in May", 2026  _(HP2)_
- WebSearch summary of a MoRTH / infralens tender "Improvement ... NH 505 Sumdo-Kaza-Gramphoo, Class 5 to Intermediate Lane", 2026 (page not fetched)  _(HP2)_
- The Tribune, "Losar-Kunzum, Darcha-Shinkula, Manali-Leh road stretches blocked", n.d., https://www.tribuneindia.com/news/himachal/losar-kunzum-darcha-shinkula-manali-leh-road-stretches-blocked (search snippet only)  _(HP2)_
- The Tribune, "Kunzum Pass thrown open to light vehicles", n.d. ("May 6"), https://m.tribuneindia.com/news/archive/himachal/kunzum-pass-thrown-open-to-light-vehicles-585277 (search snippet only)  _(HP2)_
- Wikipedia, "Rohtang Pass", n.d., https://en.wikipedia.org/wiki/Rohtang_Pass  _(HP3)_
- Wikipedia, "Atal Tunnel", n.d., https://en.wikipedia.org/wiki/Atal_Tunnel  _(HP3)_
- WebSearch summary of travel blogs (outlookindia traveller, travelcoffee.in, ghumakkar), 2019-2026, pages not fetched  _(HP3)_
- The Tribune, "11 killed as SUV rolls down gorge on Manali-Leh highway", 2018-08-23, https://www.tribuneindia.com/news/archive/himachal/11-killed-as-suv-rolls-down-gorge-on-manali-leh-highway-641552  _(HP3)_
- The Tribune, "Movement of vehicles restricted towards Rohtang Pass till Jan 15", 2024-11, https://www.tribuneindia.com/news/himachal/movement-of-vehicles-restricted-towards-rohtang-pass-till-jan-15/amp (search snippet)  _(HP3)_
- The Tribune "Atal Tunnel snowed in, massive snarls on Manali NH" (575147), "150 vehicles evacuated safely to Manali from Atal Tunnel" (488993), "Pining for Rohtang? Get a pass" (624633), search snippets only  _(HP3)_
- NGT reports via SCC Online and Deccan Herald (1,000 vehicles per day cap), search snippets only  _(HP3)_
- discoverkullumanali.in "Manali Rohtang road status" (tag page, 2026), https://discoverkullumanali.in/tag/manali-rohtang-road-status/ , search snippet only  _(HP3)_
- Wikipedia, "Leh-Manali Highway", n.d., https://en.wikipedia.org/wiki/Leh%E2%80%93Manali_Highway  _(HP4, LK2)_
- Voice of Ladakh, "Timely Reopening of Manali-Sarchu Road by BRO Enhances Ladakh Connectivity", 2025-05-12, https://voiceofladakh.in/2025/05/timely-reopening-of-manali-sarchu-road-by-bro-enhances-ladakh-connectivity/  _(HP4)_
- Discover with Dheeraj (blog), "Baralacha La Pass 2026: Opening Date, Road Conditions", updated 2026-10-16, https://discoverwithdheeraj.com/baralacha-la-pass-2026-opening-date-road-conditions/  _(HP4)_
- The Tribune, "Driving risky on potholed Manali-Leh highway" and "Baralacha-Sarchu road needs repairs", n.d., https://www.tribuneindia.com/news/himachal/driving-risky-on-potholed-manali-leh-highway-274941 (search snippets only)  _(HP4)_
- Wikipedia, "Saach Pass", n.d., https://en.wikipedia.org/wiki/Saach_Pass  _(HP5)_
- Discover with Dheeraj (blog), "Sach Pass Travel Guide", updated 2026-08-15, https://discoverwithdheeraj.com/sach-pass-travel-guide-himachal-itinerary/  _(HP5)_
- The Tribune, "Bad weather, fresh avalanche disrupt Sach Pass road restoration in Himachal's Chamba", 2026-05-01, https://www.tribuneindia.com/news/himachal/bad-weather-fresh-avalanche-disrupt-sach-pass-road-restoration-in-himachals-chamba/  _(HP5)_
- Dynamite News, "Himachal Pradesh: 8 killed as car plunges into deep gorge in Chamba", 2026-05-31, https://www.dynamitenews.com/national/himachal-pradesh-8-killed-as-car-plunges-into-deep-gorge-in-chamba-rescue-underway  _(HP5)_
- The Tribune, "1 dead after vehicle falls into deep gorge" (393124) and "One killed, 6 hurt as boulders fall on HRTC bus near Sach Pass" (407163), n.d., search snippets only  _(HP5)_
- The Tribune, "Take over maintenance of several critical roads, Sukhu urges BRO", 2025-04-13, https://www.tribuneindia.com/news/himachal/take-over-maintenance-of-several-critical-roads-sukhu-urges-bro/  _(HP5)_
- WebSearch summary (discoverwithdheeraj "Sach Pass closing 2026", 2026) on the 26 May 2026 reopening and the Satrundi check post, page not fetched  _(HP5)_
- The Tribune, "Chamba, Bharmour remain cut off, 3k pilgrims, tourists rescued", updated 2025-08-29, https://www.tribuneindia.com/news/himachal/chamba-bharmour-remain-cut-off-3k-pilgrims-tourists-rescued  _(HP11, HP5)_
- The Tribune, "Lifeline restored: HRTC resumes direct Chamba-Killar bus service", 2026-07-02, https://www.tribuneindia.com/news/himachal/lifeline-restored-hrtc-resumes-direct-chamba-killar-bus-service/  _(HP5)_
- Shri Machail Mata Yatra official site, "About / Road map", 2026, https://shrimachailmatayatra.com/about  _(HP6)_
- WebSearch summary (yatra site route map, ThePrint "Machail Mata Yatra to begin on July 28, daily pilgrim cap set at 8,000", Kashmir Life), June-July 2026, pages not fetched  _(HP6)_
- Wion News, "BRO restores vital Gulabgarh-Machail road link with new Bailey bridge at Chishoti", 2026-06-25, https://www.wionews.com/india-news/bro-restores-vital-gulabgarh-machail-road-link-with-new-bailey-bridge-at-chishoti-1782408157094/amp  _(HP6)_
- The Week, "Kishtwar cloudburst: death toll crosses 50", 2025-08-14, https://www.theweek.in/news/india/2025/08/14/kishtwar-cloudburst-death-toll-crosses-50-as-rescue-teams-try-to-reach-remote-areas.amp.html  _(HP6)_
- Kashmir Life, "Jammu-Srinagar Highway Open; Sinthan, Mughal Roads Closed", 2026-01, https://kashmirlife.net/jammu-srinagar-highway-open-sinthan-mughal-roads-closed-419335/ and Greater Kashmir "Traffic restored on Daksum-Sinthan ... for limited hours", 2026-01-09 (search snippets only)  _(HP6)_
- Construction World, "BRO restores Gulabgarh-Machail link with 140-foot Bailey bridge", 2026-07-03, https://www.constructionworld.in/amp/transport-infrastructure/highways-and-roads-infrastructure/bro-restores-gulabgarh-machail-link-with-140-foot-bailey-bridge/93863  _(HP6)_
- Wikipedia, "Paddar", n.d., https://en.wikipedia.org/wiki/Paddar (road: "Keylong-Tandi-Killar-Gulabgarh-Kishtwar"; about ten hours Jammu to Gulabgarh)  _(HP6)_
- The Tribune, "15 days on, BRO restores road link to Chositi village in Kishtwar", updated 2025-09-10, https://www.tribuneindia.com/news/j-k/15-days-on-bro-restores-road-link-to-chositi-village-in-kishtwar  _(HP6)_
- The Tribune, "DC reviews maintenance work on Kishtwar-Paddar road", 2025-05-22, https://www.tribuneindia.com/news/j-k/dc-reviews-maintenance-work-on-kishtwar-paddar-road  _(HP6)_
- Kashmir Life, "Seven feared dead in Padder road accident", 2016-12-29, https://kashmirlife.net/seven-feared-dead-padder-road-accident-127865/  _(HP6)_
- WebSearch summaries of Greater Kashmir "4 dead in Kishtwar accident, 2 missing" (Jan 2025) and "Steel bridge in Kishtwar damaged, traffic suspended on Paddar road" (Jan 2026), pages not fetched  _(HP6)_
- Autocar India, "Cliff Hanger" (Renault Captur drive from Killar toward Kishtwar), 2018-07-24, https://www.autocarindia.com/auto-features/cliff-hanger-409142  _(HP6)_
- The Tribune, "Landslide blocks Udaipur-Killar road", 2023-07-10/11, https://www.tribuneindia.com/news/himachal/landslide-blocks-udaipur-killar-road-524650 (the main Udaipur - Killar - Sach Pass road and the Killar - Gulabgarh road were both blocked by landslides and rising nullahs; the road was sinking near Shelly Bridge at Killar; HRTC suspended Pangi buses)  _(HP12, HP6)_
- WebSearch summary of Asianet Newsable / Dynamite News "BRO restores Gulabgarh-Machail road link with new bridge at Chishoti", 2026-06-25 (toll "at least 65", axis Kishtwar - Gulabgarh - Kundal - Machail, possible future Umasi La link to Zanskar), pages not fetched  _(HP6)_
- Wikipedia, "Chitkul", n.d., https://en.wikipedia.org/wiki/Chitkul  _(HP7)_
- Indian Infrastructure, "BRO to construct Karcham-Chitkul Road near China border", 2024-07-16, https://indianinfrastructure.com/2024/07/16/bro-to-construct-karcham-chitkul-road-near-china-border/  _(HP7)_
- The Tribune, "Kinnaur landslide stretches beyond Powari, Urni Dhank most susceptible ... road blocked, tourists stuck", 2021-07-25/26, https://www.tribuneindia.com/news/himachal/kinnaur-landslide-stretches-beyond-powari-urni-dhank-most-susceptibleroad-blocked-tourists-stuck-be-288245  _(HP7)_
- The Tribune, "80 tourists stranded in Kinnaur district heave sigh of relief as road opened after 50 hours", 2021-07-27, https://www.tribuneindia.com/news/himachal/80-tourists-stranded-in-kinnaur-district-heave-sigh-of-relief-as-road-opened-after-50-hours-289049/amp (search snippet only)  _(HP7)_
- WebSearch summary of Raacho Trekkers / Indiahikes Kinner Kailash guides (Tangling access), 2026, pages not fetched  _(HP7)_
- Wikipedia, "Sangla Valley", n.d., https://en.wikipedia.org/wiki/Sangla_Valley  _(HP7)_
- The Tribune, "Kinnaur-Kaza road restored to traffic", 2023-11-09, https://www.tribuneindia.com/news/himachal/kinnaur-kaza-road-restored-to-traffic-560828  _(HP8)_
- WebSearch summary of a MoRTH tender on infralens.in (NH 505 Sumdo-Kaza-Gramphoo to Intermediate Lane), 2026, page not fetched  _(HP8)_
- WebSearch summary of Tribune / Deccan Herald "Landslide in Kinnaur leaves hundreds of people stranded" (Malling nullah, Jan 2021) and a driver blog on Malling Nalla, pages not fetched  _(HP8)_
- The Tribune, "Kinnaur, Spiti Valley cut off from Shimla due to landslides", 2023-07-27, https://www.tribuneindia.com/news/himachal/kinnaur-spiti-valley-cut-off-from-shimla-due-to-landslides-529481  _(HP9)_
- Wikipedia, "Hindustan-Tibet Road" (redirects to National Highway 5 (India)), n.d., https://en.wikipedia.org/wiki/Hindustan%E2%80%93Tibet_Road  _(HP9)_
- The Tribune, "Kullu-Manali highway a victim of infra mismanagement", 2025-09-30, https://www.tribuneindia.com/news/himachal/kullu-manali-highway-a-victim-of-infra-mismanagement  _(HP10)_
- The Tribune, "After 21 days, Kullu-Manali road temporarily opened for traffic", 2025-09-17, https://www.tribuneindia.com/news/himachal/after-21-days-kullu-manali-road-temporarily-opened-for-traffic  _(HP10)_
- Business Today, "260 roads closed, 157 deaths ... monsoon brings widespread devastation to Himachal", 2026-08-11, https://businesstoday.in/india/story/260-roads-closed-157-deaths-257-missing-monsoon-brings-widespread-devastation-to-himachal-548536-2026-08-11 (search snippet only)  _(HP10)_
- Wikipedia, "Bharmour", n.d., https://en.wikipedia.org/wiki/Bharmour  _(HP11)_
- The Tribune, "Road infra damaged, Manimahesh pilgrims forced to walk home", updated 2025-08-30, https://www.tribuneindia.com/news/himachal/road-infra-damaged-manimahesh-pilgrims-forced-to-walk-home  _(HP11)_
- Punjab Kesari (ANI), "Manimahesh Yatra tragedy: 10 pilgrims dead, many missing in Himachal", 2025-08-30, https://english.punjabkesari.com/india/2025/08/30/10-pilgrims-dead-several-missing-as-heavy-rains-disrupt-manimahesh-yatra-in-himachal-s-chamba  _(HP11)_
- The Tribune, "Landslide blocks Chamba-Holi road, shooting rocks continue to pose threat", updated 2024-08-29, https://www.tribuneindia.com/news/himachal/landslide-blocks-chamba-holi-road-shooting-rocks-continue-to-pose-threat  _(HP11)_
- The Tribune, "Sansari-Tandi road in Himachal's Pangi valley to be upgraded to double lane", 2023-06-15/16, https://www.tribuneindia.com/news/himachal/sansari-tandi-road-in-himachals-pangi-valley-to-be-upgraded-to-double-lane-517396  _(HP12)_
- The Tribune, "Stranded in silence, Pangi residents plead for airlift as roads lie in ruins", 2025-09-02, https://www.tribuneindia.com/news/himachal/stranded-in-silence-pangi-residents-plead-for-airlift-as-roads-lie-in-ruins  _(HP12)_
- WebSearch summary of Tribune "Sansari-Tandi road to turn into double lane national highway" (515870) and "Flash flood in Madgran nullah strands vehicles on Udaipur-Tindi-Killar road" (633676), pages not fetched  _(HP12)_
- The Tribune, "Banjar-Jalori NH stretch a death trap", 2023-06-08, https://www.tribuneindia.com/news/himachal/banjar-jalori-nh-stretch-a-death-trap-515227  _(HP13)_
- The Tribune, "Narrow Aut-Jalori Pass road a nightmare for tourists", 2021-07-08, https://www.tribuneindia.com/news/himachal/narrow-aut-jalori-pass-road-a-nightmare-for-tourists-279927  _(HP13)_
- WebSearch summary of Tribune "Road to Jalori Pass gets waterlogged" (493168) and travel blogs, pages not fetched  _(HP13)_
- Wikipedia, "Srinagar-Leh Highway", n.d., https://en.wikipedia.org/wiki/Srinagar%E2%80%93Leh_Highway  _(LK1)_
- Kashmir Life, "Zojila Axis Partially Restored After Snowfall", 2026-03-23, https://kashmirlife.net/zojila-axis-partially-restored-after-snowfall-429211/  _(LK1)_
- Discover with Dheeraj (blog), "Srinagar Leh Highway Status 2026", 2026-10-14 (as of 13 Oct 2026), https://discoverwithdheeraj.com/srinagar-leh-highway-status/  _(LK1)_
- The Metro Rail Guy, "Zojila Tunnel - Information & Update", 2024-08-26, https://themetrorailguy.com/zojila-tunnnel-status-update-news-design/  _(LK1)_
- search summary of vajiramandravi.com "Zojila Tunnel" (not opened), 2026-06 [low weight], https://vajiramandravi.com/current-affairs/zojila-tunnel/  _(LK1)_
- DangerousRoads.org, "Conquer the Treacherous Zoji La Pass", n.d., https://www.dangerousroads.org/asia/india/111-zoji-la-pass-india.html  _(LK1)_
- Greater Kashmir via search summary, 2025-12-10, Div Com Kashmir review, https://www.greaterkashmir.com/article/vehicular-movement-at-zojila-pass-during-winters-div-com-kashmir-reviews-preparedness-measures/458681 (page itself returned 404 on fetch; figures from the search snippet)  _(LK1)_
- Onmanorama, "Seven killed, five injured as avalanches hit Srinagar-Leh highway", 2026-03-27, https://www.onmanorama.com/news/india/2026/03/27/jammu-kashmir-srinagar-leh-avalanche-deaths.html  _(LK1)_
- The Statesman via search summary (Project Beacon detachments), https://www.thestatesman.com/india/bro-first-time-opens-snowbound-zojila-pass-traffic-january-1503036601.html  _(LK1)_
- Kashmir Reader via search summary (anti-skid chains, tonnage), https://kashmirreader.com/?p=239745  _(LK1)_
- search summaries (tunnel breakthrough 9 Jun 2026, Z-Morh opened 13 Jan 2025): The Metro Rail Guy, Herald Goa, https://www.heraldgoa.in/?p=5153  _(LK1)_
- The Tribune, "BRO's relentless efforts keeps Zojila pass open in winters despite heavy snowfall", 2023-01-06, https://www.tribuneindia.com/news/j-k/bros-relentless-efforts-keeps-zojila-pass-open-in-winters-despite-heavy-snowfall-official-467695  _(LK1)_
- search summaries: Deccan Herald "Fine tune SOP movement forces" and Daily Excelsior Aug 2020 notice, https://www.deccanherald.com/india/fine-tune-sop-movement-forces-719009.html  _(LK1)_
- PIB / Daily Excelsior (search summary), "Border Road Organization opens Zojila Pass in record time of 32 days", 2025-04-01, https://www.pib.gov.in/PressReleasePage.aspx?PRID=2117332&reg=48&lang=2 (page returned 403 on fetch)  _(LK1)_
- search summary: Tribune India / discoverlehladakh.in / discoverwithdheeraj.com Manali-Leh 2026 status pages (forum claims 13 May reopening, low weight), https://discoverlehladakh.in/manali-leh-highway-status.htm  _(LK2)_
- Discover with Dheeraj (blog), "Manali Leh Highway Status 2026", 2026-10-15/16, https://discoverwithdheeraj.com/manali-leh-highway-status-2026/  _(LK2)_
- Wikipedia, "Taglang La", n.d., https://en.wikipedia.org/wiki/Tanglang_La  _(LK2)_
- Tribune India, "Two killed in truck mishap at Darcha", n.d. (via search summary), https://tribuneindia.com/news/two-killed-in-truck-mishap-at-darcha-317134  _(LK2)_
- Tribune India, "Manali-Leh highway opened for military vehicles, says SP", n.d. (via search summary), https://www.tribuneindia.com/news/himachal/manali-leh-highway-opened-for-military-vehicles-says-sp-491645  _(LK2)_
- Wikipedia, "Khardung La", n.d. (mentions tunnel DPR as of March 2026), https://en.wikipedia.org/wiki/Khardung_La  _(LK11, LK3)_
- Discover with Dheeraj (blog), "Ladakh Road Map 2026", updated 2026-10-16, https://discoverwithdheeraj.com/maps-of-ladakh-nubra-valley-changthang/  _(LK12, LK3, LK4, LK9)_
- Discover with Dheeraj, "Nubra Valley Travel Guide 2026" (search summary only), https://discoverwithdheeraj.com/nubra-valley-ladakh-travel-guide/  _(LK3)_
- Vargis Khan (blog), "Leh to Khardung La Pass", about 2017, https://vargiskhan.com/log/leh-khardung-la-travel-guide/  _(LK3)_
- Kashmir Life, "Heavy Snowfall Blocks Khardung-La Pass, Traffic Suspended", 2025-08-25, https://kashmirlife.net/heavy-snowfall-blocks-khardung-la-pass-traffic-suspended-402446/  _(LK3)_
- ChalBanjare, "Leh Ladakh live road status", 2026-10-23, https://chalbanjare.com/road-status/leh-ladakh-live-road-status-leh-manali-highway-update-today  _(LK12, LK3, LK4, LK7)_
- Wikipedia, "Chang La", n.d., https://en.wikipedia.org/wiki/Chang_La  _(LK4)_
- Tribune India, "Surface transportation comes to a halt in Ladakh courtesy fresh snow", n.d. (search summary), https://www.tribuneindia.com/news/j-k/surface-transportation-comes-to-a-halt-in-ladakh-courtesy-fresh-snow-25706/amp  _(LK4)_
- Vargis Khan (blog), "Pangong Lake to Leh via Changla Pass", n.d. (search summary), https://vargiskhan.com/log/?p=7829  _(LK4)_
- Wikipedia, "Chushul", n.d., https://en.wikipedia.org/wiki/Chushul  _(LK5)_
- Discover with Dheeraj (blog), "Pangong Tso to Tso Moriri Direct Route 2026", updated 2026-10-16, https://discoverwithdheeraj.com/tips-pangong-tso-to-tso-moriri-direct-route/  _(LK5)_
- BorderLens, "India to Build New Single Lane Highway Alongside LAC", 2023-01-24 (search summary), https://www.borderlens.com/2023/01/24/india-to-build-new-single-lane-highway-alongside-lac/  _(LK5)_
- Raksha Anirveda, "BRO Aims to Complete Chushul-Demchok Highway by Year End", 2025 (search summary; 85 % as of Aug 2025), https://raksha-anirveda.com/bro-aims-to-complete-chushul-demchok-highway-by-year-end  _(LK5)_
- Wikipedia, "Umling La", n.d., https://en.wikipedia.org/wiki/Umling_La  _(LK6)_
- Guinness World Records, "Highest altitude road", record page (record date 9 Nov 2021), http://www.guinnessworldrecords.com/world-records/62927-highest-road  _(LK11, LK6)_
- IAS Gyan, "Likaru Mig La Fukche road" (Umling La road 52 km), n.d. (related items to 2026-07-11), https://www.iasgyan.in/daily-current-affairs/likaru-mig-la-fukche-road  _(LK6)_
- Wikipedia, "Mig La", n.d., https://en.wikipedia.org/wiki/Mig_La  _(LK11, LK6)_
- search summary of Guinness / Daily Excelsior / DGBR statements (-40 C, 50 % oxygen), https://www.dailyexcelsior.com/?p=1242313  _(LK6)_
- Wikipedia, "National Highway 301 (India)", n.d., https://en.wikipedia.org/wiki/National_Highway_301_(India)  _(LK7)_
- Vargis Khan (blog), "Kargil to Padum Travel Guide", about 2021-22, https://vargiskhan.com/log/kargil-to-padum-travel-guide/  _(LK7)_
- Discover with Dheeraj (blog), "Padum Kargil long run Zanskar", updated April 2026, https://discoverwithdheeraj.com/padum-kargil-long-run-zanskar-2012/  _(LK7)_
- Wikipedia, "Fotu La", n.d., https://en.wikipedia.org/wiki/Fotu_La  _(LK7)_
- Voice of Ladakh, "Truck driver killed, conductor injured in accident at Fotu La", n.d., https://voiceofladakh.in/?p=2953 (search summary)  _(LK7)_
- Wikipedia, "Pensi La", n.d., https://en.wikipedia.org/wiki/Pensi_La  _(LK7)_
- Wikipedia, "Darbuk-Shyok-DBO Road", n.d., https://en.wikipedia.org/wiki/Darbuk%E2%80%93Shyok%E2%80%93DBO_Road  _(LK8)_
- search summary of press pieces (WION, Deccan Herald, The Statesman "DS-DBO road a testimony of BRO's commitment", gentler-gradient axis, 14,000-18,000 ft), https://www.thestatesman.com/india/dsdbo-road-a-testimony-of-bros-commitment-to-indias-security-1503129229.html (page itself returned 403)  _(LK8)_
- WION, "India lays down new road to Daulat Beg Oldi, secures key point at LAC", 2023-09-28, https://www.wionews.com/india-news/india-lays-down-new-road-to-daulat-beg-oldi-secures-key-point-at-lac-640842/amp  _(LK8)_
- The Tribune, "Strategic Shyok tunnel to boost connectivity to forward military posts", 2025-12-08, https://www.tribuneindia.com/news/j-k/strategic-shyok-tunnel-to-boost-connectivity-to-forward-military-posts  _(LK8)_
- search summary of 2026 guides (Royal Enfield Moto Himalaya, chalbanjare.com "visit hanle in winter", vargiskhan.com Hanle guide), https://chalbanjare.com/blog/leh-ladakh/visit-hanle-in-winter  _(LK9)_
- Vargis Khan (blog), "Leh to Hanle - The Road Less Traveled", about 2021, https://vargiskhan.com/log/?p=31178  _(LK9)_
- Kashmir Reader, "Strategic Hanle-Chumar road opens", 2025-09-24, https://kashmirreader.com/2025/09/24/strategic-hanle-chumar-road-opens/  _(LK9)_
- Wikipedia, "Razdan Pass", n.d., https://en.wikipedia.org/wiki/Razdan_Pass  _(LK10a)_
- Chalbanjare (blog), "Gurez Valley winter travel guide", 2026-02-23, https://chalbanjare.com/blog/jammu-and-kashmir/gurez-valley-winter-travel-guide  _(LK10a)_
- Travel Coffee (blog), "Gurez Valley travel guide", 2026-07-26, https://travelcoffee.in/blog/gurez-valley-travel-guide  _(LK10a)_
- Greater Kashmir, "Razdan Pass in Gurez receives fresh snowfall, traffic suspended", 2025-05-31, https://www.greaterkashmir.com/article/razdan-pass-in-gurez-receives-fresh-snowfall-traffic-suspended/402357  _(LK10a)_
- Kashmir Reader, "Razdan Pass sees fresh snowfall, Gurez-Bandipora road stays open for traffic", 2024-10-23 (search summary), https://kashmirreader.com/2024/10/23/razdan-pass-sees-fresh-snowfall-gurez-bandipora-road-stays-open-for-traffic/  _(LK10a)_
- Wikipedia, "Sinthan Top", n.d. (tunnel in tendering as of May 2026), https://en.wikipedia.org/wiki/Sinthan_Top  _(LK10b)_
- search summary of Greater Kashmir items, "Daksum-Sinthan-Gowran-Margan roads traffic restored for limited hours" (SDM Kokernag order 2026-01-08) and "Kishtwar Sinthan Top road reopens", https://greaterkashmir.com/front-page-2/kishtwar-sinthan-top-road-reopens-for-traffic  _(LK10b)_
- The Tribune, "The world's highest motorable road and its strategic significance", 2023-09-25, https://www.tribuneindia.com/news/chandigarh/the-worlds-highest-motorable-road-and-its-strategic-significance-547661/amp  _(LK11)_
- Autocar India, "Mig La pass at 19,400 ft becomes world's new highest motorable road", 2025-10-09, https://www.autocarindia.com/car-news-amp/mig-la-pass-at-19400-ft-becomes-worlds-highest-motorable-road-437663  _(LK11)_
- NBM&CW, "BRO builds world's highest motorable road at 19,400 ft in Ladakh", 2025-10-10, https://www.nbmcw.com/news/bro-builds-worlds-highest-motorable-road-at-19-400-ft-in-ladakh-surpassing-its-own-record.html  _(LK11)_
- All India Radio News, "BRO breaks its own record, builds world's highest motorable road at 19,400 ft", 2025-10-04, https://www.newsonair.gov.in/bro-breaks-its-own-record-builds-worlds-highest-motorable-road-at-19400-ft-in-ladakh  _(LK11)_
- Travel Coffee (blog), "Nimmu Padum Darcha road, Manali to Zanskar", 2026-09-05 (cites GoI year-end review and BRO status), https://travelcoffee.in/blog/nimmu-padum-darcha-road-manali-to-zanskar  _(LK12)_
- Wikipedia, "Shinku La", n.d. (status May 2026), https://en.wikipedia.org/wiki/Shinku_La  _(LK12)_
- Ratopati English, "Beni-Jomsom-Korla road repairs underway", n.d. (repairs from Ashwin 12, i.e. late Sept / early Oct 2026), https://english.ratopati.com/story/82466/beni-jomsom-korla-road-repairs-underway  _(NP1)_
- The Himalayan Times, "Tatopani-Ghansa section of Kaligandaki Corridor highway upgraded", 21 Dec (year as shown by fetch: 2025), https://thehimalayantimes.com/nepal/tatopani-ghansa-section-of-kaligandaki-corridor-highway-upgraded  _(NP1)_
- Onlinekhabar English, "Beni-Jomsom-Korala road closed for about another week", Mon 5 Oct 2026, https://english.onlinekhabar.com/?p=594287  _(NP1)_
- Ratopati English, "Ben-Jomsom Road Faces Congestion and Risk After Landslides", 11 Oct 2026 (as shown), https://english.ratopati.com/story/83337/construction-of-temporary-road-on-damaged-beni-jomsom-section  _(NP1)_
- Wikipedia, "Muktinath", n.d., https://en.wikipedia.org/wiki/Muktinath  _(NP1)_
- Wikipedia, "Tatopani, Myagdi", n.d., https://en.wikipedia.org/wiki/Tatopani,_Myagdi  _(NP1)_
- Wikipedia, "Jomsom", n.d., https://en.wikipedia.org/wiki/Jomsom  _(NP1)_
- The Annapurna Express, "Jomsom-Korala road completely blocked by landslide, heavy snowfall", 27 Sep 2026 (as shown), https://theannapurnaexpress.com/story/67464/  _(NP1, NP1b)_
- ekantipur, "Beni-Jomsom road blocked by landslides", 2025-08-11 (URL date; headline only), https://ekantipur.com/gandaki-pradesh/2025/08/11/en/beni-jomsom-road-blocked-by-landslides-30-41.html  _(NP1)_
- Wikipedia, "Annapurna Circuit", n.d., https://en.wikipedia.org/wiki/Annapurna_Circuit  _(NP1)_
- The Annapurna Express, "Korala border transit point will be made fully operational: PM Oli", 15 Jul 2025, https://theannapurnaexpress.com/story/55997/  _(NP1b)_
- ekantipur, "Snow removal begins on Kagbeni-Korla road", 2026-01-31 (URL date; 25 km Lomanthang-Korla), https://ekantipur.com/news/2026/01/31/en/snow-removal-begins-on-kagbeni-korla-road-02-26.html  _(NP1b)_
- Wikipedia, "Upper Mustang", n.d., https://en.wikipedia.org/wiki/Upper_Mustang  _(NP1b)_
- Himalayan Hero, "Challenging Road Conditions on the Upper Mustang Trail" (travel blog, n.d.), https://himalayanhero.com/blog/challenging-road-conditions-on-the-upper-mustang-trail/  _(NP1b)_
- Wikipedia, "Kora La", n.d., https://en.wikipedia.org/wiki/Kora_La  _(NP1b)_
- The Himalayan Times, "Kagbeni-Korola road obstructed due to landslide", 16 Jul 2025, https://thehimalayantimes.com/ampArticle/1033445  _(NP1b)_
- ekantipur, "Snow removal begins on Kagbeni-Korla road" (same as S2)  _(NP1b)_
- Wikipedia, "Birendranagar", n.d., https://en.wikipedia.org/wiki/Birendranagar  _(NP2)_
- Wikipedia, "Chandannath", n.d., https://en.wikipedia.org/wiki/Chandannath  _(NP2)_
- Wikipedia, "Jumla Airport", n.d., https://en.wikipedia.org/wiki/Jumla_Airport  _(NP2)_
- Onlinekhabar English, "Karnali Highway death trap for travellers", 2 May 2023, https://english.onlinekhabar.com/karnali-highway-death-trap-travellers.html  _(NP2)_
- ekantipur, "The Karnali highway blocked by landslides was opened after a week", 2025-07-12 (URL date; Galje), https://ekantipur.com/karnali-pradesh/2025/07/12/en/the-karnali-highway-blocked-by-landslides-was-opened-after-a-week-56-52.html  _(NP2)_
- Wikipedia, "Karnali Highway", n.d., https://en.wikipedia.org/wiki/Karnali_Highway  _(NP2, NP3)_
- The Kathmandu Post via Asia News Network, "Travel is never safe during festivals in Nepal's Karnali", 13 Oct 2025, https://asianews.network/travel-is-never-safe-during-festivals-in-nepals-karnali  _(NP2)_
- ekantipur, "Karnali Highway: roads increasingly dilapidated, accidents on the rise" lead text, 2026-07-10, https://ekantipur.com/karnali-pradesh/2026/07/10/en/karnali-highway-roads-increasingly-dilapidated-accidents-on-the-rise-29-00.html (search summary also quotes the 80 percent figure)  _(NP2)_
- ekantipur, "Landslides at 133 places on the Karnali highway in the last two months", 2024-08-14 (headline only), https://ekantipur.com/karnali-pradesh/2024/08/14/en/landslides-at-133-places-on-the-karnali-highway-in-the-last-two-months-passengers-are-always-suffering-33-10.html  _(NP2)_
- ekantipur, "The Karnali highway blocked by landslides is still not open", 2025-07-06 (URL), https://ekantipur.com/karnali-pradesh/2025/07/06/en/the-karnali-highway-blocked-by-landslides-is-still-not-open-19-26.html  _(NP2)_
- ekantipur, "Surkhet-Jumla road blocked due to landslide in Gagane river", 2026-08-21 (headline only), https://ekantipur.com/karnali-pradesh/2026/08/21/en/surkhet-jumla-road-blocked-due-to-landslide-in-gagane-river-32-54.html  _(NP2)_
- ekantipur, "5 billion spent on repairing the Karnali highway, the risk is the same", 2024-09-14 (subheading only), https://ekantipur.com/feature/2024/09/14/en/5-billion-spent-on-repairing-the-karnali-highway-the-risk-is-the-same-16-39.html  _(NP2)_
- ekantipur, "The Karnali highway ... opened one-way after 9 hours", 2025-06-30 (headline), https://ekantipur.com/karnali-pradesh/2025/06/30/en/the-karnali-highway-which-was-blocked-by-landslides-was-opened-one-way-after-9-hours-55-11.html  _(NP2)_
- ekantipur, "There is never a safe journey even during the festival", 2025-10-10, https://ekantipur.com/karnali-pradesh/2025/10/10/en/there-is-never-a-safe-journey-even-during-the-festival-15-26.html (via search summary only)  _(NP2)_
- ekantipur (same as S8), lead paragraph with 917 deaths and 56 percent  _(NP2)_
- The Kathmandu Post, "Hilsa-Simikot road construction set to resume soon", 8 Jul 2018, https://kathmandupost.com/money/2018/07/08/hilsa-simikot-road-construction-set-to-resume-soon  _(NP3)_
- Wikipedia, "Hilsa, Nepal", n.d., https://en.wikipedia.org/wiki/Hilsa,_Nepal  _(NP3)_
- Wikipedia, "Simikot", n.d., https://en.wikipedia.org/wiki/Simikot  _(NP3)_
- Record Nepal (Nyima Dorjee Bhotia), "On the road in Humla", 26 Jun 2018, https://recordnepal.com/on-the-road-in-humla  _(NP3)_
- Himal Press, "Humla district headquarters connected to national road network", 6 Jul 2025, https://en.himalpress.com/humla-district-headquarters-connected-to-national-road-network/  _(NP3)_
- ekantipur, "Humli on the price of frequent fares: 6,500 is paid for traveling 334 km", 2025-01-14 (headline only), https://ekantipur.com/karnali-pradesh/2025/01/14/en/humli-on-the-price-of-frequent-fares-6500-is-paid-for-traveling-334-km-53-30.html  _(NP3)_
- Nepali Times, "Via Tibet", Apr 2002, https://nepalitimes.com/via-tibet  _(NP3)_
- Wikipedia, "Dunai, Nepal", n.d., https://en.wikipedia.org/wiki/Dunai,_Nepal  _(NP4)_
- ekantipur, "Talnu-Dunai section to be upgraded at a cost of Rs 1.73 billion", 2025-10-17, https://ekantipur.com/karnali-pradesh/2025/10/17/en/talnu-dunai-section-to-be-upgraded-at-a-cost-of-rs-173-billion-39-50.html  _(NP4)_
- The Kathmandu Post, "Jajarkot-Dunai road nears completion", 17 Jan 2018, https://kathmandupost.com/money/2018/01/17/jajarkot-dunai-road-nears-completion  _(NP4)_
- ekantipur, "Nepalgunj-Dolpa direct bus service in operation after 6 months", 2025-09-24 (headline only; the "dirt and narrow" and vehicle-change lines come from a search-result summary), https://ekantipur.com/karnali-pradesh/2025/09/24/en/nepalgunj-dolpa-direct-bus-service-in-operation-after-6-months-41-16.html  _(NP4)_
- Ratopati English, "Alternatives being sought for five abandoned bridges, approval to build 14 more bridges in Bheri Corridor", 12 May 2026 (as shown), https://english.ratopati.com/story/62459/alternatives-being-sought-for-five-abandoned-bridges-government-approval-to-build-14-more-bridges-in-bheri-corridor  _(NP4)_
- ekantipur, "Travel of 117 km, change of vehicle at 5 places, 5 thousand fare", 2024-08-25 (headline only), https://ekantipur.com/en/news/2024/08/25/travel-of-117-km-change-of-vehicle-at-5-places-5-thousand-fare-39-15.html  _(NP4)_
- Dineshkhabar (English text of Kantipur story), "Construction of Darchula-Tinkar road: Army started work from two sides", Baisakh 26, 2082 BS (about 9 May 2025), https://dineshkhabar.com/node/121247  _(NP5a)_
- Dineshkhabar, Nepal Army inspection of the Darchula-Tinkar road, Magh 1, 2082 BS (about 14 Jan 2026), https://www.dineshkhabar.com/node/130415  _(NP5a)_
- Wikipedia, "Darchula District", n.d., https://en.wikipedia.org/wiki/Darchula_District  _(NP5a, NP5b)_
- Wikipedia, "Lipulekh", n.d., https://en.wikipedia.org/wiki/Lipulekh  _(NP5a)_
- The Kathmandu Post, "Darchula-Tinkar road still unfinished", 16 Jul 2017, https://kathmandupost.com/money/2017/07/16/darchula-tinkar-road-still-unfinished  _(NP5a)_
- Dineshkhabar, Tinker road budget Rs 1 crore, Asar 12, 2082 BS (about 26 Jun 2025), https://dineshkhabar.com/node/122396  _(NP5a)_
- Wikipedia, "Mahakali Highway", n.d., https://en.wikipedia.org/wiki/Mahakali_Highway  _(NP5b)_
- Ratopati English, "Bus carrying wedding guests falls off cliff", 6 Feb 2026 (as shown), https://english.ratopati.com/story/47080/bus-carrying-wedding-guests-falls-off-cliff-before-wedding-celebrations-begin-entire-village-in-mourning  _(NP5b)_
- Nepal Traveller, "Landslide disrupts Gokuleswor-Darchula road section along Mahakali Highway", n.d. (search summary only), https://nepaltraveller.com/news/landslide-disrupts-gokuleswor-darchula-road-section-along-mahakali-highway  _(NP5b)_
- The Kathmandu Post, "Five dead in Bajhang jeep accidents", 3 Jan 2025, https://kathmandupost.com/sudurpaschim-province/2025/01/03/five-dead-in-bajhang-jeep-accidents  _(NP5b)_
- ekantipur, "Mahakali highway blocked due to landslide in Baitadi", 2025-09-16 (search summary only), https://ekantipur.com/sudurpaschim-pradesh/2025/09/16/en/mahakali-highway-blocked-due-to-landslide-in-baitadi-38-35.html  _(NP5b)_
- ekantipur, "77 road accidents in Dadeldhura in one year, 14 people died", 2025-07-25 (search summary only), https://ekantipur.com/sudurpaschim-pradesh/2025/07/25/en/77-road-accidents-in-dadeldhura-in-one-year-14-people-died-33-15.html  _(NP5b)_
- Wikipedia, "Gamgadhi", n.d., https://en.wikipedia.org/wiki/Gamgadhi  _(NP6)_
- The Himalayan Times, "Heavy snowfall obstructs road in Jumla district", 2022 (search summary only), https://thehimalayantimes.com/nepal/heavy-snowfall-obstructs-road-in-jumla-district  _(NP6)_
- Wikipedia, "Rara Lake", n.d., https://en.wikipedia.org/wiki/Rara_Lake  _(NP6)_
- ekantipur, "Upgrading of Nagma-Gamgadhi road after a decade of track opening", 2026-03-23, https://ekantipur.com/business/2026/03/23/en/upgrading-of-nagma-gamgadhi-road-after-a-decade-of-track-opening-12-13.html  _(NP6)_
- Mero Auto, "Mugu to get first black-topped road, tender process underway" (search summary, DPR 7 m), https://www.en.meroauto.com/mugu-to-get-first-black-topped-road-tender-process-underway/  _(NP6)_
- ekantipur, "Landslides have blocked the Nagam-Gamgadi road for a week", 2026-09-10 (headline), https://ekantipur.com/karnali-pradesh/2026/09/10/en/landslides-have-blocked-the-nagam-gamgadi-road-for-a-week-49-38.html  _(NP6)_
- ekantipur, "Nagam-Gamgadhi road closed due to snowfall", 2026-01-28, https://ekantipur.com/karnali-pradesh/2026/01/28/en/nagam-gamgadhi-road-closed-due-to-snowfall-00-58.html  _(NP6)_
- ekantipur, "Nagm-Gamgadhi road blocked due to snow", 2025-03-01 (headline), https://ekantipur.com/karnali-pradesh/2025/03/01/en/nagm-gamgadhi-road-blocked-due-to-snow-00-00.html  _(NP6)_
- The Kathmandu Post, "Roads to Tibet dragging in the slow lane", 6 Jan 2025, https://kathmandupost.com/karnali-province/2025/01/06/roads-to-tibet-dragging-in-the-slow-lane  _(NP6)_
- Wikipedia, "Yungas Road", n.d. (flagged as needing update), https://en.wikipedia.org/wiki/Yungas_Road  _(WB1)_
- Atlas Obscura, "North Yungas Road" (via search summary: 4,650 m La Cumbre, 600 m abyss, 3.5 m wide), https://assets.atlasobscura.com/places/north-yungas-road  _(WB1)_
- Wikipedia, "Karakoram Highway", n.d., https://en.wikipedia.org/wiki/Karakoram_Highway  _(WB2)_
- Wikipedia, "Reconstruction of the Karakoram Highway", n.d., https://en.wikipedia.org/wiki/Reconstruction_of_the_Karakoram_Highway  _(WB2)_
- search summary of 2025-2026 news (ProPakistani 2025-08-09 "Flood destroys portion of Karakoram Highway", https://propakistani.pk/2025/08/09/flood-destroys-portion-of-karakoram-highway/amp/ ; ProPakistani 2026-09-06 "Heavy rain and flash floods terrorize Gilgit Baltistan", https://propakistani.pk/2026/09/06/heavy-rain-and-flash-floods-terrorize-gilgit-baltistan/ ; page not opened)  _(WB2)_
- Wikipedia, "Friendship Highway (China-Nepal)", n.d., https://en.wikipedia.org/wiki/Friendship_Highway_(China%E2%80%93Nepal)  _(WB3)_
- Wikipedia, "Araniko Highway", n.d. (last edit shown 11 Oct 2026), https://en.wikipedia.org/wiki/Araniko_Highway  _(WB3)_
- Dangerous Roads, "The Friendship Highway: The Ultimate Overland Guide from Lhasa to Nepal", n.d., https://www.dangerousroads.org/index.php/asia/china/105-friendship-highway-china  _(WB3)_
- Wikipedia, "China National Highway 318", n.d., https://en.wikipedia.org/wiki/China_National_Highway_318  _(WB3, WB8)_
- search summaries: B360 Nepal "Rasuwagadhi-Kyirong highway to reopen on Monday" (2024-10-27, https://www.b360nepal.com/detail/23687/rasuwagadhi-kyirong-highway-to-reopen-on-monday-2024-Oct-27-251600) and ekantipur "Landslide blocks Timure-Rasuwagadhi highway" (2026-02-01, https://ekantipur.com/bagmati-pradesh/2026/02/01/en/landslide-blocks-timure-rasuwagadhi-highway-27-34.html), pages not opened  _(WB3)_
- Wikipedia, "Pamir Highway", n.d., https://en.wikipedia.org/wiki/Pamir_Highway  _(WB4)_
- Wikipedia, "M41 highway", n.d., https://en.wikipedia.org/wiki/M41_highway  _(WB4)_
- Novastan, "Traffic jam on Pamir Highway" (photo of the day), 12 Jun 2024, https://novastan.org/en/photo-of-the-day/traffic-jam-on-pamir-highway  _(WB4)_
- search-result summary (hasajacezajace.com "Aktualny przewodnik Pamir Highway"; University of Portsmouth landslide project on the M41), pages not opened  _(WB4)_
- Wikipedia, "Dalton Highway", n.d., https://en.wikipedia.org/wiki/Dalton_Highway  _(WB5)_
- Wikipedia, "Atigun Pass", n.d., https://en.wikipedia.org/wiki/Atigun_Pass  _(WB5)_
- US Bureau of Land Management, "Dalton Highway", n.d., https://www.blm.gov/visit/dalton-highway  _(WB5)_
- search-result summary (The Milepost "Dalton Highway", https://themilepost.com/routes/dalton-highway/ ; Bells Alaska; a trip report), pages not opened  _(WB5)_
- Wikipedia, "Transfăgărășan", n.d., https://en.wikipedia.org/wiki/Transf%C4%83g%C4%83r%C4%83%C8%99an  _(WB6)_
- search-result summaries: Informat.ro "The Transfagarasan could be reopened in June after snow removal" (2026-06-02), https://informat.ro/en/current-affairs/the-transfagarasan-could-be-reopened-in-june-after-snow-removal-124380 ; Romania Insider "Romanian authorities close iconic mountain road Transfagarasan" (Nov 2024), https://www.romania-insider.com/romania-transfagarasan-closed-nov-2024 ; Radio Romania "Traffic has reopened on Transalpina and Transfagarasan" ; pages not opened (Romania Insider returned HTTP 429)  _(WB6)_
- Wikipedia, "Stelvio Pass", n.d., https://en.wikipedia.org/wiki/Stelvio_Pass  _(WB7)_
- search-result summaries (CNN Indonesia 2025-07-29 on the 48 hairpins; wandernundmehr.at pass FAQ; stol.it South Tyrol passes overview), https://www.stol.it/artikel/chronik/suedtirols-paesse-auf-einen-blick-maut-beschraenkungen-und-co ; pages not opened  _(WB7)_
- Climbfinder, "Passo dello Stelvio", n.d., https://climbfinder.com/us/climbs/passe-dello-stelvio  _(WB7)_
- Italy Review, "Stelvio Pass", n.d., https://www.italyreview.com/stelvio-pass.html  _(WB7)_
- Dezeen, "Archermit: Nujiang River 72 Turns Canyon Scenic Area", 2025-11-24, https://www.dezeen.com/2025/11/24/archermit-nujiang-river-72-turns-canyon-scenic-area/  _(WB8)_
- search-result summary of Chinese and Portuguese travel pages (trip.com "From the Yunnan-Tibet Highway to the Sichuan-Tibet Highway: Basu", https://ph.trip.com/moments/poi-banda-grassland-85655 ; O Antagonista; smzdm.com), pages not opened  _(WB8)_
- Wikipedia, "Kolyma Highway", n.d. (mentions 2026 status), https://en.wikipedia.org/wiki/Kolyma_Highway  _(WB9)_
- Dangerous Roads, "Driving the Treacherous Kolyma Highway: Russia's Road of Bones Adventure", n.d., https://www.dangerousroads.org/eastern-europe/russia/48-federal-highway-russia.html  _(WB9)_
- search-result summary of Radio Canada International "Siberia's ice road truckers: a way of life, says writer", 31 Jan 2014, https://www.rcinet.ca/eye-on-the-arctic/2014/01/31/siberias-ice-road-truckers-a-way-of-life-says-writer/ (page returned HTTP 403, not opened)  _(WB9)_
- Legacy IAS, "Kailash - Mansarovar Yatra route from completed", 16 May 2020, https://www.legacyias.com/kailash-mansarovar-yatra-route-from-completed/  _(UK1, UK2)_
- LatestLY / ANI, "Kailash Mansarovar Yatra Route Via Lipulekh Pass Now Largely Vehicle-based: BRO", 5 Jul 2026, https://www.latestly.com/agency-news/india-news-kailash-mansarovar-yatra-route-via-lipulekh-pass-now-largely-vehicle-based-bro-7504350.html/amp  _(UK1, UK3)_
- Wikipedia (all n.d.): Gunji, Uttarakhand; Dharchula; National Highway 9 (India); Kalapani, Uttarakhand; Adi Kailash; Lipulekh; Kailash Mansarovar Yatra (this one carries an AI-text banner). https://en.wikipedia.org/wiki/Gunji,_Uttarakhand etc.  _(UK1, UK2, UK3, UK4)_
- Dynamite News, "Uttarakhand: Heavy rain leads to landslide in Pithoragarh; 28 roads closed", 3 Aug 2025, https://www.dynamitenews.com/national/uttarakhand-heavy-rain-leads-to-landslide-in-pithoragarh-28-roads-closed  _(UK1, UK11, UK2, UK5)_
- search snippets only: Aviation & Defence Universe, "BRO working to restore connectivity at Dharchula in Uttarakhand" (2021 Dobat washout), https://aviation-defence-universe.com/bro-working-to-restore-connectivity-at-dharchula-in-uttarakhand ; India TV topic page "dharchula" (July 2024 slide)  _(UK1, UK2)_
- ETV Bharat, landslide on the Dharchula - Tawaghat road, 20-21 Dec 2024, https://www.etvbharat.com/en/!state/video-of-landslide-in-pithoragarh-district-uttarakhand-highway-enn24122103940 (snippet)  _(UK1)_
- Swarajya news brief (undated) on a 370 km Tanakpur - Pithoragarh - Lipulekh route with about 200 km finished, https://swarajyamag.com/amp/story/news-brief/delhidehradun-expressway-set-for-mussoorie-extension-as-rs-13-lakh-crore-road-push-accelerates-across-uttarakhand (snippet)  _(UK1)_
- Amar Ujala, traffic on the Kailash yatra route resumed after five hours (Kulagad, Malghat), 3 Aug 2026, https://www.amarujala.com/uttarakhand/pithoragarh/traffic-movement-on-the-kailash-yatra-route-could-only-resume-after-five-hours-pithoragarh-news-c-230-1-pth1019-145188-2026-08-03  _(UK1, UK2, UK5)_
- Amar Ujala, five injured as car falls into 70 m gorge on the Tanakpur - Pithoragarh highway (Chalthi Kathaul), 10 Jun 2026, https://www.amarujala.com/uttarakhand/champawat/five-passengers-injured-after-car-falls-into-70-metre-deep-gorge-on-tanakpur-pithoragarh-highway-2026-06-10 (snippet)  _(UK1)_
- PIB text on rajnathsingh.in, "Raksha Mantri Shri Rajnath Singh inaugurates 80 km long road curtailing Kailash-Mansarovar pilgrimage time", 8 May 2020, https://www.rajnathsingh.in/?p=26152  _(UK2, UK3)_
- The Hitavada, "Rajnath inaugurates Kailash Mansarovar highway project", 9 May 2020, https://www.thehitavada.com/Encyc/2020/5/9/Rajnath-inaugurates-Kailash-Mansarovar-highway-project.html  _(UK2)_
- DangerousRoads.org, "How to drive the Dharchula-Lipulekh Road to the Chinese border?", n.d. (tourist site, unverified), https://www.dangerousroads.org/asia/india/7991-lipulekh-pass.html  _(UK2, UK3)_
- Pithoragarh district portal, "Chota Kailash" (old trek table), n.d., https://pithoragarh.nic.in/chotakailash/  _(UK2, UK3, UK4)_
- Dynamite News, "Landslide Blocks Adi Kailash Route in Uttarakhand, Over 350 Pilgrims Halted at Dharchula", 2 Oct 2026, https://www.dynamitenews.com/lifestyle-and-travel/landslide-blocks-adi-kailash-route-in-uttarakhand-over-350-pilgrims-halted-at-dharchula  _(UK2, UK4)_
- NBM&CW, "BRO expedites strategic road to Lipulekh bordering China", 21 Nov 2022, https://www.nbmcw.com/news/roads-highways/bro-expedites-strategic-road-to-lipulekh-bordering-china.html ; ThePrint / ANI, "BRO to complete Kailash Mansarovar road up to Lipulekh by 2024", 16 Nov 2022, https://theprint.in/india/bro-to-complete-kailash-mansarovar-road-up-to-lipulekh-by-2024/1219284/ ; undated Bundi - Garbiyang single-lane detail only from a search snippet  _(UK2, UK3)_
- search snippets: Trek The Himalayas / operator pages on Dharchula - Gunji (70-80 km), https://trekthehimalayas.com/adi-kailash-yatra ; UNI report on the Chiyalekh 5.4 km tunnel (undated, page now 404), https://www.uniindia.com/news/north/infra-uttarakhand-mt-kailash/3628564.html  _(UK2, UK4)_
- Namaste India Trip, "Nabhidhang" (last updated 18 Jul 2026), https://www.namasteindiatrip.com/blog/nabhidhang/  _(UK2, UK3)_
- Drishti IAS, "New road to Kailash Mansarovar", 9 May 2020, https://www.drishtiias.com/daily-updates/daily-news-analysis/new-road-to-kailash-mansarovar  _(UK3)_
- ETV Bharat, "Mansarovar Yatra: 45 Pilgrims Enter Tibet Through Lipulekh Pass", 10 Jul 2025, https://www.etvbharat.com/en/!bharat/mansarovar-yatra-several-pilgrims-enter-tibet-through-lipulekh-pass-enn25071003041  _(UK3)_
- Trip To Temples, "Adi Kailash Yatra FAQs", n.d., https://www.triptotemples.com/blogs/adi-kailash-yatra-faqs  _(UK4)_
- search snippet on the Jolingkong road-head walk (500 m - 4 km), himalayandreamtreks.in (n.d.)  _(UK4)_
- Indian Defence News, "Strategic Munsiyari-Milam Road To Be Complete By 2023-End: BRO Official", Dec 2021, https://www.indiandefensenews.in/2021/12/strategic-munsiyari-milam-road-to-be.html  _(UK5)_
- Wikipedia (n.d., last edit 18 Jul 2026 on Johar Valley): Johar Valley; Milam, India  _(UK5)_
- Amar Ujala (Sanvad), Bilju Nala overflows on the Milam road, 10 Jul 2026, https://www.amarujala.com/uttarakhand/pithoragarh/bilju-nala-overflows-on-milam-road-difficulties-mount-for-villagers-and-the-army-pithoragarh-news-c-230-1-pth1005-144113-2026-07-10  _(UK5)_
- Down To Earth, "Tamak Nala water level recedes in Uttarakhand's Chamoli; alternative route being built to reconnect 17 villages", 11 Aug 2026, https://www.downtoearth.org.in/natural-disasters/tamak-nala-water-level-recedes-in-uttarakhands-chamoli-alternative-route-being-built-to-reconnect-17-villages  _(UK6)_
- Wikipedia (n.d.): Niti Valley; Niti Pass  _(UK6)_
- Wikipedia (n.d.), "Char Dham Highway", https://en.wikipedia.org/wiki/Char_Dham_Highway  _(UK10, UK15, UK7, UK8, UK9)_
- Swarajya, "Centre approves Rs 461 crore for landslide mitigation on NH-134 Char Dham route and NH-9 border highway in Uttarakhand" (title as returned by search; page text names only NH-134), 5 Apr 2026, https://swarajyamag.com/amp/story/news-brief/centre-approves-rs-461-crore-for-landslide-mitigation-on-nh-134-char-dham-route-and-nh-9-border-highway-in-uttarakhand  _(UK15, UK7, UK9)_
- Aaj Tak, UDMA 55 landslide zones on the Char Dham route, 22 Dec 2024, https://www.aajtak.in/india/news/story/landslide-zones-in-uttarakhand-char-dham-yatra-rishikesh-badrinath-route-udma-report-ntc-dskc-2126727-2024-12-22 (snippet) ; The Tribune, "Char Dham routes to be mapped for susceptibility to geological hazards", 29 May 2022, https://www.tribuneindia.com/news/nation/char-dham-routes-to-be-mapped-for-susceptibility-to-geological-hazards-399224  _(UK7)_
- NewKerala / IANS, "Uttarakhand: Badrinath highway reopens after seven-hour closure following landslide", 11-12 Jul 2026, https://www.newkerala.com/news/a/uttarakhand-badrinath-highway-reopens-after-seven-hour-closure-following-270.htm  _(UK7, UK8, UK9)_
- Wikipedia (n.d.): Mana, Uttarakhand; Badrinath  _(UK7, UK8)_
- ETV Bharat, "Char Dham Yatra: Badrinath Pilgrims Face Massive Traffic Jam In Joshimath", 30 May 2026, https://www.etvbharat.com/en/state/char-dham-yatra-badrinath-pilgrims-face-massive-traffic-jam-in-joshimath-enn26053003984 (snippet)  _(UK8)_
- Wikipedia "2025 Uttarakhand avalanche" and the Parliament reply quoted in search results (sansad.in AU4602), Tribune "4 BRO workers dead, hunt on to save 5", 1 Mar 2025 (snippets only)  _(UK8)_
- Wikipedia (n.d.), "Harsil"  _(UK9)_
- Wikipedia (n.d.), "Gangotri"  _(UK9)_
- search snippet of travel-operator pages on the Nelong valley (himalayandreamtreks.in, n.d.) and Tribune "Tourism potential untapped in Nelong valley" (n.d.)  _(UK9)_
- search snippets: IANS 11 Aug 2025 (Limchigad Bailey bridge), News Arena 28 Aug 2025, The Week 16 Aug 2025, Tribune (Dharali relief); Herald Goa and Statesman pages returned 403  _(UK9)_
- Wikipedia (n.d.), "Gaurikund"  _(UK10)_
- search snippets: The Week 30 Jul 2025 (Kedarnath landslides), ETV Bharat 3 Jul 2025 and 25 Jun 2025 (Munkatiya), The Week 10 Sep 2024 (5 dead)  _(UK10)_
- ETV Bharat, "Thousands stranded on Gaurikund-Sonprayag road due to landslides", 20 May 2026, https://www.etvbharat.com/en/bharat/thousands-stranded-on-gaurikund-sonprayag-road-due-to-landslides-enn26052001718  _(UK10)_
- Wikipedia (n.d.), "Munsiari"  _(UK11)_
- Wikipedia (n.d.), "Berinag"  _(UK11)_
- Wikipedia (n.d.), "Almora"  _(UK12)_
- Wikipedia (n.d.), "Bhowali"  _(UK12)_
- Wikipedia (n.d.), "Nainital"  _(UK12)_
- Wikipedia (n.d.), "Sankri"  _(UK13)_
- Wikipedia (n.d.), "Chakrata"  _(UK13)_
- search snippets: ETV Bharat 5 Jul 2026 (car plunges, Kaletha, Sahiya - Kwanu road), ETV Bharat 26 Jun 2025 (Vikasnagar), Tribune "13 killed as utility vehicle falls into gorge in Uttarakhand's Chakrata" (year not shown), ETV Bharat 28 Feb 2024 (Tuni - Hatal road)  _(UK13)_
- Wikipedia (n.d.), "Pindari Glacier"  _(UK14)_
- search snippets: Amar Ujala, Kapkot - Pindari road asphalting, 26 Apr 2026, https://www.amarujala.com/uttarakhand/bageshwar/asphalting-work-begins-on-kapkot-pindari-road-bageshwar-news-c-231-1-bgs1001-124355-2026-04-26 ; Himalayan High (Kathgodam - Loharkhet 180 km), n.d.  _(UK14)_
- Wikipedia (n.d.), "Yamunotri"  _(UK15)_
- DT Next / PTI, "Heavy rain triggers landslides in Uttarakhand, 126 roads shut", 12 Jul 2026, https://www.dtnext.in/news/national/heavy-rain-triggers-landslides-in-uttarakhand-126-roads-shut  _(UK15)_
- search snippets: IANS 29 Jun 2025 "Cloudburst in Uttarkashi, eight missing", Outlook, Orissa Post (Silai Bend)  _(UK15)_

## Appendix: how this file was made

`scratch/tough/`: `research/` (scheme, the four agents' files), `tough_samples.py` (strokes, 1 m samples, slopes, remoteness, districts, valleys), `tough_osm_curve.py` (hairpins and bends from the OSM geometry), `tough_score.py` (windows and T), `tough_report.py` (tables and pictures), `tough_real.py` (parses the research files), `tough_compare.py` (real roads on the map), `road_facts.py` (table one-liners), `build_doc.py` (this file and the details file). Run order: samples, osm_curve, score, real, compare, report, build_doc; about 1 minute in total, numpy only, caches in `scratch/tough/cache/`.
