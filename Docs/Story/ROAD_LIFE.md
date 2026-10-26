# ROAD_LIFE: the small moments, signs, reactions, replies and the tea trail

Part of the writing package in `Docs/Story/` (the "award bar" upgrade, `STORY_AWARD_BAR.md`). **Generated from `Data/Story/moments.json` (the master) by `claude_temp/story/gen_moments_md.ps1`; edit the JSON, not this file.** None of this is needed for the main story and none of it blocks driving or takes the truck from the player: it is the life of the road, so that the world is warm, funny and alive between the missions.

**Status: DRAFT 1.** Hindi never read by a native speaker; customs marked as to-check need a Kumaoni reader; signs and slogans are original (no existing slogan was copied; the Border Roads Organisation's witty hill signs are the spirit: Project Himank, Ladakh, per thebetterindia.com and shantitravel.com).

## How it works

- A **moment** fires on its trigger (`world.moment.roll` = the ambient-event spawner rolled for this zone, or an event trigger) when its conditions hold; `rarity` and `cooldown_s` keep it special; every line is skippable; a moment never stops the truck and never costs money or reputation (the letter and the jerrycan are offered favours).
- **Signs** are real road signs on the map (the sign generator already prints Hindi and English); one slogan per sign site, chosen by the placement tag.
- **Reactions** are pool lines that answer how the player drives (on time, early, late, a bump, a fine, 1,000 km). They are never scolding.
- **Reply chips**: under some of Aama's messages the player may tap one of two or three short replies; Aama answers; nothing changes in the plot; it builds the bond (everyone texts home).
- **The tea trail**: twelve places where the father drank tea. Stopping at one for a minute fills a "tea ring" and the father's note in a logbook page "The tea list", and rests the driver (fatigue, when it exists).

## Moments: Funny (11)

| ID | Moment | Trigger | Conditions | Rarity | What happens (staging) | Lines | Needs |
|---|---|---|---|---|---|---|---|
| `MO.001` | The goat parliament | `world.moment.roll` region=kumaon | time:day, !weather:fog | common, cooldown 900 s | A herd of goats takes the whole road. A boy with a stick shrugs at the truck. All traffic waits; no penalty. A horn tap makes one goat look up and nothing else happens. | **villager**: बस दो मिनट, दाज्यू! बकरियाँ जल्दी नहीं करतीं। / *Just two minutes, dajyu! Goats don't hurry.* | animal crossing (HILL_TRAFFIC row 27, missing); villager figure |
| `MO.002` | The langur at the fruit stall | `place.near` id=bhowali_market, m=400 | time:day | uncommon, cooldown 1800 s | A langur sits on the stall roof, takes a banana, and eats it looking straight at the player. The stall keeper waves a cloth. | **villager**: अरे! मेरा केला! पकड़ो उसे! / *Hey! My banana! Catch him!* | a monkey prop with one animation |
| `MO.004` | The wedding band | `world.moment.roll` region=kumaon | season:winter | uncommon, cooldown 3600 s | A wedding party with a drum and trumpet band fills the road, the groom on a decorated horse. They wave the truck to wait and offer sweets to the cab. A tap of the horn makes the band answer with a flourish. Not played from mid-December to mid-January (Kharmas: no weddings, to check). | **villager**: आइए, आइए! बारात है, चाय-मिठाई लेते जाइए! / *Come, come! It's a wedding party; take tea and sweets!* | a procession event on a wide road; wedding season in winter (to check) |
| `MO.006` | Slogans in a stand-off | `traffic.horn.heard` kind=DoubleHonk | region:kumaon | uncommon, cooldown 1800 s | Two trucks meet on a narrow stretch. One backs towards a lay-by while the other driver reads its painted tail board aloud, and the backing driver answers by reading the front sign of the other truck; both laugh. Uses the traffic core's stand-off resolution. | **villager**: तेरी गाड़ी के पीछे लिखा है हॉर्न ओके प्लीज़, तो बजा न! / *It says Horn OK Please on your tail board, so blow it!*<br>**villager**: और तेरी गाड़ी के आगे लिखा है धीरे चलो। पहले वही कर! / *And the front of yours says Go slowly. Do that first!* | driver figures in truck cabs; slogans on tail boards (truck art) |
| `MO.011` | Sunny's cargo | `traffic.weird_driver.pushed` | flag:tutorial_done | uncommon, cooldown 3600 s | Sunny's jeep goes by with a tiered wedding cake wedged on the roof, held by two nervous passengers leaning out. He is still leaning on the horn. | **sunny**: भाई साहब, शादी का केक है, हिलना नहीं चाहिए! / *Brother, it's a wedding cake: it mustn't wobble!* | a jeep with a roof load (traffic bodies) |
| `MO.013` | The tyre-shop dog | `place.entered` id=thal | - | common, cooldown 600 s | A dog sleeps on the stack of old tyres at Jagdish Chacha's shop and does not move for anything. | (no line) | a dog prop |
| `MO.015` | The whistle war | `traffic.bus.passed` | flag:tutorial_done | uncommon, cooldown 3600 s | Bhuwan da's bus and another bus whistle at each other at a lay-by, then both conductors share a tea glass on the step. | **bhuwan**: तेरी सीटी में दम नहीं, भाई! / *Your whistle has no strength, brother!* | a second bus; two conductor figures |
| `MO.019` | Your truck on the radio | `job.delivered` id=any | stat:deliveries>=12 | uncommon, cooldown 7200 s | A dedication on Kumaon Awaaz names the player's truck (the name given at the purchase or the company truck's nickname). A roadside tea stall nearby turns the radio up. | **neelam**: {truck} के नाम, जो आज भी घाट पर है। सलाम! / *A dedication to {truck}, still on the ghat today. Salaam!* | a truck name in the career |
| `MO.022` | A photo at the hairpin | `road.hairpin.ahead` distance_m=120 | month:05, time:day | uncommon, cooldown 3600 s | A family of tourists poses for a photo at the apex of a hairpin, backs to the road. A short horn makes them turn, laugh and jump to the verge. Never a joke at their expense: the player is the one who has the road to share. | **villager**: रुको-रुको, एक फ़ोटो! ...ओहो, ट्रक आ गया! / *Wait, wait, one photo! ...Oh, here comes a truck!* | tourist figures |
| `MO.025` | Lemon and chilli | `truck.garage.opened` | - | uncommon, cooldown 7200 s | Dinesh hangs a string of lemon and green chillies on the bumper: the old way to keep the evil eye off a truck. The player can keep it as a cab item. | **dinesh**: आज बुढ़िया के बंपर पर नींबू-मिर्ची टाँगी है। नज़र न लगे। / *Hung lemon and chilli on the old lady's bumper today. Keep the evil eye away.* | a cab and bumper item |
| `MO.027` | The conductor's price list | `place.near` id=almora_depot, m=400 | time:day | common, cooldown 1800 s | At the Almora stand a conductor shouts the stops in a rhythm like a song. Two ticket-sellers answer each other across the road. | **bhuwan**: कैंची, भवाली, काठगोदाम, हल्द्वानी! चलो, चलो, सीट ख़ाली है! / *Kainchi, Bhowali, Kathgodam, Haldwani! Come on, come on, seats free!* | bus stand ambience |

## Moments: Tender (10)

| ID | Moment | Trigger | Conditions | Rarity | What happens (staging) | Lines | Needs |
|---|---|---|---|---|---|---|---|
| `MO.003` | School is out | `world.moment.roll` region=kumaon | hour:14-15, !weather:rain | common, cooldown 1200 s | Children in uniform walk on the road edge in a line. They wave. A soft horn tap makes them cheer; a long horn makes them cover their ears and frown. | **child**: ट्रक अंकल, हॉर्न! हॉर्न! / *Truck uncle, horn! Horn!*<br>**child**: वाह! फिर से! / *Wow! Again!* | child figures; veh.horn.blast reaction |
| `MO.008` | The fodder carrier | `world.moment.roll` region=kumaon | time:day | common, cooldown 1200 s | A woman with an enormous bundle of grass on her back crosses at a footpath. If the truck waits, she nods and says a blessing; she is never a joke. | **villager**: जीते रहो, बेटा। धीरे चलना। / *Live long, son. Drive slowly.* | villager figure with a load |
| `MO.009` | The shrine honk | `world.moment.roll` region=kumaon | !time:night | common, cooldown 1800 s | Trucks ahead give one short horn as they pass a roadside shrine and the driver touches his forehead. The player can tap the horn to join; nothing is scored. The radio dips for a second. (A custom of drivers to be confirmed by a native review.) | (no line) | a roadside shrine prop (the level has temples); AI horn at a prop |
| `MO.012` | A letter for the next village | `world.moment.roll` region=kumaon | time:day, stat:deliveries>=8 | uncommon, cooldown 3600 s | A man at a bus stop hands a folded letter up to the cab: "for the next village". The player gives it to a shopkeeper there (a stop, no timer). The shopkeeper says thanks; reputation +1. | **villager**: भाई, ये चिट्ठी अगले गाँव में दे देना। बड़ी मेहरबानी! / *Brother, please hand this letter in the next village. Many thanks!* | a tiny favour job (jobs session) |
| `MO.017` | A jerrycan from a stranger | `fuel.low` | region:kumaon | uncommon, cooldown 3600 s | A man at a roadside tea stall offers two litres of diesel from a can: enough to reach the next pump. The player pays the stall's price. Teaches the fuel gap and the community of the road. | **villager**: तेल कम है, भाई? मेरे पास दो लीटर है, पंप तक चल जाएगा। / *Low on diesel, brother? I have two litres; it will get you to the pump.* | fuel (economy: exists); a small shop event |
| `MO.018` | The salute | `traffic.convoy.passed` | flag:met_negi | common, cooldown 1800 s | A soldier in the last truck of the convoy salutes the player's truck. A horn tap answers. | **negi**: जय हिंद! / *Jai Hind!* | a convoy of army trucks (traffic) |
| `MO.020` | Tea at the gate | `road.gate.hold` minutes=20 | - | common, cooldown 1800 s | While the player waits at a one-way gate, the gate keeper brings tea to every driver in the queue. Engines are switched off; the road is quiet. | **villager**: चाय पी लीजिए, साहब। गेट अभी बंद है। / *Have some tea, sir. The gate is closed for now.* | the gate event (traffic) |
| `MO.023` | Uncle, can I blow the horn? | `place.entered` id=kainchi_dhaba | flag:tutorial_done, time:day | rare, cooldown 14400 s | A small child at the dhaba asks to blow the horn. The player taps it; the child laughs and says what he will be when he grows up. (A quiet echo of the logbook page about Hima on his father's lap, LB.077.) | **child**: अंकल, मैं हॉर्न बजाऊँ? / *Uncle, can I blow the horn?*<br>**child**: हाहा! मैं बड़ा होकर ट्रक चलाऊँगा! / *Haha! When I grow up I'll drive a truck!* | a child figure at a dhaba; veh.horn.blast |
| `MO.024` | You are Dev Singh's boy | `world.moment.roll` region=kumaon | stat:deliveries>=20, flag:act1_done | rare, cooldown 36000 s | An old man on the step of a roadside shop raises a hand as the truck goes by and calls out. Once a career; if the player stops he says no more and offers tea. The community remembers the father. | **villager**: तू देव सिंह का लड़का है न? तेरे गाड़ी चलाने के ढंग से पहचान लिया। / *You're Dev Singh's boy, aren't you? I knew you by the way you drive.* | a villager figure at a shop |
| `MO.028` | A lamp at the shrine | `env.sunset` | region:kumaon | common, cooldown 3600 s | At dusk a woman lights a small lamp at a roadside shrine; the flame is the only warm light on the slope. Trucks slow without being asked. | (no line) | a shrine and a lamp light |

## Moments: Awe (5)

| ID | Moment | Trigger | Conditions | Rarity | What happens (staging) | Lines | Needs |
|---|---|---|---|---|---|---|---|
| `MO.005` | The snow range at dawn | `world.moment.roll` region=kumaon | season:autumn, time:dawn | uncommon, cooldown 3600 s | At a bend the fog falls away and the whole snow range stands pink over the valley. The radio drops to a whisper; one note of a bamboo flute. The camera offers a photo prompt (photo mode, later). | (no line) | distant snow peaks (open in GAME_SCOPE); sky presets; photo mode (later) |
| `MO.010` | The sea of cloud | `world.moment.roll` region=kumaon | season:monsoon, time:dawn | uncommon, cooldown 3600 s | The valley below the road is full of white cloud up to the guard wall; peaks stand out of it. The engine seems quiet. Held for 8 seconds, then the road turns. | (no line) | valley fog layer below the road (sky and weather) |
| `MO.014` | Lamps on the mountain | `world.moment.roll` region=kumaon | time:night, !weather:fog, !weather:rain | common, cooldown 1800 s | On a night drive the slopes on both sides are dotted with the lamps of villages, like a second sky. Engine quiet, radio low. | (no line) | village lights at night (the villages exist: 47,000 houses) |
| `MO.016` | Panchachuli pink | `place.entered` id=munsiyari_depot | time:dawn | uncommon, cooldown 7200 s | At Munsiyari the five peaks of Panchachuli turn pink in the first light. Hemwati Didi stands on her step with her tea and says nothing. | (no line) | the peak skyline (open) |
| `MO.021` | The buransh road | `world.moment.roll` region=kumaon | season:spring, time:day | uncommon, cooldown 3600 s | Red rhododendron in bloom lines the bend; petals fall across the windscreen. The music is a single flute phrase. | (no line) | rhododendron trees at 1,500 to 2,500 m (forest species list, open) |

## Moments: Tense (2)

| ID | Moment | Trigger | Conditions | Rarity | What happens (staging) | Lines | Needs |
|---|---|---|---|---|---|---|---|
| `MO.007` | Pebbles from above | `road.sign.landslide_zone.passed` | season:monsoon | uncommon, cooldown 1800 s | Small stones trickle down the cut slope onto the road and bounce off the tarmac. If the truck stops under the slope a larger stone falls behind it; if it drives on, nothing more. | **hint**: ऊपर से कंकड़ गिर रहे हैं: रुकें नहीं, आगे बढ़ें / *Pebbles falling from above: don't stop, move on* | falling-rock effect (visual only) |
| `MO.026` | A truck behind you in fog | `env.fog.forms` | time:night | uncommon, cooldown 3600 s | In dense fog two tail-lights ahead slow and a headlight flash from behind says: I am here. The player flashes back. The three vehicles cross a long bend together without a word. | (no line) | the flash language of the traffic core (exists) |

## Road signs (20, original)

For the sign generator (`Docs/ROAD_SIGNS.md`): a small yellow board with black lettering in the style of mountain signs; Hindi above, English below; at the placement named. The two "plain" signs carry a rule the player is taught (uphill goes first; stop before the bend for a bus).

| ID | Hindi | English | Where | Tags |
|---|---|---|---|---|
| `SG.001` | मोड़ तुमसे बड़ा है। बड़ों का सम्मान करो। | The bend is older than you. Respect your elders. | hairpin entry | original |
| `SG.002` | यहाँ हॉर्न बजाओ। पहाड़ जवाब नहीं देगा, सामने वाली बस देगी। | Sound the horn here. The mountain won't answer; the bus ahead will. | blind bend | original |
| `SG.003` | घर इंतज़ार कर रहा है। मोड़ नहीं। | Home is waiting. The bend is not. | descent | original |
| `SG.004` | छोटा गियर, बड़ी उम्मीद। | Low gear, high hopes. | start of a climb | original |
| `SG.005` | ब्रेक और गुस्सा: दोनों गरम हों तो काम नहीं आते। | Brakes and tempers: neither is any use when hot. | start of a long descent | original |
| `SG.006` | धीरे चलो, आराम से चलो, घर पहुँचो। | Go slowly, go easy, get home. | village | original |
| `SG.007` | कोहरे को जल्दी नहीं है। तुम्हें क्यों? | The fog is in no hurry. Why are you? | fog-prone valley | original |
| `SG.008` | ओवरलोड सड़क का कर्ज़ है: सड़क ब्याज समेत वसूलती है। | Overload is a debt to the road: it collects with interest. | approach to a weighbridge or a steep climb | original, theme |
| `SG.009` | बारिश में सड़क अजनबी हो जाती है। धीरे-धीरे जान-पहचान करो। | In rain the road becomes a stranger. Get to know it slowly. | monsoon sections | original |
| `SG.010` | सूरज से दौड़ मत लगाओ। वो रोज़ उसी जगह डूबता है। | Don't race the sun. It sets in the same place every day. | evening approaches | original |
| `SG.011` | पहाड़ सब्र के आगे झुकता है, रफ़्तार के आगे नहीं। | The mountain bows to patience, never to speed. | pass or top of a climb | original |
| `SG.012` | ब्रेक जाँचो। वो भी तुम्हें जाँचते हैं। | Check your brakes. They are checking you. | before a descent | original |
| `SG.013` | रात सोने के लिए है, घाट के लिए नहीं। | Night is for sleeping, not for the ghat. | hill entry gates | original, theme |
| `SG.014` | ऊपर से पत्थर गिरते हैं, तुम रफ़्तार गिराओ। | Stones fall from above; you drop your speed. | landslide zone | original |
| `SG.015` | सड़क एक लेन की, दिल दो लेन का। | The road is one lane; the heart is two. | narrows | original |
| `SG.016` | ऐसे चलो कि पुल तुम्हें याद रखे, डरे नहीं। | Drive so the bridge remembers you kindly. | bridge | original |
| `SG.017` | चाय दो किलोमीटर आगे। धीरे चलो, अभी उबल रही है। | Tea is two kilometres ahead. Go slowly; it's still boiling. | before a dhaba | original |
| `SG.018` | आधी रात का रास्ता सुबह भी वहीं मिलेगा। | The road you want at midnight will be there in the morning. | night run warning | original, theme |
| `SG.019` | सामने से बस आए तो मोड़ से पहले रुको। | If a bus comes, stop before the bend. | hairpin entry (a plain safety sign) | original, plain |
| `SG.020` | चढ़ने वाले को पहले रास्ता दो। | Give the road first to the one going up. | narrows (a plain safety sign) | original, plain |

## Truck-art slogans for the painter (M17) and traffic trucks (10)

On the tail board of a painted truck (the decal sheets of `ASSET_ORDERS_2026-10-26.txt`); the ones tagged traditional are old sayings of Indian truck art (Wikipedia "Truck art in South Asia", trucksbuses.com); the others are original.

| ID | Hindi | English | Tags |
|---|---|---|---|
| `TA.001` | माँ की दुआ, गाड़ी चलती है | Mother's blessing keeps the truck rolling | original |
| `TA.002` | धीरे चलो, घर बुला रहा है | Go slowly, home is calling | original |
| `TA.003` | पहाड़ की शान | Pride of the hills | original |
| `TA.004` | सफ़र की साथी, चाय | Tea, companion of the road | original |
| `TA.005` | बुरी नज़र वाले, तेरा भी भला हो | To the one with the evil eye: may you be well too | twist_on_a_traditional_slogan |
| `TA.006` | फिर मिलेंगे, घाट पर | We'll meet again, on the ghat | original |
| `TA.007` | हॉर्न ओके प्लीज़ | Horn OK Please | traditional |
| `TA.008` | मोड़ मेरा, सब्र तेरा | The bend is mine, the patience is yours | original |
| `TA.009` | बाबा की किताब, बेटे का सफ़र | Father's book, son's journey | original, story |
| `TA.010` | रब राखा | God protect | traditional |

## Reactions to how the player drives (12)

| ID | Speaker | Trigger | Conditions | Hindi | English | Notes |
|---|---|---|---|---|---|---|
| `RX.001` | joshi | `job.ontime` id=any | stat:deliveries>=6 | समय से और सही-सलामत। यही चाहिए। | On time and in one piece. That's what we need. | variant of rx.ontime; cooldown 3600 s |
| `RX.002` | joshi | `job.ontime` id=any | stat:deliveries>=6 | आज का हिसाब साफ़ है। धन्यवाद। | Today's account is clean. Thank you. | variant of rx.ontime; cooldown 3600 s |
| `RX.003` | joshi | `job.ontime` id=any | stat:deliveries>=6 | वक़्त पर पहुँचे, और चेहरे पर थकान नहीं। अच्छा है। | On time, and no tiredness on the face. Good. | variant of rx.ontime; cooldown 3600 s |
| `RX.004` | joshi | `job.early` id=any | stat:deliveries>=6 | समय से पहले? पहाड़ में जल्दी का मतलब हमेशा अच्छा नहीं। पर आज ठीक है। | Before time? In the hills early isn't always good. But today it's fine. | cooldown 7200 s |
| `RX.005` | dinesh | `job.late` id=any | - | देर हुई? कोई बात नहीं। चाय भी ठंडी हो जाती है, ज़िंदगी नहीं। | Late? No matter. Tea goes cold; life doesn't. | cooldown 3600 s |
| `RX.006` | dinesh | `veh.impact` speed_kmh=20 | - | टक्कर हुई? पहले तू ठीक है न? फिर बुढ़िया। | A bump? First, are you all right? Then the old lady. | cooldown 1800 s |
| `RX.007` | joshi | `job.fine.charged` kind=speeding, rs=500 | - | चालान आया है। रफ़्तार की सीमा सोच-समझकर तय की गई है। | A fine has come. The speed limit was set with thought. | cooldown 3600 s |
| `RX.008` | dinesh | `stat.km_driven.reached` km=1000 | - | एक हज़ार किलोमीटर! तेरे बाबा ने पहले हज़ार में तीन टायर फोड़े थे। | A thousand kilometres! Your Baba burst three tyres in his first thousand. | once |
| `RX.009` | negi | `road.gate.hold` minutes=20 | flag:met_negi | सब्र अच्छी चीज़ है। कम लोगों में मिलती है। | Patience is a good thing. Few people have it. | cooldown 3600 s |
| `RX.010` | ustad | `stat.deliveries.reached` n=30 | flag:act1_done | तीस खेप। अब मुझे तेरे पीछे बैठने की ज़रूरत नहीं। | Thirty trips. I don't need to sit behind you any more. | once |
| `RX.011` | lohani | `job.damage.reported` fraction=0.5 | - | माल को नुक़सान पहुँचा है। अगली बार ढलान पर और धीरे। | The load was hurt. Next time slower on the descent. | cooldown 3600 s |
| `RX.012` | aama | `job.delivered` id=any | time:night, stat:deliveries>=10 | रात में पहुँचा? अब सो जा। सुबह बात करेंगे। | Reached at night? Now sleep. We'll talk in the morning. | cooldown 7200 s |

## Reply chips under Aama's messages (8)

The message is one of the pool messages (`SCRIPT_DIALOGUE.md`). Two or three chips, each a short phrase; one tap; Aama's answer appears as a new message. Ignoring the chips is always fine.

| Reply | Aama said | Chip | The player says | Aama answers |
|---|---|---|---|---|
| `RP.001` (`PL.aama.001`) | सुबह हो गई? चाय पी ली? / *Is it morning there? Have you had tea?* | a | पी ली, आमा। / *Had it, Aama.* | अच्छा। अब कुछ खा भी लेना। / *Good. Eat something too.* |
|  |  | b | अभी नहीं, काम पर हूँ। / *Not yet, I'm at work.* | अरे! रुककर पी ले। चाय नहीं भागती, काम भी नहीं। / *Oh! Stop and have it. Tea doesn't run away, and neither does work.* |
|  |  | c | आप कैसी हैं? / *How are you?* | मैं ठीक हूँ। मुझे तेरी फ़िक्र ज़्यादा है। / *I'm fine. I worry about you more.* |
| `RP.002` (`PL.aama.002`) | उठ गया? कुछ खा लेना, भूखे पेट मत चलाना। / *Up already? Eat something; don't drive hungry.* | a | खा लिया। / *Ate already.* | शाबाश। अब सँभलकर चलाना। / *Good boy. Now drive carefully.* |
|  |  | b | रास्ते में खाऊँगा। / *I'll eat on the way.* | चलाते हुए नहीं, रुककर खाना। / *Not while driving: stop and eat.* |
| `RP.003` (`PL.aama.010`) | यहाँ आज बारिश बहुत है। रुक जा कहीं। / *It's raining hard here today. Stop somewhere.* | a | रुक गया हूँ, आमा। / *I've stopped, Aama.* | ठीक किया। बारिश रुके तब चलना। / *Good. Move when the rain stops.* |
|  |  | b | धीरे चल रहा हूँ। / *Driving slowly.* | ठीक है। पर कहीं रुकने की जगह देखते रहना। / *All right. But keep looking for a place to stop.* |
|  |  | c | यहाँ तो धूप है! / *It's sunny here!* | किस्मत वाला है तू! यहाँ तो काले बादल घिर आए हैं। / *Lucky you! Here the dark clouds have gathered.* |
| `RP.004` (`PL.aama.020`) | यहाँ बर्फ़ पड़ी है। सड़क पर पाला होगा। सँभलकर। / *Snow has fallen here. There will be frost on the road. Be careful.* | a | चेन लगा ली है। / *I've fitted the chains.* | तेरे बाबा जैसा। भगवान तेरी रक्षा करे। / *Just like your Baba. God keep you.* |
|  |  | b | यहाँ बर्फ़ गिर रही है। / *It's snowing here.* | तो गरम चाय पी ले, और रुकना। / *Then have hot tea, and wait.* |
| `RP.005` (`PL.aama.030`) | इतनी रात तक? अब रुक जा। सुबह चलना। / *Still driving so late? Stop now. Go in the morning.* | a | ढाबे पर रुक रहा हूँ। / *I'm stopping at a dhaba.* | शाबाश। सुबह चलना। / *Good. Go in the morning.* |
|  |  | b | अस्पताल का माल है। / *It's a hospital load.* | तब ठीक है। पर आँख बंद मत होने देना। / *Then it's fine. But don't let your eyes close.* |
| `RP.006` (`PL.aama.040`) | पैसे पहुँचे। समिति वाला ख़ुश है। / *The money has reached. The society man is pleased.* | a | बस थोड़ा और, आमा। / *Just a little more, Aama.* | धीरे-धीरे। कर्ज़ भी चुकेगा, तू भी ठीक रहेगा। / *Slowly. The debt will be paid and you'll stay well.* |
|  |  | b | आपको कुछ चाहिए? / *Do you need anything?* | बस तू। और थोड़ा नमक, जब आएगा। / *Only you. And a little salt, when you come.* |
| `RP.007` (`PL.aama.050`) | आधा हो गया। बाबा देखते होंगे। / *Half is done. Baba must be watching.* | a | बाबा देख रहे होंगे। / *Baba must be watching.* | हाँ। मुझे भी ऐसा ही लगता है। / *Yes. I feel the same.* |
|  |  | b | आपकी मेहनत भी है। / *Your effort counts too.* | माँ की मेहनत गिनी नहीं जाती, बेटा। / *A mother's effort isn't counted, son.* |
| `RP.008` (`PL.aama.060`) | आज हरेला है। मैंने तेरे नाम का हरेला काटकर रखा है। आएगा तो सिर पर रखूँगी। / *It's Harela today. I've cut a bunch in your name. When you come I'll place it on your head.* | a | हरेला पर घर आऊँगा। / *I'll come home for Harela.* | आना। हरेला बो दिया है, रोज़ पानी दे रही हूँ। / *Do come. I've sown the Harela; I water it daily.* |
|  |  | b | मेरे लिए भी रखना। / *Keep some for me too.* | पूरी टोकरी तेरे लिए है। / *The whole basket is for you.* |

## The tea trail: the father's tea list (12 places)

Stopping at the place for a minute (`place.entered` then `veh.stopped` for 60 s) writes the note into the logbook page "The tea list" (an extra page, not one of the 80) and puts a tea ring on the world map. The notes are the father's voice in a lighter mood: he is not only a man of rules.

| ID | Place | Stall | The father wrote | Tags |
|---|---|---|---|---|
| `TS.001` | `kainchi_dhaba` | कैंची मोड़ चाय-ढाबा / Kainchi Mod Chai-Dhaba | कैंची: हीरा की चाय। अदरक कम, इलायची ज़्यादा। / *Kainchi: Hira's tea. Less ginger, more cardamom.* |  |
| `TS.002` | `bhowali_market` | भवाली चौराहा / Bhowali crossing | भवाली: चौराहे की कड़क चाय, साथ में पकौड़े। / *Bhowali: strong tea at the crossing, with pakoras.* |  |
| `TS.003` | `nainital_market` | नैनीताल की गली / A lane in Nainital | नैनीताल: झील के किनारे नहीं, गली में पी। सस्ती और बेहतर। / *Nainital: not by the lake; in a lane. Cheaper and better.* |  |
| `TS.004` | `almora_depot` | अल्मोड़ा बाज़ार / Almora bazaar | अल्मोड़ा: बाज़ार की चाय के साथ बाल मिठाई। / *Almora: bazaar tea with bal mithai.* | verified:bal_mithai_kumaon |
| `TS.005` | `ranikhet_stores` | रानीखेत छावनी के बाहर / Outside the Ranikhet cantonment | रानीखेत: छावनी के बाहर चाय, साथ में बिस्कुट। फ़ौजी भाइयों की भीड़। / *Ranikhet: tea outside the cantonment, with biscuits. A crowd of army brothers.* |  |
| `TS.006` | `bageshwar_depot` | बागेश्वर संगम / Bageshwar confluence | बागेश्वर: संगम के पास अदरक-तुलसी की चाय। / *Bageshwar: ginger and tulsi tea by the confluence.* |  |
| `TS.007` | `thal` | जगदीश की दुकान / Jagdish's shop | थल: जगदीश की चाय, पंचर लगने तक। / *Thal: Jagdish's tea, for as long as the puncture takes.* |  |
| `TS.008` | `munsiyari_depot` | हेमवती दीदी की बैठक / Hemwati Didi's front room | मुनस्यारी: हेमवती दीदी की चाय मुफ़्त, पर बैठना पड़ता है। / *Munsiyari: Hemwati didi's tea is free, but you must sit.* |  |
| `TS.009` | `dharchula_depot` | काली किनारे / By the Kali | धारचूला: काली के किनारे मीठी चाय। पुल के उस पार भी वही स्वाद। / *Dharchula: sweet tea by the Kali. The same taste on the other side of the bridge.* |  |
| `TS.010` | `pithoragarh_depot` | पिथौरागढ़ बाज़ार / Pithoragarh bazaar | पिथौरागढ़: सुबह की जलेबी के साथ चाय। / *Pithoragarh: morning jalebi with tea.* |  |
| `TS.011` | `kausani_depot` | कौसानी की ऊँचाई / Kausani heights | कौसानी: ऊँचाई की चाय, ठंडी हवा में सबसे मीठी। / *Kausani: tea at height, sweetest in the cold wind.* |  |
| `TS.012` | `mukteshwar_depot` | मुक्तेश्वर / Mukteshwar | मुक्तेश्वर: सर्दी में गरम चाय सबसे बड़ी नेमत। / *Mukteshwar: in winter, hot tea is the biggest blessing.* |  |

## Sources

Written for this package. The Border Roads Organisation's signs: thebetterindia.com "Ladakh road signs", shantitravel.com "Himank road signs in Ladakh" (Project Himank, 1985; the book "Peep Peep Don't Sleep"); truck art: Wikipedia "Truck art in South Asia", trucksbuses.com, outlooktraveller.com (lemon-and-chilli charms on mirrors, the evil-eye eye); village rules and animals: `HILL_TRAFFIC_BEHAVIOUR.md` rows 12, 13, 23, 27; bal mithai as a Kumaon sweet: outlooktraveller.com, thebetterindia.com. Everything marked `needs_check` needs a Kumaoni reader.
