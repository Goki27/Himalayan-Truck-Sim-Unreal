# Landmark models to find (producer downloads, placed by script)

How it works: download a model that looks like the place (Fab / Sketchfab with a licence we may ship; never a
cracked copy), put it in Unreal and **rename its top folder to the `Folder` name below**. The map tools then place it at
the real spot (compressed 1:19, real heights x 1/10). One model can serve several places (a temple kit, a bazaar kit).
Sources: Unity `Docs/Research/LANDMARKS_KUMAON.md`, `Docs/Research/KUMAON_DISTRICTS.md`.

Priority: **A** = on a main truck route and famous (players will look for it), **B** = on a route, **C** = side trip.

## Nainital district
| P | Place | What it looks like (search words) | Folder |
|---|---|---|---|
| A | Kainchi Dham (Neem Karoli Baba ashram), NH109 | white and saffron Hindu temple-ashram complex on a river bend beside the highway, small footbridge, crowds on fair days ("hindu temple complex", "ashram", "indian temple") | `LM_KainchiDham` |
| A | Naini Lake + Mall Road + Naina Devi temple | lake town: colonial hill buildings, boat club, rowing boats, Naina Devi temple, Flats ground ("colonial hill station buildings", "boathouse", "rowing boat") | `LM_Nainital` |
| A | Kathgodam railway station | small terminus station, cream-red building, platform, train ("indian railway station", "train coach") | `LM_KathgodamStation` |
| A | Haldwani mandi | big fruit/vegetable wholesale market sheds, trucks loading ("market shed", "warehouse canopy") | `LM_HaldwaniMandi` |
| A | Khairna bridge + Garampani dhabas | steel truss bridge over the Kosi, row of roadside dhabas ("steel truss bridge", "roadside restaurant india") | `LM_KhairnaBridge`, `KIT_Dhaba` |
| B | Bhimtal lake (island), Naukuchiatal, Sattal | hill lakes with an island, boats, small jetties | `LM_HillLakes` |
| B | Hanuman Garhi temple | hilltop Hanuman temple, orange flags | `LM_HanumanGarhi` |
| B | Ghorakhal / Chitai Golu Devta temples | temples hung with thousands of bells | `LM_GoluDevta` |
| B | Gaula barrage and bridge (Kathgodam) | low river barrage with gates, concrete road bridge | `LM_GaulaBarrage` |
| B | Bhowali fruit mandi | junction town, fruit crates, small market | `LM_BhowaliMandi` |
| B | Garjia Devi temple (Ramnagar) | temple on a rock pillar in the middle of the Kosi river, steps up | `LM_GarjiaDevi` |
| C | Mukteshwar temple + Chauli ki Jali | stone temple on a cliff edge with a rock arch | `LM_Mukteshwar` |
| C | Corbett gate (Dhangarhi) | forest park gate with jeeps | `LM_CorbettGate` |

## Almora district
| P | Place | What it looks like | Folder |
|---|---|---|---|
| A | Almora bazaar (Lala Bazaar, Mall Road), Nanda Devi temple | old stone-paved bazaar street, wooden carved shop-houses, temple | `LM_AlmoraBazaar` |
| A | Jageshwar Dham | cluster of 100+ grey stone Nagara-style temples in a deodar forest ("ancient stone temple", "nagara temple") | `LM_Jageshwar` |
| B | Kasar Devi temple | small hilltop temple, views | `LM_KasarDevi` |
| B | Katarmal Sun Temple | ruined stone temple complex on a slope | `LM_Katarmal` |
| B | Ranikhet cantonment + Mall Road + church + Upat golf course | army town: barracks, colonial church, golf greens | `LM_Ranikhet` |
| C | Binsar sanctuary gate / Zero Point | forest gate, wooden watchtower | `LM_Binsar` |
| C | Dwarahat temples | old stone temple group | `LM_Dwarahat` |

## Bageshwar district
| P | Place | What it looks like | Folder |
|---|---|---|---|
| A | Bageshwar: Bagnath temple at the Saryu-Gomti confluence | stone temple with ghats at a river junction | `LM_Bagnath` |
| A | Baijnath temple group | stone temples beside a lake on the Gomti | `LM_Baijnath` |
| B | Kausani: Anasakti Ashram + tea estate | hilltop ashram building, tea bushes on slopes | `LM_Kausani`, `KIT_TeaGarden` |

## Pithoragarh district
| P | Place | What it looks like | Folder |
|---|---|---|---|
| A | Pithoragarh town + fort | hill town, old fort walls | `LM_Pithoragarh` |
| A | Dharchula: Kali river + bridge to Nepal | river town, suspension / steel bridge over a gorge, border post | `LM_DharchulaBridge`, `KIT_BorderPost` |
| A | Munsiyari + Panchachuli view | high mountain town, slate roofs | `LM_Munsiyari` |
| B | Birthi Falls | tall waterfall right beside the road | `LM_BirthiFalls` |
| B | Kalamuni top | small temple at a high pass, prayer bells | `LM_Kalamuni` |
| B | Patal Bhuvaneshwar | cave-temple entrance in a hillside | `LM_PatalBhuvaneshwar` |
| B | Haat Kalika (Gangolihat) | temple in a deodar grove | `LM_HaatKalika` |
| B | Chaukori viewpoint + tea gardens | hill resort, tea garden | `LM_Chaukori` |
| C | Jauljibi confluence + bridge | two rivers meeting, bridge | `LM_Jauljibi` |
| C | Gunji / Lipulekh road (Om Parvat, Adi Kailash) | high-altitude BRO road, army camp, customs post | `LM_Gunji` |

## Champawat district
| P | Place | What it looks like | Folder |
|---|---|---|---|
| A | Tanakpur + Sharda barrage, Banbasa barrage (Nepal crossing) | big river barrage with gates, border check post | `LM_SharadaBarrage` |
| A | Champawat: Baleshwar temple | carved stone temple | `LM_Baleshwar` |
| B | Purnagiri temple | hilltop temple with long steps, pilgrims | `LM_Purnagiri` |
| B | Lohaghat / Abbott Mount | hill town, old cottages, church | `LM_Lohaghat` |
| C | Devidhura Barahi temple | temple among big boulders | `LM_Devidhura` |

## Udham Singh Nagar district (plains)
| P | Place | What it looks like | Folder |
|---|---|---|---|
| A | Rudrapur SIDCUL industrial area | factories, warehouses, truck yards (the main freight hub) | `LM_SIDCUL` |
| A | Nanakmatta Sahib gurdwara | large white gurdwara with a reservoir | `LM_Nanakmatta` |
| B | Pantnagar university + airport | campus buildings, small airport | `LM_Pantnagar` |
| B | Kashipur | industrial town, sugar mills | `LM_Kashipur` |
| C | Atariya temple (Rudrapur) | plains temple | `LM_Atariya` |

## Kits used everywhere (biggest visual win: these repeat along every road)
| Kit | Search words | Folder |
|---|---|---|
| Kumaoni village houses | stone walls, slate roofs, wooden carved windows, 2 storeys ("himalayan house", "nepal village house", "stone house slate roof") | `KIT_KumaoniHouse` |
| Dhaba / tea stall | roadside restaurant, plastic chairs, tin roof, gas cylinders | `KIT_Dhaba` |
| Petrol pump (fictional brand) | Indian fuel station canopy, pumps | `KIT_PetrolPump` |
| Hill town bazaar | narrow shop fronts, signboards, shutters | `KIT_Bazaar` |
| Small roadside shrines | small temple, bells, red cloth | `KIT_Shrine` |
| Bailey / steel bridges | prefabricated steel bridge, BRO style | `KIT_BaileyBridge` |
| Terrace fields | stepped fields, stone walls | `KIT_Terraces` |
| Toll plaza / police check post | booths, barrier arm | `KIT_CheckPost` |
| Prayer flags / bells | strings of flags, bells (Munsiyari, Dharchula side) | `KIT_PrayerFlags` |
