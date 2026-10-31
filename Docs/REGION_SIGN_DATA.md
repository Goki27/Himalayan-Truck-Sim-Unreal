# Region sign data: Himachal Pradesh, Ladakh, West Nepal

For the region button (road's 1:1 tiles of Himachal, Ladakh and Nepal after Uttarakhand). Written by env-gap on 31 Oct 2026 from the sources below; the roadside stage reads none of it yet (its profiles: `Data/Furniture/RoadsideKit/standards/`, the sign stage: `Docs/ROAD_SIGNS.md`). What a region needs before its boards and stones: section 4 (the traps) and section 5 (still open).

Research for the roadside sign / km-stone / direction-board generator (currently Kumaon only).
Compiled 2026-10-31. Every row has a source. Confidence values:
- **sourced**: primary or official document read.
- **photo-only**: seen on a dated, licensed Commons photo (thumbnail viewed). Shows practice, not the rule.
- **secondary**: Wikipedia, news or OSM wiki only.
- **not found**: no source found. Do not invent a value; keep the Kumaon default and flag it.

Local copies read for this (outside the project, never committed): `claude_temp/env_gap/region_signs/src/`
- `dor_traffic_signs_manual_vol1.pdf` + `v1.txt`: Nepal DoR Traffic Signs Manual Vol 1 (1997), from https://dor.gov.np/home/page/force/178
- `irc_067.2012.pdf` + `irc67.txt`: IRC:67-2012, from https://law.resource.org/pub/in/bis/irc/irc.gov.in.067.2012.pdf
- `c*.jpg`: Commons thumbnails viewed for the photo rows (file names and licences below)

Not obtained: IRC:67-2022 (paywalled; only the 2012 text was read), IRC:8-1980 (not online), the MoRTH km-stone circulars
(morth.gov.in returns a bot page to scripts), and Nepal TSM Vol 2 (2018). Vol 2 is a 93 MB image-only PDF, so it was deleted unread.

---

## 0. India-wide rules (apply to HP and Ladakh; check them against the Kumaon values)

| item | value | source | confidence |
|---|---|---|---|
| Direction-sign colours by road class | Expressway: white on blue. NH, SH and MDR: white on green. ODR/VR: black on white. Urban: white on blue | IRC:67-2012 cl. 8.5, Table 8.3 (p. 31) | sourced (2012 ed.; 2022 not read) |
| Fonts | English "Transport Medium", Hindi "Hindi7"; regional language "as per local practice" | IRC:67-2012 cl. 16.3.1; Sec. 16 design notes (p. ~117) | sourced |
| Number of languages | "normally be limited to two" (said for definition plates) | IRC:67-2012 cl. 13 | sourced |
| Numerals | "international form of Indian numerals" (0-9), not Devanagari digits | IRC:67-2012 cl. 13 | sourced |
| Expressway / overhead boards | Bilingual: regional/local language + English. Expressway entry/exit adds Hindi (3 languages) | IRC:67-2012 cl. 21.3, 22.3 | sourced |
| Script order (which language on top) | No clause found in IRC:67-2012. Photos: HP km stones are Hindi only; the BRO green board in Lahaul has English above Hindi | see rows HP-1, HP-6 | not found (rule) / photo-only |
| Reassurance (route-confirmation) sign | Shows route number, destination and distance; the larger or more important place goes on top | IRC:67-2012 cl. 16.3.4 | sourced |
| Km stones | Type design is IRC:8-1980 (title confirmed). The generator already cites IRC:8 cl. 4. Colour rule (NH yellow, SH green, MDR/ODR other) is secondary only | IRC catalogue https://www.irc.nic.in (IRC:8-1980 "Type Designs for Highway Kilometre Stones"); colours: https://www.udayavani.com/english-news/why-milestones-on-indian-roads-have-different-colours | title sourced; colours secondary |
| Driving side and units | Left-hand traffic; km and km/h | IRC:67-2012 (signs are designed for LHT; speeds in km/h) | sourced |

---

## 1. Himachal Pradesh

| # | item | value | source | confidence |
|---|---|---|---|---|
| HP-1 | Official languages | Hindi (HP Official Language Act 1975). Sanskrit is the 2nd official language: s. 3-A, inserted by Act 9 of 2019 (assent 14 May 2019). Use of Sanskrit only "for such purposes ... as the Government may" notify | https://www.indiacode.nic.in/bitstream/123456789/5711/1/the_himachal_pradesh_official_language_act%2c_1975.pdf ; Act 9/2019: https://www.legitquest.com/act/himachal-pradesh-official-language-amendment-act-2019/4DB7 | sourced |
| HP-2 | Sanskrit on road signs / km stones | No HP order putting Sanskrit on road signs found. (The Uttarakhand Sanskrit signboards were a railway matter.) | search, 31 Oct 2026 | not found: do NOT add Sanskrit |
| HP-3 | Km stone, NH (photo) | Yellow dome. Route number written zero-padded as "05" (NH 5), no "NH" prefix. White body, place name in Hindi only (कुमारसैन), distance "6". Extra red line "ऊंचाई 2190 मीटर" (altitude in metres, Hindi) under the dome | Commons "A milestone showing distance of Kumarsain.jpg" (WP iampiyushnegi, 2020, CC BY-SA 4.0), on NH 5 | photo-only |
| HP-4 | Km stone, old NH 21 (photo) | Yellow dome with "21", white body, Hindi place name + number | Commons "Dainis Matisons, Milestone On the way from Mandi to Manali.jpg" (2008, CC BY 4.0) | photo-only (pre-2010 number) |
| HP-5 | Km stone, MDR (photo) | All white, no coloured dome. "MDR 23" in small Latin letters at the top, Hindi name कांढी, distance 0. Side face has another number (34) | Commons "Kandi Milestone.jpg" (Nrr1729, 2019, CC BY-SA 4.0) | photo-only |
| HP-6 | Km stone, local road (photo) | All white, Hindi only (कसोल 3), no road number | Commons "Milestone of Kasol, Himachal Pradesh.jpg" (Pinakpani, 2022, CC BY 4.0) | photo-only |
| HP-7 | Pass board, Lahaul-Spiti (photo) | White board, red border, Hindi only: "कुंजम पास / ऊँचाई - 4551 मी. / काजा - 78 कि.मी. / लोसर - 19 कि.मी.". HP uses metres and "कि.मी." | Commons "KunzumMilestone.JPG" (Jini.ee06b056, 2011, CC BY-SA 3.0) | photo-only |
| HP-8 | BRO place board on NH 3, Lahaul (photo) | Green board, white text, English on top (KILLINGSARAI) and Hindi below. BRO emblems top-left and top-right; unit codes bottom ("38 BRTF", "70 RCC"). Posts striped black and white | Commons "Killingsarai signboard.jpg" (Kiran Jonnalagadda, 2009, CC BY-SA 2.0) | photo-only |
| HP-9 | NH numbers in HP (2010 scheme) | Main routes: NH 3 (Attari - Mandi - Manali - Leh), NH 5 (Firozpur - Shimla - Shipki La), NH 7 (Fazilka - Paonta - Mana), NH 44. Spurs: 103, 105, 154, 154A (Chakki - Bharmour), 205, 303, 305 (Aut - Sainj via Jalori), 503, 503A, 505 (Khab - Kaza - Gramphoo), 505A (Powari - Kalpa), 705 (Theog - Hatkoti), 707, 907, 907A | https://en.wikipedia.org/wiki/List_of_national_highways_in_India (numbering from the MoRTH Gazette of 28 Apr 2010); NH 154A: MoRTH 2014 notification https://morth.gov.in/sites/default/files/comprehensive_compendium_circular/112.34-04.03.2014-836.pdf | secondary (the gazette PDF itself could not be fetched) |
| HP-10 | Who runs HP NHs | Total 2,592 km: HP PWD 1,238 km, NHAI 785 km, BRO 569 km | HP PWD, "Information on National Highways in Himachal Pradesh": https://hppwd.hp.gov.in/node/5602 | sourced (that page still uses some old numbers) |
| HP-11 | State highways | HP SH numbering is "SH n" (e.g. SH 6 Chhaila - Kumarhatti). Wikipedia notes a 2017 notification denotified all 16 SHs. Current status is unclear | https://en.wikipedia.org/wiki/List_of_state_highways_in_Himachal_Pradesh ; HPPWD list https://hppwd.hp.gov.in/sh-mdrs (not read) | secondary / status not found |
| HP-12 | BRO in HP | BRO holds 569 km of HP NHs (HP-10). Project names for HP (Deepak etc.) are not confirmed | HP-10 | sourced (km) / not found (project) |

---

## 2. Ladakh (Union Territory)

| # | item | value | source | confidence |
|---|---|---|---|---|
| LA-1 | Official languages | English, Hindi, Urdu, Bhoti, Purgi, in that order in s. 3. Ladakh Official Languages Regulation 2025 (No. 3 of 2025), Gazette Extraordinary 2 Jun 2025. English continues where it was already used. Shina, Brokskat, Balti and Ladakhi are only to be "promoted" (s. 4(2)) | https://egazette.gov.in/WriteReadData/2025/263538.pdf | sourced |
| LA-2 | Script for Bhoti | Not stated in the Regulation. On boards, Bhoti/Ladakhi appears in Tibetan script (LA-6) | LA-1, LA-6 | rule not found / photo-only |
| LA-3 | Script order on boards | No rule found. Photos: BRO pass board has English, then Tibetan script, then English text. Km stones are English only (LA-4, LA-5) | photos below | photo-only |
| LA-4 | Km stone, NH 1 (photo) | Yellow dome "NH 1" (Latin, with prefix and space). White body "LEH / 19" in English only. Side face has another distance (415). "BRDB" (Border Roads Development Board) painted at the foot | Commons "Milestone on Srinagar-Leh Highway (NH1), 19 kms before Leh, Ladakh.jpg" (YUVRAJ ANAND, 2011, CC BY-SA 4.0) | photo-only |
| LA-5 | Km stone, other road (photo) | Orange/red dome, white body, "NIMOO / 0", English only. Road class of an orange dome: not found | Commons "Milestone in Nimoo, Ladakh.jpg" (Bernard Gagnon, 2018, CC BY-SA 4.0) | photo-only; class not found |
| LA-6 | Pass board, Project Himank (photo) | Red board, white text, ornate iron top: "KHARDUNG LA" + Tibetan-script name, "18380 FEET", "highest motorable road in the world", "MAINTAINED BY PROJECT HIMANK BORDER ROADS ORGANISATION" | Commons "Khardung la.jpg" (Tomáš Nečas, CC BY 3.0) | photo-only |
| LA-7 | Pass/altitude board, BRO standard style (photo) | Yellow rectangle, red border, red triangle on top with a white snow peak. Text in black: "BRO / LACHUNGLA / ALT-16616 FT." plus unit codes "16 TF" and "111 RCC". English only, feet | Commons "Lachungla Mile Stone.jpg" (RajniUK, 2018, CC BY-SA 4.0) | photo-only |
| LA-8 | BRO slogan boards | Yellow board, red/brown border, black capitals, BRO emblems in the corners, "BORDER ROADS ORGANISATION" in an arc, unit codes at the bottom. Example: "I AM CURVEECOUS BE SLOW" (misspelling is on the real board). Book of these signs: *Peep Peep Don't Sleep* | Commons "Border Roads Organisation sign in Ladakh.jpg" (Christopher Michel, 2014, CC BY 2.0); "Peep, Peep - Don't Sleep. Sign in Ladakh. 2010.jpg" (John Hill, CC BY-SA 4.0); https://en.wikipedia.org/wiki/Project_Himank | photo-only / secondary |
| LA-9 | Altitude on boards vs real | Boards overstate. Khardung La board says 18,380 ft; measured 5,359 m (17,582 ft). The generator should print the board value on the board and use real DEM height in the world | https://en.wikipedia.org/wiki/Khardung_La ; LA-6 | secondary |
| LA-10 | Record passes (boards exist) | Umling La 19,024 ft (5,799 m), Chisumle - Demchok road, BRO 2017. Mig La 19,400 ft, Likaru - Mig La - Fukche road, Project Himank, Oct 2025 (stone reads "Higher the hill, Stronger the will") | https://en.wikipedia.org/wiki/Umling_La ; https://www.newsonair.gov.in/bro-breaks-its-own-record-builds-worlds-highest-motorable-road-at-19400-ft-in-ladakh | secondary |
| LA-11 | Units | BRO boards in Ladakh: feet (LA-6, LA-7). HP state boards: metres (HP-3, HP-7). Distances: km everywhere | photos above | photo-only |
| LA-12 | NH numbers in Ladakh | NH 1 Uri - Srinagar - Kargil - Leh (541 km total); NH 3 Attari - Manali - Leh (enters from HP); NH 301 Kargil - Zanskar (234 km) | https://en.wikipedia.org/wiki/List_of_national_highways_in_India ; https://en.wikipedia.org/wiki/List_of_national_highways_in_India_by_union_territory | secondary |
| LA-13 | BRO projects | Himank (Leh area, set up 1985); Vijayak (Kargil/Zanskar, 2010; Zojila - Kargil - Leh and Nimmu - Padam - Darcha) | https://en.wikipedia.org/wiki/Project_Himank ; https://currentaffairs.adda247.com/project-vijayak-celebrates-15th-raising-day-in-kargil/ | secondary |
| LA-14 | Permit check posts | Inner Line Permit for Indian nationals removed by UT notification of 6 Aug 2021 (extended UT-wide Jan 2022). Foreigners still need a Protected Area Permit. An "ecology fee" is collected via the permit system. Check posts can stay as police/army posts; permit-booth signage is optional | https://voiceofladakh.in/2021/08/indian-nationals-no-longer-need-permit-to-visit-protected-areas-of-ladakh/ ; https://voiceofladakh.in/2022/01/inner-line-permit-not-required-for-indian-citizens-across-ladakh/ | secondary |
| LA-15 | Urdu / Purgi on Kargil boards | Not found (no photo or rule). Do not generate | — | not found |

---

## 3. Nepal (west: Sudurpashchim and Karnali provinces)

| # | item | value | source | confidence |
|---|---|---|---|---|
| NP-1 | Official language | Nepali in Devanagari script (Constitution 2015, Art. 7(1)). A province may add a majority language by provincial law (Art. 7(2)). No Sudurpashchim or Karnali provincial language law found | https://www.constituteproject.org/constitution/Nepal_2016 ; https://thehimalayantimes.com/nepal/nepali-remains-lingua-franca-of-all-provinces | sourced / provincial law not found |
| NP-2 | Sign standard | Traffic Signs Manual, Vol 1 (Aug 1997, DoR Traffic Engineering and Safety Unit) and Vol 2 (appendices: sign drawings, Nepali/English lettering, destination list; DoR lists a 2018 Vol 2) | https://dor.gov.np/home/page/traffic-signs-manuals-vol-1 (PDF /home/page/force/178); https://dor.gov.np/home/page/traffic-signs-manual-vol-2 (/force/177) | sourced (Vol 1 read) |
| NP-3 | Convention | Signs "generally conform to" the 1968 Vienna Convention and are "broadly consistent with those used in India". Adopted by MoWT Standards Committee May 1996 | TSM Vol 1, Sec. A, p. 1 | sourced |
| NP-4 | Shapes and colours | Warning: triangle, apex up, red border, black symbol on white. Prohibitory: circle with red border. Mandatory: blue circle with white symbol. Stop and Give Way: own shapes. Information: rectangle | TSM Vol 1, Sec. D p. 5, E2.1 p. 6, E3.1 p. 42 | sourced |
| NP-5 | Driving side | Left. Signs go on the left-hand side of the road; a 2nd sign on the right is allowed for impact | TSM Vol 1, E2.2 p. 7, E3.1 | sourced |
| NP-6 | Sign codes | A = regulatory (A1-A33), B = warning, C = information/direction (e.g. C23 route confirmation, C29 bridge name), D = supplementary plates | TSM Vol 1, E2.4, E4.4; https://en.wikipedia.org/wiki/Road_signs_in_Nepal | sourced |
| NP-7 | Regulatory sign size | 600 mm diameter on NH/feeder/rural roads; 750 mm where extra impact is needed; 450 mm in tight urban spots; Stop/Give Way 750 mm. Visible from 60 m (75 m on NH) | TSM Vol 1, Table 1, E2.2 p. 7 | sourced |
| NP-8 | Speed limits (units km/h) | Lowest 25 km/h (urban with many pedestrians, bailey bridges). Towns/villages 40; wide village street 50; good town roads max 60; bridges without footways 50. The national rural/highway default is NOT stated in Vol 1. DoTM sets speed zones (VTM Act 2049 s. 115). Kathmandu 50 km/h | TSM Vol 1, E2.3 p. 7; https://en.wikipedia.org/wiki/Speed_limits_in_Nepal | sourced (urban) / national default not found |
| NP-9 | Direction-sign colours | NH: white on dark green. Feeder and other roads: black on white. Route confirmation (C23) on NH: white on green. Temporary diversion: black on yellow. In-town signs on an NH for local places: black on white | TSM Vol 1, E4.3 Table 3 p. 93 | sourced |
| NP-10 | Script order on boards | Nepali above English: "Nepali destination names will be placed above the English" | TSM Vol 1, E4.3 p. 93 | sourced |
| NP-11 | Fonts and sizes | Nepali "Milan TTF"; English UK Transport (Transport Heavy chosen for all signs). Nepali 25 % larger than the English capital height. English cap height: NH direction 150 mm, feeder/minor 100 mm, place ID 200 mm, supplementary plates 60 mm. Tile heights in Table 6 | TSM Vol 1, E4.1 p. 92, G1 p. 195-196 Table 6 | sourced |
| NP-12 | Paint colours | BS 381C: red 537, orange 557, yellow 355, green 226 (NH sign background), green 225 (other green), blue 109. Sign sheeting to BS 873 Part 6 | TSM Vol 1, G2 p. 197 | sourced |
| NP-13 | Route confirmation sign C23 | Green: route number + road name in Nepali and English (example "H4 / Prithvi Rajmarg"), then up to 4 destinations with km. Bracketed names are reached via a junction ahead. Placed 100 m after a junction, then at least every 20 km | TSM Vol 1, C23 sheet (~p. 115) | sourced (uses old H-numbers) |
| NP-14 | Route numbering, current | NH01-NH80, two digits with a leading zero ("NH01"). Lengths per Cabinet decision of 2076/02/06 BS (DoR Statistics of National Highway) | https://dor.gov.np/home/publication/statistics-of-national-highway-snh ; https://wiki.openstreetmap.org/wiki/Nepal/Roads | secondary (the DoR SNH PDF was not read) |
| NP-15 | Old numbering | H01-H?? highways ("H01 Mahendra Rajmarg", "H4 Prithvi Rajmarg" in TSM 1997). Mahakali Highway was H14, now NH66. Old shield "NPL H01.svg" is public domain (Nepali Department of Roads) | TSM Vol 1 C23; https://en.wikipedia.org/wiki/Mahakali_Highway ; Commons "NPL H01.svg" | sourced (TSM) / secondary (mapping) |
| NP-16 | West Nepal NHs | Sudurpashchim: NH01 Mahendra (to Gadda Chauki at the Mahakali border), NH03 Pushpalal, NH05 Postal (Hulaki), NH09 Madan Bhandari, NH62 South Seti, NH63, NH64 Jayaprithvi, NH65 Seti Corridor, NH66 Mahakali Highway (Dhangadhi - Tinkar), NH67 Mahakali Corridor. Karnali: NH03, NH09, NH27, NH55 Rapti, NH56 Rara, NH57 Bheri Corridor, NH58 Karnali Highway (to Hilsa), NH59, NH60 Panchkoshi, NH61 | https://en.wikipedia.org/wiki/List_of_national_highways_in_Nepal_by_province (cites DoR statistics) | secondary |
| NP-17 | Feeder roads | Numbered "F" + 4 digits (e.g. F3202 Kathmandu - Jiri road). DoR runs NHs and feeder roads together as the Strategic Road Network (SRN) | photo NP-18; https://wiki.openstreetmap.org/wiki/Nepal/Roads | photo-only / secondary |
| NP-18 | Km stone, feeder road (photo) | Yellow dome with the road number in Latin ("F3202"). White body, Nepali only, TWO destinations per face (e.g. काठमाण्डौ १०८ कि.मि. / मुडे ३ कि.मि.). **Devanagari digits** (१०८, not 108). Unit "कि.मि." (Nepali spelling; Hindi uses कि.मी.) | Commons "Dolakha0778.JPG", "Dolakha0779.JPG" (Sundar1, 2012, CC BY-SA 3.0) | photo-only |
| NP-19 | Km stone design rule | TSM 1997 mentions a DoR programme of "road marker stones at kilometre intervals on all strategic roads" and a working paper (Aug 1996) with the stone design and the place-name list. The working paper was not found. NH km-stone colours: not found | TSM Vol 1, E4.3 p. 93 | rule not found |
| NP-20 | Numerals on signs | Signs: TSM bilingual signs show Nepali text in Devanagari (Nepali digits on the Nepali line in the C23 example). Km stones: Devanagari digits (NP-18). Speed-limit discs: digits on the A22 drawing not checked | TSM Vol 1 C23; NP-18 | photo-only / partly sourced |
| NP-21 | Road markings | Edge of carriageway (F9): yellow, 100 mm (150 mm for more impact), 2 m mark / 2 m gap. No-parking edge (F11): continuous yellow. This differs from India's white edge lines | TSM Vol 1, F9 and F11 sheets (Sec. E6) | sourced |

---

## 4. Things a Kumaon-tuned generator would get wrong

| # | trap | fix | source |
|---|---|---|---|
| T-1 | Hindi on top everywhere | Nepal: Nepali above English (rule). BRO green boards in HP/Ladakh: English above Hindi (photo). HP state km stones: Hindi only (photo). Ladakh km stones: English only (photo) | NP-10, HP-8, HP-3, LA-4 |
| T-2 | Arabic digits everywhere | Nepal km stones and Nepali text lines use Devanagari digits; India uses 0-9 | NP-18, IRC:67 cl. 13 |
| T-3 | "कि.मी." everywhere | Nepal writes "कि.मि." | NP-18 vs HP-7 |
| T-4 | NH label format | HP stone "05" (zero-padded, no prefix); Ladakh BRO stone "NH 1"; Nepal "NH01" / feeder "F3202" | HP-3, LA-4, NP-14, NP-18 |
| T-5 | Altitude units | BRO boards: feet with "ALT-" or "FEET". HP state boards: metres "ऊँचाई ... मी." | LA-6, LA-7, HP-7 |
| T-6 | Board altitude = terrain altitude | Board values are often overstated (Khardung La +798 ft). Store the board number separately from the DEM | LA-9 |
| T-7 | Kumaon PWD style on BRO roads | Manali - Leh (NH 3), Srinagar - Leh (NH 1) and passes carry BRO yellow/red boards, slogans, unit codes ("38 BRTF / 70 RCC") and "BRDB" on stones | HP-8, LA-4, LA-7, LA-8 |
| T-8 | Edge lines white in Nepal | Nepal TSM edge line is yellow | NP-21 |
| T-9 | Sanskrit / Urdu / Bhoti lines invented | No source shows Sanskrit on HP road signs or Urdu/Purgi on Ladakh road signs. Tibetan script is only seen on the Khardung La board | HP-2, LA-15, LA-6 |
| T-10 | Old Nepal H-numbers | The 1997 TSM examples use H-numbers; current signs use NH01-NH80 (since the 2076 BS decision) | NP-13, NP-14 |

## 5. Open items (not found; ask the producer or keep Kumaon defaults)
- IRC:67-2022 text: is there a language-order clause? Is Table 8.3 unchanged since 2012?
- IRC:8-1980 dimensions and colours for SH, MDR and ODR stones (the generator already has a source; re-check it).
- Nepal national highway speed limit (rural) and the truck limit.
- Nepal NH (not feeder) km-stone colour; the DoR Aug 1996 marker-stone working paper.
- Colour code of the Ladakh orange-dome stone (LA-5).
- Current HP SH list after the 2017 denotification (hppwd.hp.gov.in/sh-mdrs).
- MoRTH 2003 circular "Procedure for Numbering of Kilometer Stones" (SR-2003.02.11), which could not be fetched.
