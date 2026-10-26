# LOGBOOK_PAGES: Dev Singh Bisht's logbook (80 pages)

Part 5 of the writing package in `Docs/Story/`. **Generated from `Data/Story/logbook.json` (the master) by `claude_temp/story/gen_logbook_md.ps1`; edit the JSON, not this file.** Companions: `STORY_STRUCTURE.md` (the mystery map, clues C1 to C7) and `TRIGGERS.md`.

**Status: DRAFT 1.** The Hindi has never been read by a native speaker. Driving advice was checked against the sources named in each row ("basis"): where a web page was read, it is named; where the basis says "driver check", the advice is common truck practice written from knowledge and **must be read by a real hill truck driver before release** (open question 12).

## What the logbook is, in the game

- **The object:** a worn notebook: blue ballpoint, pencil corrections, red ink for the rules he swore never to break, a few tea rings. A page is "blank" until its trigger fires; then it fills in, in his handwriting (a handwriting font plus a paper texture; the pages are text, never recorded voice).
- **Three jobs:** (1) the tutorial voice (a page appears as a hint when the player first meets the thing it teaches); (2) the loading-screen tip (every page marked "tip" can be shown, one at a time, never repeating before all were shown: `LoadingModel` in `UI/Core/HtsUiNotify.h`); (3) the unlock map (finishing a route or reaching a place fills a page; the world map can mark filled places).
- **The mystery:** pages tagged `mystery` carry the clues of `STORY_STRUCTURE.md` section 2.3. They show only when their trigger fires; at dark level A the pages tagged `level_b` stay blank.
- **Montage:** pages 1 to 8 are also the handwriting captions of the bus montage (`SCRIPT_OPENING.md`); the texts are identical (checked).
- **Limit:** 140 characters per language per page (checked); the last page (80) is the only long one.

## Places and roads (pages 1 to 19)

19 pages.

| Page | Title | Ink | Hindi | English | Place | Reveal trigger | Tip | Basis |
|---|---|---|---|---|---|---|---|---|
| 1 `LB.001` | अल्मोड़ा / Almora | blue | अल्मोड़ा: बाज़ार में हॉर्न धीरे। बच्चे और गायें। | Almora: soft horn in the bazaar. Children and cows. | `almora_depot` | `place.entered` id=almora_depot | yes | village rule: stop for animals and walkers (HILL_TRAFFIC_BEHAVIOUR row 27) |
| 2 `LB.002` | खैरना / Khairna | blue | खैरना: पुल के बाद चढ़ाई। गियर पहले से नीचे। | Khairna: the climb starts after the bridge. Shift down before it. | `khairna` | `place.entered` id=khairna | yes | choose the gear before the grade (CDL guidance, open-exam-prep.com) |
| 3 `LB.003` | कैंची / Kainchi | blue | कैंची: मंदिर के पास धीरे। पैदल पहले। | Kainchi: slow near the temple. Walkers first. | `kainchi_dhaba` | `place.entered` id=kainchi_dhaba | yes | crowds at Kainchi Dham (nainital.nic.in); walkers first |
| 4 `LB.004` | भवाली / Bhowali | blue | भवाली: चौराहा। तीन सड़कें मिलती हैं। हॉर्न, फिर आगे। | Bhowali: the crossing. Three roads meet. Horn, then go. | `bhowali_market` | `place.entered` id=bhowali_market | yes | horn as 'I am here' (HILL_TRAFFIC_BEHAVIOUR row 10) |
| 5 `LB.005` | नैनीताल / Nainital | blue | नैनीताल: झील के ऊपर भीड़। धीरज रखना। | Nainital: crowds above the lake. Keep your patience. | `nainital_market` | `place.entered` id=nainital_market | yes | tourist traffic (HILL_TRAFFIC_BEHAVIOUR) |
| 6 `LB.006` | भीमताल / Bhimtal | blue | भीमताल: झील की हवा तेज़। ख़ाली ट्रक को पकड़कर चलाना। | Bhimtal: strong wind off the lake. Hold an empty truck steady. | `bhimtal_depot` | `place.entered` id=bhimtal_depot | yes | an empty flatbed catches crosswind (vehicle core SideDragArea) |
| 7 `LB.007` | काठगोदाम / Kathgodam | blue | काठगोदाम: यहीं से पहाड़ शुरू। ब्रेक, तेल, टायर: पहले जाँच। | Kathgodam: the hills start here. Brakes, oil, tyres: check first. | `kathgodam_yard` | `place.entered` id=kathgodam_yard | yes | pre-trip check before a climb (driver check) |
| 8 `LB.008` | हल्द्वानी / Haldwani | blue | हल्द्वानी: मंडी में सुबह पहुँचो। माल पहले, चाय बाद में। | Haldwani: reach the mandi early. Load first, tea after. | `haldwani_mandi` | `place.entered` id=haldwani_mandi | yes | mandi hours (driver check) |
| 9 `LB.009` | रानीखेत / Ranikhet | blue | रानीखेत: छावनी की सड़क साफ़ और चौड़ी। फ़ौजी गाड़ी दिखे तो जगह दो। | Ranikhet: the cantonment road is clean and wide. Give room to an army vehicle. | `ranikhet_stores` | `place.entered` id=ranikhet_stores | yes | convoys are not overtaken (HILL_TRAFFIC_BEHAVIOUR row 23) |
| 10 `LB.010` | मुक्तेश्वर / Mukteshwar | blue | मुक्तेश्वर: ऊँचाई पर पाला पहले पड़ता है। सुबह की सड़क शाम जैसी नहीं। | Mukteshwar: frost comes first at height. The morning road is not the evening road. | `mukteshwar_depot` | `place.entered` id=mukteshwar_depot | yes | frost at altitude (driver check) |
| 11 `LB.011` | कौसानी / Kausani | blue | कौसानी: सड़क पतली, मोड़ बहुत। नज़ारे के लिए नज़र मत हटाना। | Kausani: a thin road, many bends. Don't take your eyes off it for the view. | `kausani_depot` | `place.entered` id=kausani_depot | yes | general |
| 12 `LB.012` | बागेश्वर / Bageshwar | blue | बागेश्वर: सड़क नदी के किनारे। बरसात में नदी चढ़ती है, ऊपर की तरफ़ रहना। | Bageshwar: the road runs by the river. In the rains the river rises; keep to the upper side. | `bageshwar_depot` | `place.entered` id=bageshwar_depot | yes | driver check |
| 13 `LB.013` | टनकपुर / Tanakpur | blue | टनकपुर: पहाड़ का पहला बड़ा गोदाम। चढ़ने से पहले माल यहीं तौल। | Tanakpur: the first big yard of the hills. Weigh the load here before you climb. | `tanakpur_yard` | `place.entered` id=tanakpur_yard | yes | overload fines exist in the economy (economy.json fines.overload_per_tonne) |
| 14 `LB.014` | चंपावत / Champawat | blue | चंपावत: सड़क चौड़ी लगती है, पर बारिश में मलबा। गेट का समय पूछ लेना। | Champawat: the road looks wide, but there is debris in rain. Ask the gate time. | `champawat_depot` | `place.entered` id=champawat_depot | yes | one-way gate windows (HILL_TRAFFIC_BEHAVIOUR row 23) |
| 15 `LB.015` | पिथौरागढ़ / Pithoragarh | blue | पिथौरागढ़: घाटी बड़ी है, फिर भी मोड़ कड़े। शहर में हॉर्न कम। | Pithoragarh: a big valley, yet hard bends. Fewer horns in town. | `pithoragarh_depot` | `place.entered` id=pithoragarh_depot | yes | horn discipline (HILL_TRAFFIC_BEHAVIOUR row 10) |
| 16 `LB.016` | थल / Thal | blue | थल: आगे मुनस्यारी तक न पंप, न पंचर की दुकान। यहीं तेल, हवा, चेन। | Thal: from here to Munsiyari there's no pump and no puncture shop. Fuel, air and chains here. | `thal` | `place.entered` id=thal | yes | Thal is the last service stop before Munsiyari (tripoto.com account) |
| 17 `LB.017` | मुनस्यारी / Munsiyari | blue | मुनस्यारी: ऊँचा गाँव, ठंडी हवा, तेज़ ढलान। शाम से पहले उतर आना। | Munsiyari: a high village, cold wind, steep slope. Come down before evening. | `munsiyari_depot` | `place.entered` id=munsiyari_depot | yes | daylight on hill roads (HILL_TRAFFIC_BEHAVIOUR row 29) |
| 18 `LB.018` | धारचूला / Dharchula | blue | धारचूला: काली के किनारे एक लेन। जो पहले मोड़ तक पहुँचे, वही पहले। | Dharchula: one lane beside the Kali. Whoever reaches the bend first goes first. | `dharchula_depot` | `place.entered` id=dharchula_depot | yes | narrows rule (HILL_TRAFFIC_BEHAVIOUR rows 7, 8) |
| 19 `LB.019` | जौलजीबी / Jauljibi | blue | जौलजीबी: संगम पर बाज़ार। मेले में सड़क पर लोग: गाड़ी चलाना नहीं, रेंगना। | Jauljibi: a market at the confluence. At fair time people fill the road: crawl, don't drive. | `jauljibi` | `place.entered` id=jauljibi | yes | Jauljibi fair at the Kali and Gori confluence (euttaranchal.com, utsav.gov.in) |

## Driving craft: brakes, gears, engine, tyres, load, weather, rest (pages 20 to 39, 50 to 63)

36 pages.

| Page | Title | Ink | Hindi | English | Place | Reveal trigger | Tip | Basis |
|---|---|---|---|---|---|---|---|---|
| 20 `LB.020` | ब्रेक / Brakes | blue | ब्रेक: दबाओ, छोड़ो। लंबा दबाव यानी गरम ड्रम, यानी ढीले ब्रेक। | Brakes: press, release. A long press means a hot drum, which means weak brakes. | - | `job.delivered` id=M02 | yes | snub braking and brake fade (open-exam-prep.com downgrade guide) |
| 21 `LB.021` | मेला और रामनगर / The fair and Ramnagar | blue | कैंची का मेला, पंद्रह जून: भारी गाड़ी बंद। रामनगर से जाओ, लंबा पर खुला। | Kainchi fair, 15 June: heavy vehicles barred. Go by Ramnagar, longer but open. | `ramnagar_riverbed` | `job.delivered` id=M05 | yes | heavy goods vehicles barred about 13 to 16 June, Ramnagar route (indiatvnews.com, dynamitenews.com) |
| 22 `LB.022` | पहले गियर / Gear first | blue | ढलान शुरू होने से पहले गियर चुनो, ढलान के बीच में नहीं। | Choose the gear before the slope begins, not in the middle of it. | - | `veh.grade.steep` pct=-5 [downhill:5] | yes | set the gear before the descent (open-exam-prep.com) |
| 23 `LB.023` | उतराई का गियर / Gear for the descent | blue | उतराई में वही गियर जो चढ़ाई में लगाया। माल भारी हो तो एक और नीचे। | Going down, use the gear you used to climb. One lower if the load is heavy. | - | `veh.speed.above` kmh=25 [downhill:5] | yes | descend in about the gear used to climb; a starting point to check against the load (bigrentals.com, open-exam-prep.com) |
| 24 `LB.024` | इंजन ब्रेक / Engine brake | blue | इंजन ब्रेक दबाए रख। पैड बचेंगे, और ब्रेक ठंडे रहेंगे। | Hold the exhaust brake. It saves the pads and keeps the brakes cool. | - | `veh.exhaustbrake.on` | yes | engine braking and retarders (open-exam-prep.com, bankspower.com) |
| 25 `LB.025` | न्यूट्रल नहीं / Never neutral | red | ढलान पर न्यूट्रल में कभी नहीं। गाड़ी भागती है, ब्रेक पकड़ नहीं पाते। | Never coast in neutral downhill. The truck runs and the brakes can't hold it. | - | `veh.speed.above` kmh=45 [downhill:5] | yes | never coast in neutral on a downgrade (open-exam-prep.com) |
| 26 `LB.026` | चढ़ाई पर चलना / Hill start | blue | चढ़ाई पर चलना हो तो हैंडब्रेक धीरे छोड़, साथ में गैस। पीछे मत सरकना। | Starting uphill: release the handbrake slowly, with throttle. Don't roll back. | - | `veh.hillhold.active` | yes | hill-start technique (driver check); the RTO test checks it (M03) |
| 27 `LB.027` | मोड़ में / In the bend | blue | मोड़ में धीरे घुसो, बीच में ब्रेक नहीं। गाड़ी लंबी है, पिछले पहिए अंदर कटते हैं। | Enter a hairpin slowly; no braking mid-bend. The truck is long; the rear wheels cut inside. | - | `road.hairpin.passed` index=1 | yes | off-tracking of a long vehicle (driver check) |
| 28 `LB.028` | बस आए तो / If a bus comes | blue | सामने से बस आए तो मोड़ से पहले रुक। मोड़ में दो गाड़ियाँ नहीं समातीं। | If a bus comes, stop before the bend. A bend does not hold two vehicles. | - | `traffic.bus.yield.request` | yes | hairpin rule: whoever is nearer the bend goes (HILL_TRAFFIC_BEHAVIOUR rows 1, 7) |
| 29 `LB.029` | हवा का दबाव / Air pressure | blue | हवा का गेज देख। गिरे तो रुक। बार-बार ब्रेक दबाने से हवा ख़त्म होती है। | Watch the air gauge. If it falls, stop. Pumping the brake drains the air. | - | `veh.air.low` | yes | air brake practice (vehicle core AirWeakBar; strings tip.air_pressure) |
| 30 `LB.030` | पहली बारिश / The first rain | blue | पहली बारिश में सड़क से तेल उभरता है। पहला आधा घंटा सबसे फिसलन भरा। | In the first rain, oil rises from the road. The first half hour is the slipperiest. | - | `env.rain.first` | yes | well-known road-safety fact (driver check) |
| 31 `LB.031` | सड़क बंद हो तो / If a road is shut | blue | सड़क बंद हो तो पहले रेडियो, फिर नक्शा, फिर रास्ता। हड़बड़ी में उल्टा मत करना। | If a road is shut: radio first, map next, then the road. Don't do it the other way round in a hurry. | - | `road.closure.entered` | yes | closures and detours (HILL_TRAFFIC_BEHAVIOUR rows 23, 24) |
| 32 `LB.032` | कोहरा / Fog | blue | कोहरे में सड़क की बाईं लकीर पकड़। हेडलाइट नीची, ऊँची नहीं: रोशनी आँख में लौटती है। | In fog follow the left edge line. Low beam, not high: the light glares back at you. | - | `env.fog.first` | yes | low beams in fog, follow the edge (HILL_TRAFFIC_BEHAVIOUR row 25) |
| 33 `LB.033` | रात में / At night | blue | रात में सामने वाले के लिए बत्ती नीची। मोड़ से पहले फ़्लैश, हॉर्न नहीं। | At night dip for the oncoming driver. A flash before a bend, not the horn. | - | `env.night.first` | yes | dipping, flash before a blind bend (HILL_TRAFFIC_BEHAVIOUR row 13) |
| 34 `LB.034` | पुल पर बर्फ़ / Ice on a bridge | blue | सर्दी में पुल पर बर्फ़ पहले जमती है। पुल से पहले गति कम, पुल पर ब्रेक नहीं। | In winter ice forms first on a bridge. Slow down before it; no braking on it. | - | `env.snow.first` | yes | bridge decks freeze first (driver check) |
| 35 `LB.035` | चेन / Chains | blue | चेन पहले से चढ़ा, फँसने के बाद नहीं। चेन के साथ तीस से ऊपर नहीं। | Fit chains before you get stuck, not after. With chains, never above thirty. | - | `veh.wheel.spin` [weather:snow] | yes | chains: low speed limit (driver check) |
| 36 `LB.036` | तेल की योजना / Fuel plan | blue | ऊँची सड़क से पहले टंकी भर। आगे पंप नहीं, और लौटना भी नहीं। | Fill the tank before a high road. No pump ahead, and no turning back. | - | `fuel.low` | yes | fuel gaps (TOUGH_ROADS.md); strings tip.fuel_plan |
| 37 `LB.037` | इंजन गरम / Hot engine | blue | इंजन गरम हो तो बंद कर, दस मिनट रुक। रेडिएटर का ढक्कन गरम में कभी नहीं खोलना। | If the engine overheats, switch off and wait ten minutes. Never open the radiator cap while hot. | - | `veh.engine.overheat` | yes | radiator cap safety (driver check); fallback trigger: job.delivered M12 |
| 38 `LB.038` | इंजन घिसटे तो / When the engine drags | blue | चढ़ाई में इंजन घिसटे तो नीचे का गियर। ऊँचे गियर में ज़ोर लगाओगे तो इंजन गरम होगा। | If the engine drags on a climb, shift down. Forcing it in a high gear overheats it. | - | `veh.rpm.lugging` | yes | lugging (driver check; Spec PeakTorqueRpm) |
| 39 `LB.039` | हॉर्न की भाषा / The language of the horn | blue | एक छोटा हॉर्न: मैं यहाँ हूँ। दो छोटे: निकलूँगा। लंबा हॉर्न सिर्फ़ ख़तरे में। | One short horn: I'm here. Two short: I'm passing. A long horn only in danger. | - | `veh.horn.blast` | yes | horn discipline (HILL_TRAFFIC_BEHAVIOUR rows 10, 11) |
| 50 `LB.050` | गेट और काफ़िला / Gates and convoys | blue | गेट पर इंतज़ार: इंजन बंद, चाय पी। काफ़िला निकले तो ओवरटेक नहीं। | Waiting at a gate: engine off, have tea. When a convoy passes, no overtaking. | - | `road.gate.hold` minutes=20 | yes | one-way gates and convoys (HILL_TRAFFIC_BEHAVIOUR row 23) |
| 51 `LB.051` | टूटता पहाड़ / A breaking hillside | blue | पहाड़ टूटता दिखे तो तीस मीटर पहले रुक। ऊपर देख, नीचे नहीं। | If a hillside is breaking, stop thirty metres short. Look up, not down. | - | `road.sign.landslide_zone.passed` | yes | do not stop under a slope (driver check) |
| 52 `LB.052` | एक लेन की सड़क / A single-lane road | blue | एक लेन की सड़क: उतरने वाला रुके, चढ़ने वाला जाए। जो पहले मोड़ पर, वही पहले। | Single-lane road: the one going down waits, the one going up goes. First at the bend, first through. | - | `road.narrows.ahead` distance_m=150 | yes | downhill yields on a narrow hill road (Motor Vehicles Regulations 2017, Reg 21(1), per HILL_TRAFFIC_BEHAVIOUR row 1) |
| 53 `LB.053` | मोड़ पर मोड़ / Bend after bend | blue | थल से मुनस्यारी: मोड़ पर मोड़। हर मोड़ पर गियर, फिर हॉर्न, फिर आगे। | Thal to Munsiyari: bend after bend. At each: gear, then horn, then go. | - | `road.hairpin.passed` index=3 [mission:M14:active] | yes | driver check |
| 54 `LB.054` | काली बर्फ़ / Black ice | blue | काली बर्फ़ दिखती नहीं। छाँव का मोड़, पुल, सुबह: वहीं मिलती है। हल्का चला। | Black ice can't be seen. A shaded bend, a bridge, the morning: that's where. Drive lightly. | - | `env.grip.below` scale=0.35 | yes | black ice locations (driver check) |
| 55 `LB.055` | भार का हिसाब / Counting weight | red | भार तराज़ू से नाप, अंदाज़े से नहीं। ज़्यादा भार में ब्रेक जल्दी गरम होते हैं। | Weigh by the scale, not by guess. With more weight the brakes heat sooner. | - | `veh.overload` | yes | load and brake heat (vehicle core BrakeThermalMassKJ; strings tip.load_weight) |
| 56 `LB.056` | पंचर / Puncture | blue | पंचर हो तो गाड़ी किनारे, हैंडब्रेक, पहियों के नीचे पत्थर। नट पहले ढीले, फिर जैक। | A puncture: pull aside, handbrake, stones under the wheels. Loosen the nuts first, then jack. | - | `veh.tyre.puncture` | yes | wheel-change safety (driver check); fallback trigger: job.delivered M11 |
| 57 `LB.057` | स्पेयर / The spare | pencil | स्पेयर की हवा हर महीने देख। वो तब काम आता है जब सबसे बुरा वक़्त हो। | Check the spare's air every month. You need it at the worst time. | - | `job.delivered` id=M11 | yes | driver check |
| 58 `LB.058` | बरसात का पुल / Bridges in the rains | blue | नदी चढ़ी हो तो पुल पर मत रुक। पुल पार करके रुक। | When the river is high, don't stop on the bridge. Cross it, then stop. | - | `road.single_lane_bridge.ahead` distance_m=150 | yes | driver check |
| 59 `LB.059` | थकान / Tiredness | red | आँख भारी हो तो रुक जा। दस मिनट की झपकी, उम्र भर की जान। | When your eyes grow heavy, stop. Ten minutes of sleep is worth a lifetime. | - | `veh.fatigue.high` | yes | rest when drowsy (road safety guidance); fallback trigger: job.delivered M07 |
| 60 `LB.060` | हर दो घंटे / Every two hours | blue | हर दो घंटे रुक। चाय पी, पाँव फैला, टायर छू। | Stop every two hours. Drink tea, stretch your legs, touch the tyres. | - | `stat.km_driven.reached` km=200 | yes | rest breaks; hot tyres show trouble (driver check) |
| 61 `LB.061` | ठंडा टायर / Cold tyres | blue | टायर का दबाव सुबह ठंडे में नाप। गरम टायर में दबाव ज़्यादा दिखता है। | Measure tyre pressure cold, in the morning. A hot tyre reads high. | - | `env.time.at` hhmm=0600 [stat:deliveries>=4] | yes | pressure is read cold (driver check) |
| 62 `LB.062` | ढलान पर खड़ी / Parking on a slope | blue | ढलान पर गाड़ी खड़ी करो तो गियर में, हैंडब्रेक, पहियों के नीचे पत्थर। | Parking on a slope: in gear, handbrake on, stones under the wheels. | - | `veh.stopped` [downhill:6] | yes | parking on a grade (driver check) |
| 63 `LB.063` | बस की पहचान / Know the bus | blue | बस का हॉर्न पहचान। बस मोड़ पर पूरी सड़क लेती है, उसे पहले जाने दे। | Know the bus's horn. A bus takes the whole road at a bend; let it go first. | - | `traffic.bus.passed` | yes | hairpin rule (HILL_TRAFFIC_BEHAVIOUR row 7) |
| 64 `LB.064` | डिपो के नियम / The depot's rules | red | डिपो की चार बातें: ओवरलोड नहीं, रात नहीं, ब्रेक की जाँच, पहले सवारी। | The depot's four rules: no overload, no night run, brake check, people first. | `haldwani_mandi` | `job.delivered` id=M03 | yes | company rules (STORY_BIBLE section 7) |
| 67 `LB.067` | जीप वाले / Jeep drivers | blue | जीप वालों को जगह दे। वो जल्दी में हैं, पर बुरे नहीं। | Give the jeep drivers room. They are in a hurry, but not bad. | - | `traffic.weird_driver.pushed` | yes | pushers and tailgaters (HILL_TRAFFIC_BEHAVIOUR rows 17, 18) |

## Personal notes and dreams

10 pages.

| Page | Title | Ink | Hindi | English | Place | Reveal trigger | Tip | Basis |
|---|---|---|---|---|---|---|---|---|
| 44 `LB.044` | करण के साथ / Riding with Karan | blue | करण के साथ चलना: वो बोलता कम है, सुनता ज़्यादा। इंजन उससे बात करता है। | Riding with Karan: he talks little and listens more. The engine speaks to him. | - | `job.delivered` id=M15 | no | story |
| 45 `LB.045` | आमा की दवा / Aama's medicine | pencil | आमा के लिए: दवा हर महीने की दस को। भूलना नहीं। | For Aama: medicine on the tenth of every month. Don't forget. | - | `stat.deliveries.reached` n=10 | no | story |
| 46 `LB.046` | हिमा का लाइसेंस / Hima's licence | blue | हिमा ने हल्की गाड़ी का लाइसेंस ले लिया। उसे पहाड़ सिखाना है, पर अभी नहीं। | Hima has his light-vehicle licence. I must teach him the mountain, but not yet. | - | `stat.licence.reached` n=2 | no | story |
| 47 `LB.047` | पूजा / Pooja | pencil | पूजा: बारहवीं। फ़ीस भर दी। अब जो भी हो, वो पढ़ेगी। | Pooja: twelfth class. Fees paid. Whatever happens, she will study. | - | `stat.deliveries.reached` n=20 | no | story |
| 49 `LB.049` | जोशी जी / Joshi-ji | blue | जोशी जी भले आदमी हैं। हिसाब के पक्के, दिल के कच्चे। | Joshi-ji is a good man. Firm in accounts, soft at heart. | - | `job.delivered` id=M08 | no | story |
| 65 `LB.065` | गाड़ी की आँख / The truck's eye | pencil | गाड़ी पर आँख बनवाई, बुरी नज़र से बचाएगी। असली बचाव: अपनी आँख खुली रखना। | Had an eye painted on the truck; it keeps the evil eye away. The real protection: keep your own eyes open. | - | `truck.purchased` | no | truck art and nazar motifs (Wikipedia 'Truck art in South Asia', trucksbuses.com) |
| 66 `LB.066` | कैंची की चाय / Kainchi's tea | tea | कैंची की चाय सबसे अच्छी। हीरा दीदी पूछती नहीं, बस गिलास रख देती है। | The best tea is at Kainchi. Hira didi doesn't ask; she just sets the glass down. | `kainchi_dhaba` | `job.delivered` id=M04 | no | story |
| 68 `LB.068` | हिमाचल का सपना / A dream of Himachal | pencil | एक दिन हिमाचल के सेब ले जाने हैं। सुना है रास्ता बहुत कठिन है। | One day I want to carry Himachal's apples. They say the road is very hard. | - | `region.entered` id=himachal | no | story |
| 69 `LB.069` | लेह तक / As far as Leh | pencil | बस एक बार, लेह तक। शायद हिमा जाए। | Just once, as far as Leh. Perhaps Hima will go. | - | `region.entered` id=ladakh | no | story |
| 77 `LB.077` | स्टीयरिंग / The steering wheel | pencil | सात साल पहले हिमा ने पहली बार स्टीयरिंग पकड़ा, मेरी गोद में बैठकर। उसकी हँसी नहीं भूलता। | Seven years ago Hima first held a steering wheel, sitting on my lap. I can't forget his laugh. | `dhaunikhet` | `job.delivered` id=M07 | no | story |

## The mystery: the rule, the lining, the debts, the rice, the last winter (clues C1 to C7)

15 pages.

| Page | Title | Ink | Hindi | English | Place | Reveal trigger | Tip | Basis |
|---|---|---|---|---|---|---|---|---|
| 40 `LB.040` | माघ का नियम / The Magh rule **C1** | red | माघ में रात को अल्मोड़ा रोड नहीं। चाहे कितना भी भाड़ा मिले। | Never the Almora road at night in Magh. Whatever the pay. | `kainchi_dhaba` | `place.entered` id=kainchi_dhaba [mission:M04:active] | no | story |
| 41 `LB.041` | ब्रेक लाइनिंग / Brake lining **C2** | blue (02-09) | ब्रेक लाइनिंग ₹6,200। चौदह फ़रवरी को। तब तक ध्यान से। | Brake lining Rs 6,200. On 14 February. Until then, go carefully. | - | `job.delivered` id=M07 | no | story |
| 42 `LB.042` | उधार की सूची / The list of debts **C3** | pencil | समिति ₹17,000 · दवा ₹2,000 · दिनेश ₹6,200 (लौटाया)। | Society Rs 17,000 · medicine Rs 2,000 · Dinesh Rs 6,200 (repaid). | - | `job.delivered` id=M09 | no | story |
| 43 `LB.043` | मुनस्यारी का चावल / Munsiyari's rice **C5** | tea | मुनस्यारी का चावल, हर जाड़े। भाड़ा नहीं, बस तेल। हेमवती दीदी की चाय मुफ़्त। | Munsiyari's rice, every winter. No freight, only the fuel. Hemwati didi's tea is free. | `munsiyari_depot` | `job.delivered` id=M14 | no | story |
| 48 `LB.048` | दिनेश / Dinesh **C4** | blue (02-09) | दिनेश का उधार चुका दिया। अच्छा लड़का है, बस हमेशा जल्दी में। | Paid Dinesh back. A good boy, always in a hurry. | - | `job.delivered` id=M12 | no | story |
| 70 `LB.070` | दिसंबर / December | blue (12-20) | दिसंबर: समिति का तगादा। कहा, फ़रवरी तक दूँगा। | December: the society pressed me. I said I'd pay by February. | - | `job.delivered` id=M10 | no | story |
| 71 `LB.071` | आमा की दवा / The medicine | pencil (01-03) | आमा की दवा: ₹2,000 महीना। कम नहीं हो सकता। | Aama's medicine: Rs 2,000 a month. It can't be cut. | - | `job.delivered` id=M11 | no | story |
| 72 `LB.072` | जनवरी / January | blue (01-18) | जनवरी: बर्फ़ बहुत। भाड़ा आधा। घर का ख़र्च पूरा। | January: a lot of snow. Half the freight. The household costs, in full. | - | `job.delivered` id=M12 | no | story |
| 73 `LB.073` | ब्रेक की आवाज़ / The brake sound **C2** | blue (01-26) | ब्रेक की आवाज़ बदली है। दिनेश कहता है लाइनिंग घिस गई। | The brakes sound different. Dinesh says the lining is worn. | - | `job.delivered` id=M14 | no | story |
| 74 `LB.074` | टायर / A tyre **C2** | blue (02-09) | पुराना टायर बदला। ब्रेक की बात अगले हफ़्ते, पैसे जुड़ते ही। | Changed an old tyre. The brake matter next week, as soon as the money gathers. | - | `job.delivered` id=M13 | no | story |
| 75 `LB.075` | रात कम / Fewer nights | blue (02-01) | रात में कम चलाना है। पर कर्ज़ घड़ी नहीं देखता। | I should drive less at night. But debt doesn't look at the clock. | - | `job.delivered` id=M15 | no | story |
| 76 `LB.076` | थकान / Tired | tea (02-10) | आज बहुत थका हूँ। नींद आधी। पर काम तो काम है। | Very tired today. Half a night's sleep. But work is work. | - | `job.delivered` id=M15 | no | story |
| 78 `LB.078` | जोशी जी का फ़ोन / Joshi-ji's call **C7** | blue (02-11) | जोशी जी का फ़ोन: सत्रह टन, दुगुना भाड़ा, सुबह तक। ₹6,400। समिति की क़िस्त निकल आएगी। | Joshi-ji's call: seventeen tonnes, double rate, by morning. Rs 6,400. It will cover the society's instalment. | - | `story.page.revealed` page=LB.080 | no | story |
| 79 `LB.079` | करण से / To Karan **C6** | blue (02-11) | करण से कहा, चल साथ। उसे बुखार है, उसने कोहरा बताया, मना किया। मैंने कहा, आधे घंटे की बात है। | Told Karan, come along. He has a fever, spoke of the fog, said no. I said it's half an hour's matter. | - | `story.page.revealed` page=LB.080 | no | story |
| 80 `LB.080` | आख़िरी पन्ना / The last page **C7** | blue (02-11) | 11 फ़रवरी, रात 11:05, कैंची। चाय पी। थका हूँ। कोहरा घना है। माल सत्रह टन, सीमा से ऊपर। ब्रेक पुराने हैं। आज लाल स्याही के सारे नियम तोड़ दिए: माघ, रात, ओवरलोड, बिना जाँच। बेटा, ये किताब तेरी है। जो मैंने नहीं माना, तू मानना। सुबह तक पहुँच जाऊँगा। चाय पीकर चलता हूँ। | 11 February, 11:05 pm, Kainchi. Had tea. I'm tired. The fog is thick. Load seventeen tonnes, over the limit. The brakes are old. Today I broke every rule in red ink: Magh, night, overload, no check. Son, this book is yours. What I didn't follow, you follow. I'll reach by morning. I'll go after the tea. | `kainchi_dhaba` | `place.entered` id=kainchi_dhaba [mission:M16:active] | no | story |

## Numbers and checks

- Pages: 80 (60 to 100 wanted). Loading-screen tips: 55. Pages whose advice rests on a source read in this session or on a project document: 35 of the tip pages. Pages that rest on common truck practice and need a hill driver's reading: 20 (listed next).
- Pages by ink: 
- Pages that carry a clue of the mystery: 

### Advice pages to be read by a real hill truck driver

| Page | Advice (English) |
|---|---|
| LB.007 | Kathgodam: the hills start here. Brakes, oil, tyres: check first. |
| LB.008 | Haldwani: reach the mandi early. Load first, tea after. |
| LB.010 | Mukteshwar: frost comes first at height. The morning road is not the evening road. |
| LB.012 | Bageshwar: the road runs by the river. In the rains the river rises; keep to the upper side. |
| LB.026 | Starting uphill: release the handbrake slowly, with throttle. Don't roll back. |
| LB.027 | Enter a hairpin slowly; no braking mid-bend. The truck is long; the rear wheels cut inside. |
| LB.030 | In the first rain, oil rises from the road. The first half hour is the slipperiest. |
| LB.034 | In winter ice forms first on a bridge. Slow down before it; no braking on it. |
| LB.035 | Fit chains before you get stuck, not after. With chains, never above thirty. |
| LB.037 | If the engine overheats, switch off and wait ten minutes. Never open the radiator cap while hot. |
| LB.038 | If the engine drags on a climb, shift down. Forcing it in a high gear overheats it. |
| LB.051 | If a hillside is breaking, stop thirty metres short. Look up, not down. |
| LB.053 | Thal to Munsiyari: bend after bend. At each: gear, then horn, then go. |
| LB.054 | Black ice can't be seen. A shaded bend, a bridge, the morning: that's where. Drive lightly. |
| LB.056 | A puncture: pull aside, handbrake, stones under the wheels. Loosen the nuts first, then jack. |
| LB.057 | Check the spare's air every month. You need it at the worst time. |
| LB.058 | When the river is high, don't stop on the bridge. Cross it, then stop. |
| LB.060 | Stop every two hours. Drink tea, stretch your legs, touch the tyres. |
| LB.061 | Measure tyre pressure cold, in the morning. A hot tyre reads high. |
| LB.062 | Parking on a slope: in gear, handbrake on, stones under the wheels. |

### The advice that follows the sources

- **Descents** (pages 20, 22, 23, 24, 25): choose the gear before the descent; about the gear used to climb as a starting point, checked against the grade and the load; never coast in neutral; use the engine, exhaust brake or retarder; snub the service brake (press firmly, release fully, repeat) instead of a long press; brake fade comes from heat. Sources: the CDL downgrade guides on open-exam-prep.com (sections "Downgrade operations, brake fade and escape ramps", "Engine braking, auxiliary retarders and gear selection before the grade"), bankspower.com, bigrentals.com; the vehicle core models the same (brake heat and fade, `Spec` BrakeThermalMassKJ, FadeStartTemp). One of the guides notes that the old "same gear as climbing" rule was revised: the page says "a starting point", on purpose.
- **Priority and bends** (pages 28, 52, 63): the downhill vehicle gives way on a narrow hill road; at a hairpin the nearer vehicle goes and a bus takes the whole bend. Sources: the Motor Vehicles (Driving) Regulations 2017 Reg 21(1) as summarised in `HILL_TRAFFIC_BEHAVIOUR.md` rows 1, 7 and 8, and the traffic core tests.
- **Horn, flash, night** (pages 33, 39, 67): horn discipline and the flash language are `HILL_TRAFFIC_BEHAVIOUR.md` rows 9 to 15.
- **Gates, convoys, closures** (pages 21, 31, 50): `HILL_TRAFFIC_BEHAVIOUR.md` rows 23 and 24 and the Kainchi Dham fair advisories (indiatvnews.com, dynamitenews.com).
- **Fuel and gaps** (pages 16, 36): `TOUGH_ROADS.md`; Thal as the last service stop is from a traveller's account on tripoto.com (one source).

## How a page is revealed (the rules for the UI)

1. A trigger of `TRIGGERS.md` fires with the arguments of the row and the conditions hold: the page changes from blank to written (with a short "new page" card, `story.page.revealed`).
2. If a page names a place, the place shows on the world map in "visited" colour.
3. Pages with a `fallback:` tag use the named trigger when the mechanic behind the main trigger does not exist yet (`veh.engine.overheat`, `veh.tyre.puncture`, `veh.fatigue.high`).
4. A page is never lost: if the trigger fired while the player was in a menu, it is revealed on return.
5. The player can open the logbook from the pause menu (`ui.logbook.opened`, new) and read all revealed pages; blank pages show their title faintly ("faded preview") only for pages 1 to 19.

## Sources

Written for this package. Real places and facts: `STORY_BIBLE.md` section 8 and 10. Driving practice: the pages named above. Everything else (the father, the debts, the last winter) is invented; no real person or accident is described.
