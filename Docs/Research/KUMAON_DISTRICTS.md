# Kumaon Districts: Map-Building Data Sheet (all six districts)

Compiled 2026-10-18 for Himalayan Truck Sim (Unreal Engine 5.8). This sheet extends, and does not repeat, the Unity-project research:
`D:\HimalayanTruckSim\Docs\Research\ROAD_NETWORK_UTTARAKHAND.md` (nodes N_*, edges E001-E105), `LANDMARKS_KUMAON.md`, `FREIGHT_FLOWS_KUMAON.md` and `WORLD_ASSETS.md`.
New nodes and edges below continue the same id scheme (new edges start at E106), so they can be appended to the existing CSV.

## How to read this sheet

- **[V]** verified by the cited source. **[P]** partly verified. **UNVERIFIED** = regional knowledge, an OSM tag only, or a conflict between sources. Check before locking game data.
- **Real km** come from the public OSRM router over OpenStreetMap (router.project-osrm.org, OSM data of 2026), exactly as in the existing sheet. **Altitudes (`dem_m`)** are SRTM 30 m via api.opentopodata.org at the node coordinate. Edge climb, descent, max 1-km grade and hairpin count use the same method as the existing sheet (DEM sampled along the OSRM geometry; hairpin = 150 deg or more of turning within about 120 m). Grades over 10 % (marked ⚠) are usually DEM artefacts on gorge walls.
- **Map scale:** the six districts span 28.72-30.81 N and 78.72-81.05 E (OSM district relations), about **232 km N-S x 225 km E-W**. At 1:19 that is **about 12.2 x 11.8 km** of game world. Real km are still shown and paid.
- OSM district areas, road refs and lane tags were pulled with the Overpass API on 2026-10-18 (relations: Almora 374938, Bageshwar 374914, Champawat 374944, Nainital 7398838, Pithoragarh 374820, Udham Singh Nagar 374966).

---

## 1. The six districts

### 1.1 At a glance

| District | HQ | HQ lat, lon | HQ alt (DEM / published) | Area km² (Census 2011) | Pop. 2011 | Tehsils / blocks | Terrain band | Borders |
|---|---|---|---|---|---|---|---|---|
| Udham Singh Nagar (USN) | Rudrapur | 28.9707, 79.3973 | 213 m / — | 2,542 | 1,648,902 | 9 / 7 | Terai plains with a Bhabar strip on the north edge, 190-300 m | Nainital (N), Champawat (NE), Nepal (E), UP districts Bareilly, Rampur, Moradabad, Pilibhit, Bijnor (S, W) |
| Nainital | Nainital | 29.3905, 79.4609 | 2,057 / 2,084 m | 4,251 (Wikipedia infobox 3,860) | 954,605 | 9 / 8 | Bhabar foothills (Haldwani, Ramnagar, 250-450 m) + middle hills to about 2,600 m | Almora, Champawat (N), USN (S), Bijnor UP and Pauri (W) |
| Almora | Almora | 29.6017, 79.6633 | 1,620 / 1,642 m | 3,144 (infobox 3,082) | 622,506 | 14 / 11 | Middle hills, valleys 550-900 m (Ramganga, Kosi, Saryu), ridges to about 2,400 m (Binsar) | Bageshwar (N), Pithoragarh (E), Nainital (S), Chamoli and Pauri (W) |
| Bageshwar | Bageshwar | 29.8376, 79.7714 | 884 / 1,004 m | 2,241 (infobox 2,302) | 259,898 | 7 / 3 | Middle hills in the south (870-2,000 m), high Himalaya in the north (Pindari, Kafni, Sunderdhunga glaciers) | Chamoli (W, NW), Pithoragarh (NE, E), Almora (S) |
| Pithoragarh | Pithoragarh | 29.5859, 80.2152 | 1,617 / 1,514 m | 7,090 (infobox 7,110) | 483,439 | 12 / 8 | Middle hills (Kali gorge down to about 530 m at Jhulaghat) + high Himalaya (Panchachuli 6,904 m, passes over 5,000 m) | Tibet/China (N), Nepal (E), Chamoli, Bageshwar, Almora, Champawat |
| Champawat | Champawat | 29.3373, 80.0921 | 1,658 / 1,610 m | 1,766 (infobox 1,766) | 259,648 | 5 / 4 | Bhabar/Terai strip at Tanakpur-Banbasa (220-260 m) + middle hills (1,500-2,100 m), Kali gorge (Pancheshwar about 430 m) | Pithoragarh (N), Nepal (E), USN (S), Nainital (W), Almora (NW) |

Sources: district pages on Wikipedia ([USN](https://en.wikipedia.org/wiki/Udham_Singh_Nagar_district), [Nainital](https://en.wikipedia.org/wiki/Nainital_district), [Almora](https://en.wikipedia.org/wiki/Almora_district), [Bageshwar](https://en.wikipedia.org/wiki/Bageshwar_district), [Pithoragarh](https://en.wikipedia.org/wiki/Pithoragarh_district), [Champawat](https://en.wikipedia.org/wiki/Champawat_district)); population [census2011.co.in](https://www.census2011.co.in/census/state/districtlist/uttarakhand.html). Census areas [P]: the six figures plus the seven Garhwal districts add up exactly to the state total of 53,483 km². The six Kumaon districts total **21,034 km²**. The map team's OSM measurement (`Docs/KUMAON_MAP.md`) agrees within 3 % except Nainital and USN, whose OSM borders differ from the census ones.

Tehsil and block lists ([tehsils](https://en.wikipedia.org/wiki/List_of_tehsils_of_Uttarakhand), [blocks](https://en.wikipedia.org/wiki/List_of_community_development_blocks_of_Uttarakhand)) [P: sources disagree on new tehsils]:

| District | Tehsils | Development blocks |
|---|---|---|
| USN | Bajpur, Gadarpur, Jaspur, Kashipur, Khatima, Kichha, Nanakmatta, Rudrapur, Sitarganj | Bajpur, Gadarpur, Jaspur, Kashipur, Khatima, Rudrapur, Sitarganj |
| Nainital | Betalghat, Dhari, Haldwani, Kainchi Dham, Kaladhungi, Khansyun, Lalkuan, Nainital, Ramnagar (other lists add Kosya Kutauli) | Betalghat, Bhimtal, Dhari, Haldwani, Kotabagh, Okhalkanda, Ramgarh, Ramnagar |
| Almora | Almora, Bagwali Pokhar, Bhanoli, Bhikiyasain, Chaukhutia, Dwarahat, Jainti, Jalali, Lamgara, Machhor, Ranikhet, Salt (Sult), Someshwar, Syalde | Bhainsiyachhana, Bhikiyasain, Chaukhutia, Dhaula Devi, Dwarahat, Hawalbagh, Lamgara, Salt, Syalde, Takula, Tarikhet |
| Bageshwar | Bageshwar, Dugnakuri, Garur, Kanda, Kafligair, Kapkot, Shama | Bageshwar, Garur, Kapkot |
| Pithoragarh | Bangapani, Berinag, Devalthal, Dharchula, Didihat, Ganai Gangoli, Gangolihat, Kanalichhina, Munsiyari, Pithoragarh, Tejam, Thal | Berinag, Dharchula, Didihat, Gangolihat, Kanalichhina, Munakot, Munsiyari, Pithoragarh (Bin) |
| Champawat | Barakot, Champawat, Lohaghat, Pati, Purnagiri (sub-tehsils Pulla, Manch) | Barakot, Champawat, Lohaghat, Pati |

### 1.2 Vegetation by altitude (all of Kumaon; use real altitude, not game z)

| Band | Real altitude | What grows | Where the player sees it |
|---|---|---|---|
| Terai / Bhabar | 190-700 m | Sal (*Shorea robusta*) forest, 25-35 m canopy; khair-sissoo on river beds; tall grass (*Saccharum*, *Imperata*) where flood, fire or grazing open the forest; farm eucalyptus/poplar, sugarcane, wheat, paddy, mango/litchi orchards. Only small forest enclaves remain on the plains ([Upper Gangetic moist deciduous forests](https://en.wikipedia.org/wiki/Upper_Gangetic_Plains_moist_deciduous_forests)) | All of USN; Haldwani-Chorgalia, Kaladhungi-Ramnagar-Garjia forest roads; Tanakpur-Banbasa |
| Low valleys | 450-1,000 m | Sal and chir mixed, scrub, valley-bottom rice terraces, banana and mango near settlements (UNVERIFIED mix) | Kosi at Garampani, Ramganga at Bhikiyasain/Marchula, Saryu at Seraghat/Rameshwar, Kali at Jhulaghat/Pancheshwar |
| Chir pine | 1,000-2,000 m, mostly south-facing slopes | *Pinus roxburghii* open woodland over thick grass; fires keep the floor clear ([Himalayan subtropical pine forests](https://en.wikipedia.org/wiki/Himalayan_subtropical_pine_forests)); on Almora hill slopes chir dominates while banj oak holds the hill tops ([Joshi & Chandra, Almora](https://indianforester.co.in/index.php/indianforester/article/view/146911)) | Most ridge roads: Almora, Ranikhet, Takula, Champawat, Lohaghat, Gangolihat |
| Banj oak and rhododendron | 1,500-2,400 m, moist/north slopes and ridge tops | *Quercus leucotrichophora*, *Rhododendron arboreum* (red bloom Mar-Apr), kafal; deodar planted at temples (Jageshwar 1,870 m); Himalayan cypress in Nainital ([Western Himalayan broadleaf forests, 1,500-2,600 m](https://en.wikipedia.org/wiki/Western_Himalayan_broadleaf_forests)) | Nainital, Mukteshwar-Dhanachuli, Binsar, Abbott Mount, Chaukori, Didihat ridge |
| Moru/tilonj oak, deodar | 1,900-2,600 m | *Q. floribunda* and *Q. lanuginosa* (1,900-2,400 m), deodar, cypress ([overview](https://www.ebsco.com/research-starters/environmental-sciences/himalayan-broadleaf-forests)) | Dunagiri, Kalamuni approaches, Munsiyari |
| Kharsu oak, fir, birch (subalpine) | 2,400-3,500 m | *Q. semecarpifolia* (2,400-3,000 m), *Abies*, *Picea smithiana*, blue pine, *Betula utilis*, *Rhododendron campanulatum* ([subalpine conifer forests](https://en.wikipedia.org/wiki/Western_Himalayan_subalpine_conifer_forests)). Forest boundary near 3,100 m in the Saryu catchment ([Rawal & Pangtey 1994](https://www.bsmpsbooks.com/journal/1000/article/MTQ0MUwx)) | Lipulekh road above Budhi, Milam road, Kalamuni top |
| Alpine scrub and bugyal meadows | above about 3,300-3,500 m | Juniper, dwarf rhododendron, grass meadows (exact treeline UNVERIFIED per valley) | Garbyang-Gunji-Kalapani, Milam |
| Snow and rock | above about 3,500 m permanent snow; 3,000-3,500 m snow-bound 4-6 months ([Pithoragarh district](https://en.wikipedia.org/wiki/Pithoragarh_district)) | Bare scree, glaciers | Lipulekh (road top about 5,100 m DEM), Panchachuli, Nanda Devi skyline |

### 1.3 Udham Singh Nagar (Terai)

| Town | Node id | Lat | Lon | dem_m | Status | Notes |
|---|---|---|---|---|---|---|
| Rudrapur (HQ) | N_RUDRAPUR | 28.9707 | 79.3973 | 213 | existing | SIDCUL Pantnagar estate; NH9, NH109, NH309 meet |
| Pantnagar | N_PANTNAGAR | 29.0284 | 79.4832 | 237 | existing | Airport, university; Tata Motors (Ace), Bajaj Auto plants ([Outlook Business](https://www.outlookbusiness.com/specials/the-state-of-business_2013/the-edge-of-a-plank-1387)) |
| Kashipur | N_KASHIPUR | 29.2118 | 78.9617 | 236 | **new** | Paper and board mills, India Glycols ([CPCB list](https://www.cpcb.nic.in/upload/thrust-area/state/Uttrakhand.pdf)) |
| Jaspur | N_JASPUR | 29.2787 | 78.8277 | 245 | **new** | NH734 toward Dhampur/Najibabad (UP) |
| Bazpur (Bajpur) | N_BAZPUR | 29.1613 | 79.1539 | 237 | **new** | Co-operative sugar factory |
| Gadarpur | N_GADARPUR | 29.0424 | 79.2485 | 215 | **new** | Co-operative sugar mill |
| Dineshpur | N_DINESHPUR | 29.0496 | 79.3219 | 221 | **new** | SH5 Gadarpur-Matkota-Haldwani |
| Kichha | N_KICHHA | 28.9129 | 79.5197 | 207 | **new** | Sugar mill; NH9 bypass passes 1.5 km from the town |
| Sitarganj | N_SITARGANJ | 28.9277 | 79.7029 | 215 | existing | SIDCUL Sitarganj estate; NH30 starts here |
| Nanakmatta | N_NANAKMATTA | 28.9464 | 79.8134 | 210 | **new** | Gurdwara Nanakmatta Sahib, Nanak Sagar reservoir |
| Khatima | N_KHATIMA | 28.9197 | 79.9703 | 213 | existing | NH9 + NH731K to Pilibhit |

- **Rivers:** Kosi (from Ramnagar past Kashipur), Gaula (as it leaves Haldwani), Dhela, Baur, Kailash/Deoha (Nanak Sagar), Sharda on the Nepal edge (river list UNVERIFIED in detail; take courses from OSM).
- **Climate:** hot pre-monsoon, about 79 % of Uttarakhand rain falls Jun-Sep ([IMD-based study](https://link.springer.com/article/10.1007/s13201-017-0586-5)); river floods on the plains; winter fog on the plains (UNVERIFIED, common knowledge). No snow.
- **Freight:** SIDCUL FMCG and vehicles (Britannia, Nestle per FREIGHT sheet; Tata Ace and Bajaj motorcycles [V]; an Ashok Leyland truck/bus unit per a directory page, UNVERIFIED), paper from Kashipur mills, sugar and molasses from Kichha, Bazpur, Gadarpur, Sitarganj mills (Kashipur sugar mill listed as closed, [directory](https://www.anekantprakashan.com/sugar-factory/kashipur-sugar-mills-ltd-formerly-dhampur-sugar-kashipur-ltd-kashipur-uttarakhand/624)), wheat and paddy to mills, bagasse to the Lalkuan paper mill, Nepal trade via Banbasa. This is the multi-axle and tractor-trailer zone of the map.

### 1.4 Nainital (Bhabar + middle hills)

Existing nodes cover Haldwani, Kathgodam, Lalkuan, Ranibagh, Kaladhungi, Kotabagh, Ramnagar, Jeolikote, Bhimtal, Bhowali, Nainital, Kainchi Dham, Garampani, Khairna, Betalghat, Ramgarh, Mukteshwar, Dhanachuli. New:

| Town / point | Node id | Lat | Lon | dem_m | Notes |
|---|---|---|---|---|---|
| Chorgalia | N_CHORGALIA | 29.1256 | 79.6968 | 321 | SH40 forest road Haldwani-Sitarganj (km 23.6) |
| Garjia | N_GARJIA | 29.4789 | 79.1486 | 439 | Garjia Devi rock temple; NH309 meets SH62 |
| Okhalkanda (Talla) | N_OKHALKANDA | 29.3140 | 79.7392 | 1,522 | Block HQ, remote |
| Dhari | N_DHARI | 29.3922 | 79.6281 | 1,832 | On SH10; tehsil HQ site UNVERIFIED |
| Nathuakhan | N_NATHUAKHAN | 29.4747 | 79.6085 | 1,850 | SH62; Kainchi-mela diversion |
| Kakrighat / Suyalbari / Kwarab | N_KAKRIGHAT / N_SUYALBARI / N_KWARAB | 29.5437 / 29.5385 / 29.5485 | 79.5327 / 79.5640 / 79.6085 | 1,004 / 1,067 / 1,237 | Points on NH109 Khairna-Almora; OSM puts Kwarab inside Nainital district |
| Pangot, Khurpatal | N_PANGOT, N_KHURPATAL | 29.4241, 29.3717 | 79.4270, 79.4307 | 1,995, 1,620 | Optional (SH63; Kaladhungi road) |

- **Rivers:** Kosi, Gaula, Shipra, Dabka, Bhakra, Ladhiya headwaters near Okhalkanda.
- **Climate:** Nainital takes occasional snow; monsoon slides on Ranibagh-Bhimtal, Garampani-Kwarab and the Nainital Lower Mall (see existing sheet section 5); Dhanachuli-Motiyapathar on the Mukteshwar road clogs with snow ([PTI 2020](https://www.business-standard.com/article/pti-stories/bright-sunny-day-after-snowfall-rain-in-u-khand-no-respite-from-cold-wave-120010901019_1.html)).
- **Freight:** see FREIGHT sheet (Haldwani mandi, Lalkuan oil depot, dairy and paper mill, Gaula/Kosi river mining, Ramgarh-Mukteshwar fruit).

### 1.5 Almora (middle hills)

Existing nodes cover Almora, Kosi, Kasar Devi, Binsar, Takula, Lamgara, Artola, Jageshwar, Danya, Dhaulchhina, Seraghat, Ranikhet, Dwarahat, Chaukhutia, Someshwar, Bhatronjkhan, Bhikiyasain, Mohan, Mornaula. New:

| Town / point | Node id | Lat | Lon | dem_m | Notes |
|---|---|---|---|---|---|
| Marchula | N_MARCHULA | 29.6068 | 79.0933 | 568 | Ramganga bridge, Sult tehsil; NH309 meets SH32/SH52 |
| Manila | N_MANILA | 29.7315 | 79.2035 | 1,682 | SH52 ridge village |
| Jainal | N_JAINAL | 29.7331 | 79.2554 | 786 | SH52, 5 km from Bhikiyasain |
| Deghat | N_DEGHAT | 29.9006 | 79.2232 | 976 | SH52, Syalde block ("Salt/Deghat" area = Marchula-Manila-Jainal-Deghat) |
| Masi | N_MASI | 29.8183 | 79.2815 | 866 | Ramganga valley on SH12 |
| Jalali, Dunagiri | N_JALALI, N_DUNAGIRI | 29.7592, 29.8032 | 79.3378, 79.4504 | 1,041, 2,136 | Tehsil village; temple spur |
| Majkhali | N_MAJKHALI | 29.6782 | 79.5163 | 1,778 | NH109 viewpoint ridge |
| Barechhina | N_BARECHHINA | 29.6425 | 79.7470 | 1,427 | NH309B meets SH3 (km 16.1 from Almora) |
| Panuwanaula | N_PANUWANAULA | 29.6425 | 79.8116 | 1,961 | NH309B, snow-trap point (LPG trucks stuck Dec 2014, FREIGHT sheet) |
| Bhanoli | N_BHANOLI | 29.5720 | 79.8564 | 1,830 | SH57 north end (bazaar position UNVERIFIED) |
| Jainti | N_JAINTI | 29.4910 | 79.8356 | 1,332 | Tehsil; OSM area centroid, UNVERIFIED |

- **Rivers:** Kosi (Someshwar to Kwarab), Ramganga West (Chaukhutia-Masi-Bhikiyasain-Marchula), Saryu (east edge: Seraghat, Rameshwar), Suyal, Gagas, Panar.
- **Climate:** chir-pine forest fires Apr-Jun (smoke haze); 59 roads closed by slips on 3 Sep 2025 (existing sheet); occasional snow on the Binsar-Jageshwar-Panuwanaula ridge.
- **Freight:** NH309A 2-laning sites (cement, steel, aggregate), Almora dairy (Patal Devi), bal mithai parcels, army stores to Ranikhet (KRC), PDS and LPG up, potato/malta down.

### 1.6 Bageshwar (middle hills + high Himalaya)

Existing: Bageshwar, Kausani, Garur, Baijnath, Kapkot, Kanda. New:

| Town / point | Node id | Lat | Lon | dem_m | Notes |
|---|---|---|---|---|---|
| Kafligair | N_KAFLIGAIR | 29.7527 | 79.7453 | 1,239 | Tehsil on NH309A (km 8.0 from Takula) |
| Girechhina | N_GIRECHHINA | 29.8005 | 79.7051 | 1,720 | Pass on SH58 |
| Shama | N_SHAMA | 29.9745 | 80.0262 | 1,685 | Tehsil on SH39 (Kapkot-Shama-Tejam) |
| Song | N_SONG | 30.0353 | 79.9558 | 1,406 | Pindari/Sunderdhunga road head (road beyond UNVERIFIED) |
| Kotmanya | N_KOTMANYA | 29.8833 | 79.9692 | 1,305 | SH60 junction, coordinate from OSM way joint, name UNVERIFIED |

- **Rivers:** Saryu, Gomti (Baijnath-Bageshwar), Pungar, Pindar (to Gwaldam/Garhwal) ([Wikipedia](https://en.wikipedia.org/wiki/Bageshwar_district)).
- **Climate:** 21 roads blocked in one August 2026 spell ([Sunday Guardian](https://sundayguardianlive.com/india/uttarakhand-rain-alert-landslides-cut-off-several-regions-multiple-roads-closed-check-imd-forecast-263731/)); snow above about 2,000 m on the Kanda/Kalamuni side.
- **Freight:** **soapstone (talc) mining** around Kanda, Kapkot and Vijaypur, about 18 lakh t in five years; High Court blanket ban Feb 2025, legal leases allowed again by the Supreme Court in Nov 2025 ([Drishti](https://www.drishtiias.com/state-pcs-current-affairs/soapstone-mining-in-bageshwar)). Tippers on village roads, land-subsidence controversy. Good tipper-job hook.

### 1.7 Pithoragarh (middle hills + high Himalaya, Nepal and Tibet borders)

Existing: Pithoragarh, Ghat, Rameshwar jn, Gangolihat, Rai Agar, Berinag, Chaukori, Thal, Didihat, Ogla, Askot, Jauljibi, Dharchula, Madkot, Munsiyari, Kalamuni, Birthi, Tejam. New:

| Town / point | Node id | Lat | Lon | dem_m | Notes |
|---|---|---|---|---|---|
| Kanalichhina | N_KANALICHHINA | 29.6768 | 80.2716 | 1,626 | Block HQ on NH9 (km 24.8 from Pithoragarh) |
| Devalthal | N_DEVALTHAL | 29.6914 | 80.2102 | 1,324 | Tehsil |
| Jhulaghat | N_JHULAGHAT | 29.5725 | 80.3842 | 536 | Kali bridge to Baitadi (Nepal) |
| Naini Saini airport, Gurna Devi | N_NAINI_SAINI, N_GURNA | 29.5954, 29.5285 | 80.2374, 80.1590 | 1,506, 1,345 | Airstrip; drivers' shrine on NH9 (km 16.6 from Ghat) |
| Bangapani | N_BANGAPANI | 29.9583 | 80.3046 | 1,013 | Tehsil on NH109K (km 30.7 from Jauljibi) |
| Tawaghat | N_TAWAGHAT | 29.9615 | 80.5995 | 1,144 | Kali-Dhauliganga confluence; Lipulekh and Darma roads split |
| Sobla | N_SOBLA | 30.0663 | 80.5846 | 1,846 | Darma valley road |
| Budhi, Garbyang | N_BUDHI, N_GARBYANG | 30.1022, 30.1251 | 80.8279, 80.8575 | 2,752, 3,122 | Vyas valley (Inner Line) |
| Gunji | N_GUNJI | 30.1866 | 80.8508 | 3,215 | Customs post for Lipulekh trade; Adi Kailash road splits |
| Kalapani | N_KALAPANI | 30.2233 | 80.9122 | 3,594 | ITBP post; area claimed by Nepal |
| Lipulekh pass | N_LIPULEKH | 30.2329 | 81.0285 | 5,096 | Tibet border, about 5,200 m (17,060 ft, [PIB via CivilsDaily](https://www.civilsdaily.com/news/pib-kailash-mansarovar-yatra-route-from-dharchula-to-lipulekh/)) |
| Lilam, Milam | N_LILAM, N_MILAM | 30.1530, 30.4355 | 80.2473, 80.1504 | 1,756, 3,428 | BRO Munsiyari-Milam road (under construction) |

- **Rivers:** Kali/Mahakali (Nepal border), Gori Ganga, Dhauliganga (Darma), Kuti Yankti, Ramganga East (Thal, Tejam), Saryu (west edge), Saur valley.
- **Climate:** usually the most road closures in the state (16 of 91 statewide on 1 Aug 2026, FREIGHT sheet); Tanakpur-Tawaghat NH shut at Bagdihat (Askot-Jauljibi) in Aug 2026 ([Sunday Guardian](https://sundayguardianlive.com/india/uttarakhand-rain-alert-landslides-cut-off-several-regions-multiple-roads-closed-check-imd-forecast-263731/)); Lakhanpur slide on the Lipulekh road stranded about 300 people in June 2023 ([The Week](https://www.theweek.in/news/india/2023/06/01/uttarakhand-300-people-stranded-in-dharchula-and-gunji-as-landslide-cuts-off-major-road.amp.html)); Dharchula-Tawaghat slide during widening, Dec 2024 ([ETV Bharat](https://www.etvbharat.com/en/!state/video-of-landslide-in-pithoragarh-district-uttarakhand-highway-enn24122103940)); Kalamuni blocked by about 2 ft of snow ([Tribune 2013](https://www.tribuneindia.com/2013/20130119/dun.htm)).
- **Freight:** army and ITBP stores, PDS to high villages, Nepal trade at Jhulaghat/Jauljibi/Dharchula, **India-China trade via Lipulekh restarted in 2026 by vehicle for the first time** (customs at Gunji; 134 traders permitted, [Kathmandu Post](https://kathmandupost.com/national/2026/08/05/india-china-begin-trade-through-lipulekh-pass-despite-nepal-s-territorial-objections)); Kailash Mansarovar Yatra buses (10 batches of 50 via Lipulekh in 2026, same source). Ideal late-game permit jobs.

### 1.8 Champawat (Bhabar strip + middle hills)

Existing: Tanakpur, Banbasa, Champawat, Lohaghat, Devidhura. New:

| Town / point | Node id | Lat | Lon | dem_m | Notes |
|---|---|---|---|---|---|
| Sukhidhang turn | N_SUKHIDHANG | 29.1619 | 80.0973 | 1,131 | NH9 km 22.9 from Tanakpur (the hamlet itself is 1.7 km off at 29.1589, 80.1141) |
| Chalthi | N_CHALTHI | 29.1989 | 80.0862 | 659 | Ladhiya bridge, NH9 km 36.9 |
| Swala | N_SWALA | 29.2552 | 80.0588 | 1,130 | Landslide danger zone, NH9 km 53.9 |
| Thuligarh | N_THULIGARH | 29.1385 | 80.1782 | 348 | Purnagiri road head (13.6 km from Tanakpur; stair trek beyond) |
| Pati | N_PATI | 29.4077 | 79.9420 | 1,670 | Block HQ on SH10 (km 16.3 from Devidhura) |
| Barakot | N_BARAKOT | 29.4653 | 80.0725 | 1,553 | Block HQ on SH57 (13.5 km before Lohaghat) |
| Pancheshwar | N_PANCHESHWAR | 29.4438 | 80.2436 | 428 | Kali-Saryu confluence, SH10 east end, Nepal border |
| Manch | N_MANCH | 29.2630 | 80.1946 | 1,813 | SH64 toward Tamli (optional) |

- **Rivers:** Kali/Sharda (Nepal border, Tanakpur and Banbasa barrages), Ladhiya, Lohawati (UNVERIFIED), Saryu at Pancheshwar.
- **Climate:** Swala multi-day closures (existing sheet); Purnagiri fair Mar-Jun (pilgrim trucks and buses, LANDMARKS sheet).
- **Freight:** NH9 is the truckers' route to Pithoragarh; Tanakpur rail shed (all goods except POL); Sharda river mining; Nepal trade via Banbasa.

---

## 2. Road coverage audit

### 2.1 What OSM holds per district (Overpass, trunk/primary/secondary/tertiary, 2026-10-18)

| District | NH km | SH km | Other tertiary+ km | Notes |
|---|---|---|---|---|
| Almora | 309 | 558 | 1,457 | Densest SH net (SH3, 10, 12, 14, 32, 37, 52, 57, 58, 59) |
| Bageshwar | 223 | 136 | 456 | NH109K, NH309A, SH58, SH60 |
| Champawat | 165 | 285 | 483 | NH9, SH10, SH57, SH64 |
| Pithoragarh | 488 | 178 | 797 | NH9 incl. the road to Lipulekh, NH109K, NH309A, SH3, SH60 |
| Udham Singh Nagar | 374 | 144 | 1,169 | NH9, NH109, NH309, NH734, NH731K, NH30 |
| Nainital | 196 | 434 | 1,198 | NH109, NH309, SH5, 10, 13, 40, 41, 61, 62, 64 |

Ways that cross a district line are counted in both districts. Deduplicated for the whole extract: NH about 1,630 km, SH about 1,550 km, other about 5,330 km. Lane and surface tags are mostly missing (`lanes=?` on 50-100 % of SH length), so widths below come from codes and project reports, not OSM.

### 2.2 National highways in Kumaon

| NH | Route in Kumaon (real km) | Lanes / width | Ghats, hairpins, bridges | HGV notes, agency | Source |
|---|---|---|---|---|---|
| **NH9** (hill part = old NH125) | UP border - Rudrapur - Kichha - Sitarganj - Nanakmatta - Khatima - Banbasa - Tanakpur (≈ 93) - Champawat - Lohaghat - Ghat - Pithoragarh (148) - Kanalichhina - Ogla - Askot (51) - Jauljibi - Dharchula (41) - Tawaghat - Gunji - Lipulekh (112) | Plains: divided 4-lane in OSM with tolls near Kichha and Khatima; hills: all-weather 2-lane (Char Dham programme); Tawaghat-Lipulekh BRO, being widened | Tanakpur ghat (climb to 1,720 m), Swala slide zone, Chalthi (Ladhiya) bridge, Ghat (Ramganga), Kali gorge to Dharchula, 39 hairpins Kalapani-Lipulekh (DEM count) | Wikipedia ends NH9 at Askot; OSM tags it through to Lipulekh as "Kailash-Manasarovar Road". MoRTH calls Dharchula-Lipulekh an extension of Pithoragarh-Tawaghat-Ghatiabagarh. Inner Line beyond Dharchula | [Wikipedia NH9](https://en.wikipedia.org/wiki/National_Highway_9_(India)), [CivilsDaily/PIB](https://www.civilsdaily.com/news/pib-kailash-mansarovar-yatra-route-from-dharchula-to-lipulekh/) |
| **NH109** (old NH87) | Rudrapur - Pantnagar - Lalkuan - Haldwani - Kathgodam - Jeolikote/Bhimtal - Bhowali - Khairna - Almora - Ranikhet - Dwarahat - Chaukhutia - Mehalchauri - Gairsain - Karnaprayag; 284 km notified | 2-lane (81 % of OSM length tagged 2 lanes); Rampur-Kathgodam 4-laning (93 km, 2 packages, bypasses at Rampur, Bilaspur, Haldwani) awarded 2016, completion UNVERIFIED | Kathgodam ghat, Kainchi double hairpin, Khairna bridge (1895), Kwarab bridge, Mehalchauri Ramganga bridge (1963) | Kainchi-mela HGV ban 13-16 June; Nainital Mall bans | [NBM&CW award](https://www.nbmcw.com/news/nhai-awards-rs-1-336-cr-highway-projects.html), [Mehalchauri](https://en.wikipedia.org/wiki/Mehalchauri) |
| **NH109E** | Jeolikote - Bhowali (12.5 km OSM) | unknown | Bypass of Nainital | OSM tag only, UNVERIFIED | existing sheet |
| **NH109K** | Simli - Tharali - Gwaldam - Baijnath - Garur - Bageshwar - Kapkot - (Shama) - Tejam - Birthi - Kalamuni - Munsiyari - Madkot - Bangapani - Jauljibi; 230 km notified, 237 km tagged in Kumaon | Mostly single/intermediate lane; only 17 % tagged 2 lanes | Kalamuni top about 2,750 m, Birthi falls, Gori gorge | Converted from the 230 km Simli-Gwaldam-Bageshwar-Jauljibi SH in 2021 ([Daily Pioneer](https://www.dailypioneer.com/2021/state-editions/union-govt-notifies-a-new-national-highway-in-u---khand.html)) | [Wikipedia](https://en.wikipedia.org/wiki/National_Highway_109K_(India)) |
| **NH309** | Rudrapur - Gadarpur - Bazpur - Kashipur (62.6 via towns; new 70.5 km alignment Rudrapur bypass - Koladiya - Kashipur notified 2026) - Ramnagar (26.9) - Garjia - Mohan (21.4) - Marchula (14.4) - Pauri (toward Dhumakot and Bubakhal, alignment UNVERIFIED); 264 km total | 2-lane, 22 % tagged 4 lanes (plains) | Mohan-Marchula climb along the Corbett edge | Successor of old NH74, 121 and 119 per renumbering table (search snippet, [P]) | [Wikipedia NH309](https://en.wikipedia.org/wiki/National_Highway_309_(India)), gazette [271777](https://egazette.gov.in/WriteReadData/2026/271777.pdf) |
| **NH309A** | Almora - Kasar Devi - Takula - Kafligair - Bageshwar - Kanda - Chaukori - Berinag - Rai Agar - Gangolihat - Rameshwar - Ghat; 204 km tagged | Single lane today, 2-laning in packages: Kangarchina-Almora km 161.6-196.67 (₹316.7 cr, 2.5 yr), Bageshwar-Kangarchina km 129.6-161.6 (awarded 2024), Udiyari bend-Kanda km 73.66-103.25 (tender 2026) | Udiyari bend, Kanda climb (DEM 14.6 % ⚠), Gangolihat-Rameshwar descent (1,200 m) | Expect construction zones | [DMC tender result](https://dmc-education.com/2026/03/06/nh-309a-highway-project-tender-result-2026-kangarchina-to-almora-road-%e2%82%b9316-70-crore-project/), existing sheet |
| **NH309B** | Almora - Chitai - Barechhina - Panuwanaula - Artola - Danya - Panar - Rameshwar; 75.6 km tagged (Wikipedia gives 66 or 82) | 22 % tagged 1 lane | Panar/Saryu descent | | [Wikipedia](https://en.wikipedia.org/wiki/National_Highway_309B_(India)) |
| **NH734** | Kashipur - Jaspur - (UP: Dhampur - Nagina - Najibabad); 108 km, 51 km in USN | 2-lane, some 4-lane; Nagina-Kashipur 4-laning approved 2014, awarded 2016 (status UNVERIFIED) | Plains | | [Wikipedia (NH734)](https://en.wikipedia.org/wiki/National_Highway_74_(India)), [infrapppworld](https://www.infrapppworld.com/project/four-laning-of-the-nagina-kashipur-section-of-national-highway-74-road) |
| **NH30** | Starts at Sitarganj, to Pilibhit - Bareilly - Lucknow (5.9 km in USN) | 2-lane | Plains | | [Wikipedia NH9 junction list](https://en.wikipedia.org/wiki/National_Highway_9_(India)) |
| **NH731K** | Khatima - Majhola - Pilibhit - Bisalpur - Shahjahanpur, about 109 km (27 km in USN); replaces old SH4 Khatima-Majhola | 2-lane | Plains | | [Wikipedia](https://en.wikipedia.org/wiki/National_Highway_731K_(India)) |
| NH109D | Banbasa barrage road, 5.8 km | — | Sharda barrage | OSM tag only, no gazette found, UNVERIFIED | OSM |

### 2.3 State highways in Kumaon (Wikipedia numbering; OSM km where tagged)

| SH | Route (Wikipedia) | OSM km | Status / notes |
|---|---|---|---|
| SH3 | Almora - Barechhina - Dhaulchhina - Seraghat - Berinag - Thal - Didihat - Askot | 112 | Existing edges E064-E076 |
| SH4 | Khatima - Majhola | — | Now NH731K |
| SH5 | Gadarpur - Dineshpur - Matkota - Haldwani | 41 | **New E112-E113** |
| SH6 | Almora - Bageshwar | — | Now NH309A |
| SH7 | Pithoragarh - Jauljibi - Dharchula - Garbyang | — | Now NH9 (extension) |
| SH10 | Kathgodam - Bhimtal - Khutani - Padampuri - Dhanachuli - Shaharphatak - Mornaula - Devidhura - Lohaghat - Pancheshwar | 198 (50 % tagged 1 lane) | Existing E016-E032; **new** Lohaghat-Pancheshwar E209 |
| SH11 | Karnaprayag - Simli - Gwaldam - Bageshwar - Chaukori - Jauljibi | 12 | Mostly NH109K since 2021; Thal-Tejam still SH11 (E086) |
| SH12 | Bhatronjkhan - Ganai - Chaukhutia | 81 | Existing E038-E039 (Masi split) |
| SH13 | Nainital - Kaladhungi - Bazpur - Doraha | 26 | OSM tags Kaladhungi-Nainital as SH41 and Bazpur-Kaladhungi as SH13; **new E111** |
| SH14 | Khairna - Ranikhet - Ramnagar | 46 | Existing |
| SH32 | Marchula - Saraikhet - Baijro - Pokhra - Satpuli - Pauri | 72 | **New E153** (into Garhwal) |
| SH37 | Almora - Shaharfatak | 41 | Existing E033. OSM also tags UP's Kichha-Baheri road "SH37" (UP numbering, different road) |
| SH39 | Bageshwar - Kapkot - Shama - Tejam | — | Not tagged in OSM; **new E181-E182** (48.9 km vs 56.8 km on E085) |
| SH40 | Ramnagar - Kaladhungi - Haldwani - Kathgodam - Chorgallia - Sitarganj - Bijti | 94 | Existing E006, E007, E012 |
| SH41 | Nagla - Kichha | 79 (OSM inflates it, see SH13) | **New E116** |
| SH45 | Kashipur - Thakurdwara | — | **New E125** (map edge) |
| SH46 | Puranpur - Madhotanda | — | Mostly in UP; not needed |
| SH52 | Thalisain - Bungidhar - Deghat - Jainal - Manila - Dotiyal - Marchula | 102 | **New E154-E158** |
| SH57 | Lohaghat - Barakot - Simalkhet - Kaflikhan - Bhanoli | 78 | **New E172-E174** (80.2 km end to end) |
| SH58 | Bageshwar - Girechhina - Someshwar - Dwarahat - Ranikhet | 66 | Existing E053-E054 |
| SH59 | Suwakhan - Daudam - Chalanichhina | 15 | Optional link (existing sheet section 3) |
| SH60 | Dangoli - Sailani - ... - Kotmanya - Pankhu - Thal - Satshilling (OSM runs it on to Pithoragarh) | 174 | Existing E075; **new Bageshwar-Kotmanya-Thal E184-E185** |
| SH61 | Sardarnagar - Bazpur - Bailparao - Kotabagh - Kaladhungi | 21 | **New E121** |
| SH62 | Garjiya - Betalghat - Khairna - Suyalbari - Odakhan - Bataliya - Mukteshwar | 43 | Existing E024; **new E137, E142, E143** |
| SH63 | Bhowali - Nainital - Kilbury - Pangot | — | **New E148** (optional) |
| SH64 | Khutani - Bhowali - Dhanachuli - Patlot - Reetha Sahib - Minar - Dhunaghat - Champawat - Manch - Tamli | 208 (23 % tagged 1 lane) | **New E149-E150** |

Source: [List of state highways in Uttarakhand](https://en.wikipedia.org/wiki/List_of_state_highways_in_Uttarakhand) (lengths not given there). Major district roads worth modelling (OSM names): Jhulaghat Road (35 km), Kanda-Bans Patan Road (37 km), Kunjakharak Road (Nainital, 30 km), Haldwani bypass, Kaladhungi-Kotabagh road, Shaktifarm-Kichha and Shaktifarm-Sitarganj roads (USN).

### 2.4 Missing nodes

57 new nodes inside Kumaon plus 17 map-edge stubs (UP, Garhwal, Nepal) = **74 nodes**. The Kumaon ones are listed with altitude in sections 1.3-1.8. Map-edge stubs (centre points are approximate, UNVERIFIED to the bazaar):

| Node id | Place | Lat | Lon | dem_m | Role |
|---|---|---|---|---|---|
| N_MEHALCHAURI | Mehalchauri (Chamoli) | 29.9848 | 79.3216 | 1,292 | NH109 crossing into Garhwal (border about 5 km before) |
| N_BUNGIDHAR | Bungidhar (Pauri) | 29.9652 | 79.1700 | 1,427 | SH52 crossing |
| N_THALISAIN | Thalisain (Pauri) | 30.0203 | 79.0499 | 1,689 | SH52 end |
| N_SARAIKHET | Saraikhet (Pauri) | 29.7838 | 78.9747 | 2,059 | SH32 crossing |
| N_DHUMAKOT | Dhumakot (Pauri) | 29.7501 | 79.0157 | 1,817 | NH309 toward Bubakhal |
| N_KOTDWAR | Kotdwar (Pauri) | 29.7460 | 78.5201 | 394 | Garhwal gateway via UP |
| N_RAMPUR_UP, N_BILASPUR_UP, N_MORADABAD | Rampur, Bilaspur, Moradabad | 28.810 / 28.888 / 28.839 | 79.026 / 79.271 / 78.776 | 197 / 196 / 204 | NH9 to Delhi |
| N_THAKURDWARA | Thakurdwara | 29.192 | 78.861 | 228 | Kashipur-Moradabad road |
| N_BAHERI, N_BAREILLY | Baheri, Bareilly | 28.7781 / 28.367 | 79.5005 / 79.432 | 194 / 178 | Kichha-Bareilly |
| N_PILIBHIT, N_MAJHOLA | Pilibhit, Majhola | 28.636 / 28.8166 | 79.804 / 79.8852 | 188 / 198 | NH30, NH731K |
| N_AFZALGARH | Afzalgarh | 29.390 | 78.670 | 227 | Jaspur-Kalagarh/Najibabad |
| N_BHIMDATTA | Bhimdatta (Mahendranagar), Nepal | 28.9666 | 80.1785 | 218 | Across Banbasa barrage |
| N_KHALANGA_NP | Khalanga (Darchula), Nepal | 29.8436 | 80.5399 | 889 | Opposite Dharchula |

Still not geocoded (no OSM place found, add by hand if wanted): Padampuri (SH10), Patal Bhuvaneshwar spur, Baluakot (Kali bridge), Dugtu (Darma road end), Abbott Mount, Chaubatia, Ghatiabagar, Bubakhal.

### 2.5 Missing edges (new road segments)

Columns as in the existing sheet. `km` = OSRM real km. 67 computed; E200 failed (no road in OSM).

| id | From | To | km | Road | Class | alt range m | climb | descent | max 1-km % | hairpins | Notes |
|---|---|---|---|---|---|---|---|---|---|---|---|
| E106 | Rudrapur | Gadarpur | 16.8 | NH309 (old NH74) | P2 | 208–221 | 104 | 102 | 0.8 | 0 | |
| E107 | Gadarpur | Bazpur | 20.9 | NH309 | P2 | 213–235 | 117 | 98 | 0.7 | 0 | |
| E108 | Bazpur | Kashipur | 24.9 | NH309 | P2 | 220–240 | 123 | 120 | 1.1 | 0 | |
| E109 | Kashipur | Jaspur | 15.8 | NH734 | P2 | 229–248 | 79 | 73 | 0.9 | 0 | |
| E110 | Kashipur | Ramnagar | 26.9 | NH309 (old NH121) | P2 | 234–368 | 199 | 69 | 2.1 | 0 | |
| E111 | Bazpur | Kaladhungi | 25.9 | SH13 | P2 | 235–418 | 240 | 76 | 2.5 | 0 | |
| E112 | Gadarpur | Dineshpur | 7.7 | SH5 | P2 | 211–224 | 44 | 39 | 0.7 | 0 | |
| E113 | Dineshpur | Haldwani | 33.9 | SH5 via Matkota | P2 | 219–439 | 292 | 74 | 2.0 | 0 | Alternative Rudrapur-Haldwani |
| E116 | Kichha | Pantnagar | 16.4 | SH41 | P2 | 206–239 | 99 | 71 | 1.0 | 2 | |
| E121 | Bazpur | Kotabagh | 26.8 | SH61 | P2 | 235–476 | 304 | 63 | 4.0 | 0 | |
| E122 | Rudrapur | Bilaspur (UP) | 16.4 | NH9 | P4 | 192–219 | 97 | 116 | 1.1 | 0 | map edge |
| E123 | Bilaspur | Rampur | 26.3 | NH9 | P4 | 189–199 | 123 | 120 | 0.7 | 0 | map edge |
| E124 | Rampur | Moradabad | 29.5 | NH9 | P4 | 186–208 | 138 | 132 | 1.7 | 1 | map edge |
| E125 | Kashipur | Thakurdwara | 11.9 | SH45 / UP road | P2 | 225–242 | 70 | 79 | 1.2 | 0 | map edge |
| E126 | Thakurdwara | Moradabad | 46.5 | UP road | P2 | 190–231 | 132 | 157 | 1.8 | 0 | map edge |
| E127 | Kichha | Baheri | 16.5 | UP SH37 | P2 | 193–211 | 62 | 74 | 0.7 | 0 | map edge |
| E128 | Baheri | Bareilly | 47.7 | UP SH37 | P2 | 173–200 | 115 | 133 | 1.0 | 0 | map edge |
| E129 | Sitarganj | Pilibhit | 47.4 | NH30 | P2 | 182–217 | 118 | 147 | 1.6 | 0 | map edge |
| E130 | Pilibhit | Bareilly | 54.3 | NH30 | P4 | 173–198 | 149 | 159 | 1.2 | 0 | map edge |
| E131 | Khatima | Majhola | 14.4 | NH731K | P2 | 198–226 | 101 | 116 | 1.8 | 0 | map edge |
| E132 | Majhola | Pilibhit | 23.7 | NH731K | P2 | 186–212 | 117 | 127 | 1.4 | 0 | map edge |
| E133 | Jaspur | Afzalgarh | 22.1 | UP road | P2 | 233–253 | 86 | 97 | 1.1 | 0 | map edge |
| E134 | Banbasa | Bhimdatta (Nepal) | 13.3 | Sharda barrage road | P2 | 217–244 | 72 | 80 | 1.6 | 1 | Nepal crossing |
| E137 | Garjia | Betalghat | 54.8 | SH62 | H1 | 440–872 | 851 | 523 | 5.4 | 17 | Kosi valley link avoiding Ranikhet |
| E142 | Suyalbari | Nathuakhan | 27.8 | SH62 | H1 | 1078–1862 | 1044 | 287 | 10.7 ⚠ | 24 | |
| E143 | Nathuakhan | Mukteshwar | 15.6 | SH62 | H1 | 1828–2297 | 622 | 160 | 8.2 | 8 | |
| E144 | Ramgarh | Nathuakhan | 14.4 | State road | HI | 1458–2049 | 454 | 668 | 18.4 ⚠ | 13 | Kainchi-mela diversion link |
| E147 | Dhari | Okhalkanda | 29.8 | District road | H1 | 1547–2284 | 718 | 913 | 12.6 ⚠ | 20 | |
| E148 | Nainital | Pangot | 12.6 | SH63 | H1 | 1994–2361 | 426 | 533 | 12.6 ⚠ | 10 | optional |
| E149 | Dhanachuli | Champawat | 173.7 | SH64 | H1 | 932–2276 | 2657 | 3194 | 10.2 ⚠ | 125 | Very long single-lane ridge road |
| E150 | Champawat | Manch | 30.3 | SH64 | H1 | 1567–2145 | 900 | 744 | 8.8 | 24 | optional |
| E151 | Mohan | Marchula | 14.4 | NH309 | HI | 509–817 | 436 | 379 | 8.8 | 9 | |
| E152 | Marchula | Dhumakot | 40.7 | NH309 (alignment UNVERIFIED) | HI | 566–1828 | 1701 | 440 | 9.5 | 30 | into Pauri |
| E153 | Marchula | Saraikhet | 56.2 | SH32 | H1 | 566–2061 | 1747 | 258 | 7.6 | 30 | into Pauri |
| E154 | Marchula | Manila | 45.1 | SH52 via Dotiyal | H1 | 557–1934 | 1564 | 441 | 8.5 | 23 | |
| E155 | Manila | Jainal | 21.1 | SH52 | H1 | 795–1750 | 136 | 1030 | 8.8 | 6 | |
| E156 | Jainal | Deghat | 29.4 | SH52 | H1 | 795–995 | 499 | 327 | 7.3 | 21 | |
| E157 | Deghat | Bungidhar | 22.3 | SH52 | H1 | 967–1459 | 725 | 273 | 6.7 | 15 | Pauri border |
| E158 | Bungidhar | Thalisain | 43.7 | SH52 | H1 | 1405–2261 | 1035 | 762 | 8.5 | 28 | map edge |
| E159 | Bhikiyasain | Jainal | 5.2 | Local | H1 | 770–819 | 107 | 86 | 2.6 | 3 | |
| E162 | Masi | Deghat | 45.0 | District road | H1 | 792–993 | 560 | 460 | 8.5 | 23 | |
| E165 | Dwarahat | Dunagiri | 15.7 | Spur | H1 | 1452–2143 | 704 | 22 | 6.7 | 6 | dead end |
| E172 | Bhanoli | Danya | 9.0 | Local (junction UNVERIFIED) | H1 | 1669–1873 | 125 | 285 | 8.1 | 0 | Bhanoli-Artola is 9.6 |
| E173 | Bhanoli | Barakot | 66.7 | SH57 | H1 | 659–1830 | 1040 | 1317 | 9.1 | 33 | |
| E174 | Barakot | Lohaghat | 13.5 | SH57 | H1 | 1545–1820 | 426 | 300 | 8.3 | 5 | |
| E175 | Lamgara | Jainti | 29.9 | District road | H1 | 1136–1894 | 375 | 879 | 7.8 | 19 | road number UNVERIFIED |
| E176 | Dwarahat | Jalali | 25.6 | District road | H1 | 1005–1461 | 316 | 741 | 7.3 | 14 | optional |
| E181 | Kapkot | Shama | 18.2 | SH39 / NH109K | H1 | 1061–1683 | 810 | 190 | 15.0 ⚠ | 2 | |
| E182 | Shama | Tejam | 30.7 | SH39 / NH109K | H1 | 1028–2047 | 927 | 1566 | 22.8 ⚠ | 16 | Shama route 48.9 km vs E085 56.8 km |
| E183 | Kapkot | Song | 14.9 | Pindari road | H1 | 1061–1404 | 564 | 223 | 8.4 | 1 | dead end |
| E184 | Bageshwar | Kotmanya | 49.1 | SH60 | H1 | 872–1646 | 997 | 579 | 6.5 | 25 | |
| E185 | Kotmanya | Thal | 46.4 | SH60 | H1 | 837–2025 | 794 | 1254 | 11.1 ⚠ | 23 | direct Bageshwar-Thal (95.5) |
| E188 | Pithoragarh | Jhulaghat | 35.2 | Jhulaghat Road | H1 | 526–1617 | 241 | 1332 | 8.7 | 17 | Nepal crossing |
| E189 | Kanalichhina | Devalthal | 16.1 | District road | H1 | 1275–1677 | 256 | 582 | 6.5 | 10 | |
| E192 | Dharchula | Tawaghat | 18.7 | NH9 | HI | 890–1191 | 965 | 706 | 19.0 ⚠ | 3 | Kali gorge |
| E193 | Tawaghat | Budhi | 37.7 | Lipulekh road (BRO) | H1 | 1131–2698 | 2156 | 607 | 14.0 ⚠ | 8 | Inner Line, via Ghatiabagar/Lakhanpur |
| E194 | Budhi | Garbyang | 13.4 | Lipulekh road | H1 | 2698–3308 | 738 | 366 | 11.5 ⚠ | 29 | Inner Line |
| E195 | Garbyang | Gunji | 10.5 | Lipulekh road | H1 | 3005–3244 | 388 | 252 | 8.3 | 4 | Inner Line |
| E196 | Gunji | Kalapani | 9.8 | Lipulekh road | H1 | 3205–3593 | 454 | 67 | 7.9 | 0 | Inner Line, disputed area |
| E197 | Kalapani | Lipulekh pass | 21.8 | Lipulekh road | H1 | 3593–5096 | 1534 | 31 | 14.1 ⚠ | 39 | Inner Line |
| E198 | Tawaghat | Sobla | 17.7 | Darma road (BRO) | H1 | 1149–1848 | 939 | 240 | 10.1 ⚠ | 3 | continues to Dugtu |
| E199 | Munsiyari | Lilam | 21.9 | Munsiyari-Milam road (BRO) | H1 | 1557–2240 | 551 | 936 | 13.8 ⚠ | 17 | |
| E200 | Lilam | Milam | ≈43 (65 km Munsiyari-Milam reported) | BRO road, under construction | H1 | — | — | — | — | — | **No road in OSM**; target March 2026 ([Johar Valley](https://en.wikipedia.org/wiki/Johar_Valley), [NBM&CW](https://www.nbmcw.com/news/roads-highways/bro-expedites-munsiyari-milam-road-in-uttarakhand.html)), UNVERIFIED |
| E201 | Dharchula | Khalanga (Nepal) | 34.0 | detour; town bridge is for people | H1 | 689–925 | 510 | 524 | 6.0 | 4 | OSRM finds no motor bridge at Dharchula; new bridge under an India-Nepal MoU (status UNVERIFIED) |
| E206 | Tanakpur | Thuligarh | 13.6 | Purnagiri road | H1 | 260–373 | 170 | 80 | 4.4 | 0 | dead end; fair traffic |
| E209 | Lohaghat | Pancheshwar | 37.4 | SH10 | H1 | 484–1981 | 419 | 1614 | 9.4 | 19 | 1,500 m descent to the Kali |
| E210 | Kashipur | Kotdwar | 128.0 | UP roads via Afzalgarh | P2 | 221–393 | 246 | 91 | 1.6 | 0 | Garhwal via UP (map edge / off-map route) |

Validation: Dharchula-Lipulekh sums to 111.9 km. The official Ghatiabagar-Lipulekh length is 80 km and Ghatiabagar lies beyond Tawaghat (18.7 km from Dharchula), so the total is consistent [P]; the exact Ghatiabagar chainage is UNVERIFIED. SH57 end to end is 80.2 km (OSM tags 78.4 km).

### 2.6 Existing edges that need intermediate nodes (chainage on the existing OSRM line)

`off` = distance from the node coordinate to the existing route line; over about 300 m means the place sits beside the road (spur or bypass).

| Edge | From → To (km) | New node at km (off) |
|---|---|---|
| E008 | Rudrapur → Sitarganj (42.1) | Kichha 12.6 (1.5 km off: the NH9 bypass; through the town 14.4 + 30.7) |
| E009 | Sitarganj → Khatima (27.4) | Nanakmatta 11.3 (650 m) |
| E012 | Haldwani → Sitarganj (47.3) | Chorgalia 23.6 |
| E035 | Ramnagar → Mohan (21.4) | Garjia 10.5 |
| E022 | Khairna → Almora (34.2) | Kakrighat 10.5, Suyalbari 15.4, Kwarab 20.5 (450 m), so Kwarab is 13.7 km before Almora |
| E027 | Bhimtal → Dhanachuli (27.2) | Dhari 18.2 |
| E032 | Devidhura → Lohaghat (45.1) | Pati 16.3 |
| E039 | Bhikiyasain → Chaukhutia (31.1) | Masi 19.7 |
| E042 | Chaukhutia → Gairsain (33.2) | Mehalchauri 21.8 |
| E046 | Kosi → Ranikhet (32.7) | Majkhali 20.1 |
| E053 | Someshwar → Bageshwar (33.2) | Girechhina 14.3 (400 m) |
| E058 | Takula → Bageshwar (37.9) | Kafligair 8.0 |
| E059 / E064 | Almora → Artola (29.7) / Dhaulchhina (30.0) | Barechhina 16.1, Panuwanaula 26.2; Barechhina → Dhaulchhina 14.0 |
| E078 | Pithoragarh → Ogla (42.0) | Kanalichhina 24.8 |
| E082 | Jauljibi → Madkot (45.6) | Bangapani 30.7 |
| E090 | Ghat → Pithoragarh (28.9) | Gurna Devi 16.6 |
| E093 | Tanakpur → Champawat (73.8) | Sukhidhang turn 22.9, Chalthi 36.9, Swala 53.9 |

Nathuakhan is **not** on E026 (3.4 km off); it sits on SH62 and gets its own edges E142-E144.

### 2.7 Connectivity check (every HQ and every requested town)

All six HQs were already linked. With sections 2.5-2.6 every requested town has at least one edge:

| District | Towns now connected (new links in bold) |
|---|---|
| USN | Rudrapur, Pantnagar, Sitarganj, Khatima (existing); **Kashipur, Jaspur, Bazpur, Gadarpur, Kichha** |
| Nainital | Ramnagar, Kaladhungi, Bhimtal, Mukteshwar, Ramgarh, Betalghat (existing, Betalghat and Mukteshwar gain links); **Okhalkanda** |
| Almora | Ranikhet, Dwarahat, Chaukhutia, Bhikiyasain, Jageshwar, Dhaulchhina, Lamgara (existing); **Salt/Deghat (Marchula-Manila-Jainal-Deghat on SH52)** |
| Bageshwar | Kausani, Baijnath, Garur, Kapkot, Kanda (existing); **Shama, Kafligair, Song** |
| Pithoragarh | Didihat, Munsiyari, Dharchula, Gangolihat, Berinag, Thal, Jauljibi (existing); **Tawaghat, Gunji, Lipulekh, Jhulaghat** |
| Champawat | Lohaghat, Tanakpur, Devidhura (existing); **Purnagiri (Thuligarh), Pati, Pancheshwar** |

### 2.8 Corrections to the existing road sheet

1. **NH309** is confirmed as Rudrapur - Kashipur - Ramnagar - Mohan - Marchula - Pauri (264 km); the existing sheet tagged Ramnagar-Mohan "NH309 (OSM tag; unverified)".
2. **NH9 past Askot**: OSM and MoRTH treat Dharchula-Tawaghat-Lipulekh as the NH9 extension (old SH7). Model it as NH9 with BRO standards above Tawaghat.
3. **Kwarab** is 13.7 km before Almora (not 10-12) and on the Nainital side of the line in OSM.
4. **Kapkot-Tejam**: the SH39 line via Shama is 48.9 km; E085 (56.8 km) follows another OSM path. Check which is the notified NH109K.
5. **SH13 vs SH41**: Wikipedia SH13 = Nainital-Kaladhungi-Bazpur-Doraha and SH41 = Nagla-Kichha; OSM labels Haldwani-Kaladhungi-Nainital "SH41". Use Wikipedia numbers on signs.
6. **Old SH numbers now NH**: SH4 → NH731K, SH6 → NH309A, SH7 → NH9, most of SH11 → NH109K.
7. **SH57** runs Bhanoli-Barakot-Lohaghat (80 km, single lane in practice); **SH60** gives a direct Bageshwar-Thal road (95.5 km) not in the existing sheet.

---

## 3. Borders and surroundings (map edges)

### 3.1 Nepal (Kali/Mahakali/Sharda river border)

| Crossing | Kind | Facts for the game | Source |
|---|---|---|---|
| Banbasa - Bhimdatta (Mahendranagar), Sharda barrage | Main motorable border crossing; customs on the Nepal side about 5 km from Banbasa | Barrage bridge is "nearly hundred years old"; **4-wheelers stopped when the flow exceeds about 100,000 cusecs**, 2-wheelers and pedestrians above 200,000; closures for days in Aug-Sep 2026. Nearest other bridge about 15 km away at Tanakpur | [ekantipur Aug 2026](https://ekantipur.com/sudurpaschim-pradesh/2026/08/19/en/four-wheeler-traffic-banned-on-vanbasa-bridge-after-mahakali-river-flow-continues-to-decline-09-18.html), [Logistics Cluster](https://dlca.logcluster.org/fr/node/2033) |
| Tanakpur barrage | Barrage road | Alternative to Banbasa (vehicle use UNVERIFIED) | same |
| Jhulaghat (Pithoragarh - Baitadi) | Suspension bridge; a motorable bridge was planned (2014); a 2026 note calls it motorable (conflict, UNVERIFIED) | 35 km from Pithoragarh, about 530 m altitude | [ETV Bharat 2019](https://etvbharat.com/amp/english/state/uttarakhand/another-bridge-connecting-india-nepal-inaugurated/na20190802220540790) |
| Jauljibi, Baluakot, Dharchula and 7 smaller suspension bridges (Daura, Dwalisera, Tigdam Rongti Nala, Badu-Jumma, Malghatya Jaikot, Gasku-Mal, Sita Pul) | Mostly footbridges; 11 India-Nepal bridges in Pithoragarh after Feb 2023 | Jauljibi November trade fair; Dharchula motor bridge under an MoU | [Drishti 2023](https://www.drishtiias.com/state-pcs-current-affairs/two-international-suspension-bridges-built-on-kali-river-started) |
| Pancheshwar | River confluence, no bridge (proposed dam), UNVERIFIED | SH10 dead end at about 430 m | — |

**Kalapani-Lipulekh-Limpiyadhura** is claimed by Nepal (2020 map; formal protest again on 3 May 2026, [Kathmandu Post](https://kathmandupost.com/national/2026/08/05/india-china-begin-trade-through-lipulekh-pass-despite-nepal-s-territorial-objections)). India administers it. See section 5.4 for how to draw it.

### 3.2 Tibet (China)

| Pass | Height | Access | Source |
|---|---|---|---|
| Lipulekh | about 5,200 m (17,060 ft PIB; Wikipedia figures conflict 5,122-5,450) | Motorable since 8 May 2020 (80 km Ghatiabagar-Lipulekh, BRO Project Hirak); trade resumed 2026 by vehicle, Yatra batches | [CivilsDaily/PIB](https://www.civilsdaily.com/news/pib-kailash-mansarovar-yatra-route-from-dharchula-to-lipulekh/), [Kathmandu Post](https://kathmandupost.com/national/2026/08/05/india-china-begin-trade-through-lipulekh-pass-despite-nepal-s-territorial-objections) |
| Unta Dhura - Jayanti - Kungri Bingri (Milam route) | Kungri Bingri 5,564 m (Unta Dhura height UNVERIFIED) | Trek beyond Milam; BRO road to Milam under construction | [Pithoragarh district](https://en.wikipedia.org/wiki/Pithoragarh_district), [Johar Valley](https://en.wikipedia.org/wiki/Johar_Valley) |
| Lampiya Dhura, Mangsha Dhura, Nuwe Dhura, Lowe Dhura | 5,530, 5,630, 5,650, 5,562 m | Trek only (Kuti, Darma valleys) | [Pithoragarh district](https://en.wikipedia.org/wiki/Pithoragarh_district) |

### 3.3 Garhwal (Chamoli, Pauri) - road crossings

| Crossing | Road | From Kumaon side (real km) | Notes |
|---|---|---|---|
| Gwaldam | NH109K | Baijnath → Gwaldam 23.6 (E051) | Bageshwar/Chamoli divide at about 1,920 m |
| Mehalchauri | NH109 | Chaukhutia → Mehalchauri 21.8 | Ramganga bridge (1963), border about 5 km before Mehalchauri |
| Bungidhar | SH52 | Deghat → Bungidhar 22.3 | to Thalisain |
| Saraikhet | SH32 | Marchula → Saraikhet 56.2 | to Pokhra, Satpuli, Pauri |
| Dhumakot | NH309 | Marchula → Dhumakot 40.7 | toward Bubakhal (UNVERIFIED line) |
| Via UP plains | NH734 / UP roads | Kashipur → Kotdwar 128 | The Ramnagar-Kalagarh-Kotdwar forest road through Corbett is not a public through road (UNVERIFIED) |

No motor road links Bageshwar or Pithoragarh to Chamoli north of Gwaldam (treks only).

### 3.4 Uttar Pradesh plains entries

| Entry | Road | From | Real km to UP town |
|---|---|---|---|
| Bilaspur → Rampur → Moradabad (Delhi direction) | NH9 | Rudrapur | 16.4 / 42.7 / 72.2 |
| Thakurdwara → Moradabad | SH45 + UP road | Kashipur | 11.9 / 58.4 |
| Afzalgarh (→ Dhampur, Najibabad) | NH734 / UP road | Jaspur | 22.1 |
| Baheri → Bareilly | UP SH37 | Kichha | 16.5 / 64.2 |
| Pilibhit → Bareilly | NH30 | Sitarganj | 47.4 / 101.7 |
| Majhola → Pilibhit | NH731K | Khatima | 14.4 / 38.1 |

### 3.5 Snow peaks: bearing, distance and visibility

Bearing (true, degrees), distance (km), elevation angle of the summit above the horizontal (degrees), and whether the summit clears the terrain on SRTM 30 m with a 10 m observer height, earth curvature and refraction (k = 0.13). "no (n km)" = blocked by a ridge n km away; a town node in a hollow often fails while the ridge above it sees everything. Peak coordinates and heights from Wikipedia ([Nanda Devi](https://en.wikipedia.org/wiki/Nanda_Devi) 7,816 m; [Trishul I](https://en.wikipedia.org/wiki/Trishul_(mountain)) 7,120 m; [Nanda Kot](https://en.wikipedia.org/wiki/Nanda_Kot) 6,861 m; [Panchachuli II](https://en.wikipedia.org/wiki/Panchachuli) 6,904 m; [Chaukhamba I](https://en.wikipedia.org/wiki/Chaukhamba) 7,138 m; [Api](https://en.wikipedia.org/wiki/Api_(mountain)) 7,132 m, Nepal).

| Viewpoint (DEM m) | Nanda Devi | Trishul I | Nanda Kot | Panchachuli II | Chaukhamba I | Api (Nepal) |
|---|---|---|---|---|---|---|
| Nainital town (2,057) | 24° · 120 km · 2.3° yes | 16° · 107 km · 2.3° yes | 30° · 115 km · 1.9° no (1 km) | 45° · 131 km · 1.6° no (1 km) | 354° · 152 km · 1.3° yes | 64° · 158 km · 1.2° no (2 km) |
| Mukteshwar (2,292) | 17° · 105 km · 2.6° yes | 8° · 94 km · 2.6° yes | 24° · 99 km · 2.3° yes | 42° · 112 km · 1.9° yes | 347° · 146 km · 1.3° yes | 64° · 138 km · 1.5° yes |
| Dhanachuli (2,201) | 15° · 113 km · 2.4° yes | 6° · 102 km · 2.3° yes | 22° · 106 km · 2.1° yes | 39° · 117 km · 1.8° yes | 347° · 155 km · 1.2° yes | 61° · 140 km · 1.5° yes |
| Almora town (1,622) | 19° · 91 km · 3.5° no (3 km) | 8° · 80 km · 3.6° yes | 27° · 85 km · 3.2° no (3 km) | 47° · 100 km · 2.6° no (2 km) | 344° · 133 km · 1.9° yes | 70° · 130 km · 1.9° yes |
| Kasar Devi (1,932) | 20° · 87 km · 3.5° yes | 8° · 76 km · 3.6° yes | 29° · 81 km · 3.1° yes | 49° · 98 km · 2.5° yes | 344° · 128 km · 1.8° yes | 71° · 129 km · 1.8° yes |
| Binsar Zero Point (2,397) | 16° · 77 km · 3.7° yes | 2° · 67 km · 3.7° yes | 25° · 71 km · 3.3° yes | 49° · 86 km · 2.7° yes | 339° · 124 km · 1.7° yes | 74° · 118 km · 1.8° yes |
| Ranikhet (1,803) | 33° · 97 km · 3.2° yes | 24° · 82 km · 3.4° yes | 41° · 94 km · 2.7° yes | 56° · 115 km · 2.1° yes | 354° · 124 km · 2.0° yes | 74° · 151 km · 1.4° yes |
| Kausani (1,760) | 32° · 68 km · 4.8° yes | 19° · 54 km · 5.5° yes | 44° · 66 km · 4.2° yes | 63° · 90 km · 2.9° yes | 344° · 104 km · 2.6° yes | 82° · 130 km · 1.9° yes |
| Gwaldam (1,920) | 43° · 57 km · 5.7° no (42 km, Trishul massif) | 30° · 40 km · 7.3° yes | 57° · 57 km · 4.7° no (14 km) | 74° · 86 km · 3.0° no (1 km) | 342° · 87 km · 3.1° no (20 km) | 90° · 132 km · 1.8° no (1 km) |
| Chaukori (1,982) | 354° · 60 km · 5.3° yes | 335° · 58 km · 4.8° yes | 4° · 49 km · 5.4° yes | 42° · 56 km · 4.7° yes | 325° · 124 km · 1.9° no (55 km) | 78° · 89 km · 3.0° yes |
| Berinag (1,777) | 353° · 67 km · 4.9° yes | 336° · 65 km · 4.4° yes | 1° · 56 km · 4.9° yes | 36° · 61 km · 4.6° yes | 326° · 131 km · 1.8° yes | 73° · 88 km · 3.1° yes |
| Munsiyari town (2,278) | 324° · 43 km · 7.2° no (2 km) | 302° · 52 km · 5.1° no (2 km) | 326° · 29 km · 8.9° no (2 km) | 48° · 25 km · 10.4° yes | 310° · 118 km · 1.9° no (2 km) | 96° · 68 km · 3.8° no (20 km) |
| Kalamuni (2,746) | 330° · 44 km · 6.5° no (2 km) | 307° · 51 km · 4.7° no (2 km) | 335° · 30 km · 7.7° no (3 km) | 48° · 29 km · 7.9° yes | 312° · 118 km · 1.7° no (1 km) | 93° · 71 km · 3.3° no (26 km) |
| Pithoragarh, Chandak (1,916) | 346° · 88 km · 3.5° yes | 333° · 89 km · 3.0° yes | 351° · 76 km · 3.4° yes | 18° · 71 km · 3.7° yes | 326° · 154 km · 1.3° yes | 58° · 84 km · 3.2° yes |
| Didihat (1,670) | 337° · 69 km · 4.8° no (2 km) | 321° · 73 km · 4.0° no (2 km) | 342° · 56 km · 5.0° no (2 km) | 20° · 49 km · 5.9° yes | 319° · 140 km · 1.7° no (62 km) | 71° · 69 km · 4.2° yes |
| Lohaghat (1,682) | 354° · 109 km · 2.8° no (3 km) | 344° · 106 km · 2.5° no (3 km) | 359° · 98 km · 2.6° no (3 km) | 20° · 96 km · 2.7° no (1 km) | 333° · 168 km · 1.2° yes | 50° · 106 km · 2.5° no (1 km) |
| Champawat (1,658) | 354° · 116 km · 2.6° no (4 km) | 344° · 113 km · 2.3° no (2 km) | 359° · 105 km · 2.4° no (3 km) | 18° · 103 km · 2.5° yes | 334° · 175 km · 1.1° no (5 km) | 47° · 110 km · 2.4° yes |

Use for skybox and distant-mountain placement: from the central ridges (Mukteshwar, Binsar, Kausani, Chaukori, Pithoragarh) the whole range from Chaukhamba (NNW) to Api (ENE) is in view at 1-5° above the horizon; Panchachuli fills the view at 10° from Munsiyari. Peaks are mostly hidden by haze or cloud Apr-Sep (LANDMARKS sheet). Since the map compresses horizontal distance 1:19 but the skyline peaks sit off-map, keep their **real bearing and real elevation angle** rather than their compressed position.

---

## 4. Road engineering facts for building roads

Primary source: **IRC:52-2019, Recommendations about the Alignment Survey and Geometric Design of Hill Roads** (full text at [law.resource.org](https://law.resource.org/pub/in/bis/irc/irc.gov.in.052.2019.pdf)); clause numbers given. IRC:SP:48-1998 Hill Road Manual values are quoted via an Arunachal PWD project report ([sk_chapter-6.pdf](https://www.arunachalpwd.org/pdf/sk_chapter-6.pdf)).

### 4.1 Widths

| Item | Value | Source |
|---|---|---|
| Lane widths | Single lane 3.75 m, **intermediate lane 5.50 m**, double lane 7.0 m (7.5 m with raised kerbs), +3.5 m per extra lane | IRC:52 cl 2.15 |
| NH/SH two-lane roadway, mountainous/steep, open country | 7.0 m + 1.5 m shoulder hill side + 1.5 m valley side = **10.0 m**; built-up: 0.25 m + 1.5 m raised each side | IRC:52 Table 6.2 |
| Excluded from roadway | Valley-side parapet (usually 0.6 m), hill-side drain (usually 0.6 m) | IRC:52 Table 6.2 note 5 |
| Adjustments | +1.5 m on long snow-clearance roads; −0.8 m in hard rock or unstable cuts (add passing places) | notes 6, 7 |
| Border/strategic roads | Not less than two-lane carriageway with paved shoulders, like an NH | note 8 |
| Bridges | Clear width between kerbs at least 7.5 m for double lane | cl 6.2.4 |
| Older SP:48 practice | Two-lane NH formation 8.8 m (7.0 + 2 x 0.9 m); single-lane roadway 6.25 m (3.75 + shoulders) [P, secondary summary] | [infralens](https://infralens.in/code/IRC-77) |
| Char Dham-type all-weather NH | 10 m tarred double lane with paved shoulders upheld by the Supreme Court, Dec 2021 (12 m formation) after an interim 5.5 m order (2020) | [Down To Earth](https://www.downtoearth.org.in/environment/when-the-himalayas-lose-assessing-char-dham-pariyojana-judgment-80755), [LiveLaw](https://www.livelaw.in/amp/top-stories/sc-orders-to-keep-width-of-char-dham-highway-at-55-meters-as-per-2018-morth-circular-read-order-162676) |
| Right of way | NH/SH 24 m open, 20 m built-up (18 m exceptional); MDR 18/15; ODR 15/12; village road 9 m | IRC:52 Table 6.1 |
| Vertical clearance | 5.5 m over the whole roadway | cl 6.7.2.1 |
| Capacity (PCU/day, low / high curvature) | Single lane 1,600 / 1,400; intermediate 5,200 / 4,500; two-lane 7,000 / 5,000 | Table 6.3 |

Game mapping suggestion: P4 = 2 x 7.0 m + median; NH hill (H2) = 7.0 m + 1.5 m shoulders; HI = 5.5 m, no centre line; H1 = 3.75 m with passing places; parapet 0.6 m and drain 0.6 m outside. This differs from `KUMAON_MAP.md` (SH 5.5 m, ODR 3.75 m), which is fine for SH but note that many SH are single lane in OSM (SH10 50 %, SH64 23 % tagged 1 lane).

### 4.2 Speeds, curves, gradients

| Item | NH/SH | MDR | ODR | Village road | Source |
|---|---|---|---|---|---|
| Design speed, mountainous (ruling/min, km/h) | 50 / 40 | 40 / 30 | 30 / 25 | 25 / 20 | Table 6.4 |
| Design speed, steep | 40 / 30 | 30 / 20 | 25 / 20 | 25 / 20 | Table 6.4 |
| Min radius, mountainous, no snow (ruling/absolute m) | 80 / 50 | 50 / 30 | 30 / 20 | 20 / 14 | Table 6.8 |
| Min radius, mountainous, snow-bound | 90 / 60 | 60 / 33 | 33 / 23 | 23 / 15 | Table 6.8 |
| Min radius, steep, no snow / snow | 50 / 30; 60 / 33 | 30 / 14; 33 / 15 | 20 / 14; 23 / 15 | 20 / 14; 23 / 15 | Table 6.8 |

- **Gradients** (Table 6.12): mountainous terrain, and steep terrain above 3,000 m: ruling **5 %**, limiting **6 %**, exceptional **7 %**. Steep terrain up to 3,000 m: ruling **6 %**, limiting **7 %**, exceptional **8 %**. Exceptional grades only for stretches of 100 m or less, separated by at least 100 m of flatter grade (cl 6.9.1.6). Cumulative rise or fall over any 2 km: at most 100 m (mountainous) or 120 m (steep) (cl 6.9.1.7).
- **Grade compensation on curves** (cl 6.9.2): ease the grade by (30 + R)/R %, at most 75/R %; not needed below 4 %, and never ease below 4 %.
- **Escape ramps** are "desirable" about every 2 km on descents of 2 km or more (cl 6.9.1.8); climbing lanes on long grades (cl 6.9.1.9).
- **Widening on curves** (Table 6.10): two-lane: R up to 40 m +1.5 m, 41-60 m +1.2 m, 61-100 m +0.9 m, 101-300 m +0.6 m; single lane: R up to 20 m +0.9 m, 21-60 m +0.6 m. Put the widening on the inside of the curve.
- **Camber** (cl 6.4.2): high-type bituminous 1.7-2.0 %, thin bituminous 2.0-2.5 %, WBM/gravel 2.5-3 %, earth 3-4 %. On winding roads a one-way cross-fall toward the hill side is allowed (cl 6.4.1). Earth shoulders at least 3 %.
- **Passing places** on single-lane roads: **2-3 per km**, 3.75 m wide, 30 m long on the inner edge, 20 m on the far side (cl 6.11).

### 4.3 Hairpin bends (IRC:52 cl 6.10)

| Item | Value |
|---|---|
| Minimum design speed | 20 km/h |
| Minimum roadway width at the apex | NH/SH 11.5 m (double lane), 9.0 m (single lane); MDR/ODR 7.5 m; village road 6.5 m |
| **Minimum inner radius** | **14.0 m** (KUMAON_MAP.md uses 12 m; IRC says 14 m) |
| Minimum transition length | 15 m |
| Gradient through the bend | max 2.5 % (1 in 40), min 0.5 % (1 in 200) |
| Superelevation | 10 % |
| Spacing | at least **60 m** between successive hairpins |
| Drainage | cross drain 20 m before the bend; full roadway surfaced |

IRC:52 cl 5.1.4: avoid or minimise hairpins; put them on stable slopes, not in valleys. Real Kumaon NH ghats break these rules in places (Kainchi double bend).

### 4.4 Cut slopes, drains, walls

| Item | Value | Source |
|---|---|---|
| Cut slope, ordinary/heavy soil | 1 : 1 | SP:48 cl 7.4 via Arunachal PWD |
| Cut slope, soft/ordinary rock | about 1/4 : 1 to 1/2 : 1 (character garbled in source, UNVERIFIED) | same |
| Cut slope, hard rock | 80-90° | same |
| Hill-side drain | lined U/V drain at the cut toe, usually 0.6 m (0.6-1.0 m) | IRC:52 Table 6.2; [infralens](https://infralens.in/knowledge/irc-84-hill-road-design-guide) [P] |
| Retaining/breast walls | Random-rubble (dry or cement) up to about 3 m, gabion 2-6 m, RCC cantilever 3-8 m, reinforced earth 5-15 m; weep holes 1-1.5 m c/c [P, secondary] | infralens |
| Typical Kumaon look | dry-stone and mortared walls, gabions at slide zones, catch-water drains above cuts, JCB parked at known slide spots (LANDMARKS sheet section 13) | observational |

### 4.5 Barriers, parapets and markings

| Item | Value | Source |
|---|---|---|
| W-beam (metal beam) crash barrier | 3 mm W-beam rail, channel posts and spacers 75 x 150 x 5 mm, **posts 2 m c/c, rail 70 cm above ground**, hot-dip galvanised; thrie beam rail at 85 cm | MoRTH Specifications 5th rev. cl 811.3 ([law.resource.org](https://law.resource.org/pub/in/bis/irc/mort.250.2013.pdf)) |
| Concrete crash barrier | cl 811.2 (rigid barrier on structures and fills, 8-9 m end tapers) | same |
| Policy in Uttarakhand | Supreme Court committee (2018) told the state to put IRC barriers on vulnerable hill stretches; CM orders for barriers at 77 Char Dham spots (2022) and completion before the 2024 Yatra | [Transport dept 2018](https://transport.Uk.Gov.In/files/RoadSafetyDocs/RS_20.12.2018.pdf), [Drishti 2024](https://www.drishtiias.com/state-pcs-current-affairs/efforts-to-control-road-accidents) |
| Object markings | Obstruction **in** the carriageway: at least six black-and-yellow stripes at 45°, 300 mm wide. Objects **beside** the carriageway (culvert headwalls, abutments): black-and-white stripes at 45°. Poles: black-white horizontal bands to 1.25 m. **Guard stones, drums, trees: solid white** (trees to 1.25 m with a 300 mm black band) | IRC:35-2015 cl 14 ([law.resource.org](https://law.resource.org/pub/in/bis/irc/irc.gov.in.035.2015.pdf)) |
| Centre line | Not preferred where the paved width is under 5.5 m; yellow continuous line = no crossing | IRC:35-2015 cl 4.6.4, 2.6.2 |
| BRO parapets | Yellow-and-black painted blocks/walls with slogan boards on BRO roads (Pithoragarh border roads only); exact BRO painting rule not found, UNVERIFIED (photo observation) | LANDMARKS sheet |

### 4.6 Kilometre stones

| Road class | Top colour | Confidence |
|---|---|---|
| National highway | Yellow top, white body | [P] news explainer ([lexgratis](https://lexgratis.substack.com/p/why-colours-of-milestones-are-different)); IRC:8-1980 text not obtained |
| State highway | Green top | [P] same |
| District roads (MDR/ODR) | Blue or black top | [P] same (sources vary) |
| Rural / village roads (PMGSY) | **Orange** top ("top rounded portion painted in orange colour") | [V] IRC:SP:20-2002 ([law.resource.org](https://law.resource.org/pub/in/bis/irc/irc.gov.in.sp.020.2002.pdf)) |
| 200 m stones | Numerals 2, 4, 6, 8, 80 mm high, **black on white on all road classes**, same side as the km stones | [V] IRC:26-1967 |
| Sign-type distance posts | 250 mm white numerals on a 300 mm wide blue or green panel; hectometre, km and 5th-km posts | [V] MoRTH cl 805 |

---

## 5. Data sources and licences (commercial Steam game)

### 5.1 Elevation

| Dataset | Resolution | Licence | Credit to show | Notes |
|---|---|---|---|---|
| **SRTM 1"** (also via AWS Terrain Tiles / Tilezen "skadi") | 30 m | Public domain (NASA/NGA, USGS distributes); USGS asks for credit on redistribution, resale or publication | "SRTM data courtesy of the U.S. Geological Survey" | Tilezen's [attribution.md](https://github.com/tilezen/joerd/blob/master/docs/attribution.md) lists SRTM, GMTED2010, ETOPO1 credits; add all sources the tiles used. Surface model of 2000, smooths narrow gorges |
| NASADEM | 30 m | US Government work; NASA lists no licence ([data.gov](https://catalog.data.gov/dataset/nasadem-srtm-subswath-global-1-arc-second-v001-791ff)) | as SRTM | Reprocessed SRTM with fewer voids |
| **Copernicus DEM GLO-30** | 30 m | Free, worldwide, perpetual: reproduction, distribution, adaptation ([licence PDF](https://documentation.dataspace.copernicus.eu/APIs/SentinelHub/Data/DEM/resources/license/License-COPDEM-30.pdf), Art. 4-6) | Modified data: "produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved"; plus the sentence "The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-30"; do not imply endorsement | Newer (2011-2015) and usually sharper in steep terrain than SRTM (UNVERIFIED for Kumaon); a good upgrade path |
| ALOS AW3D30 v4.1 (JAXA) | 30 m | Free for commercial and non-commercial use under JAXA terms; registration needed ([JAXA](https://www.eorc.jaxa.jp/ALOS/en/dataset/aw3d30/aw3d30_e.htm)) | Exact credit wording UNVERIFIED (commonly "© JAXA"); read [earth.jaxa.jp/policy](https://earth.jaxa.jp/policy/en.html) | Alternative DSM |
| CartoDEM (ISRO Bhuvan) | 30 m | Licence terms for commercial reuse UNVERIFIED | — | Avoid until checked |

### 5.2 Roads, places, rivers: OpenStreetMap (ODbL)

- A rendered game world built from OSM is a **Produced Work**: credit must name OpenStreetMap and say the data is under ODbL; "© OpenStreetMap contributors" or "Map data from OpenStreetMap", linked or pointed to openstreetmap.org/copyright. A splash screen (long enough to read), the credits page or a menu are all acceptable for games; attribution is only needed where OSM data is actually used ([OSMF attribution guidelines](https://osmfoundation.org/wiki/Licence/Attribution_Guidelines)).
- If the game ships extracted OSM data as data (for example a road graph JSON, town list or GPS file built from OSM), that file is a **Derivative Database**: ODbL share-alike applies to it (offer it under ODbL and include the licence text or a link). Keeping shipped roads as hand-edited splines and meshes (produced work) and keeping the raw extract out of the build avoids that. Legal reading of the boundary is the publisher's call (UNVERIFIED legal advice).
- OSM refs and lanes are incomplete in Kumaon (section 2.1); always cross-check numbers against the Wikipedia/MoRTH lists above.

### 5.3 Boundaries and land cover

| Dataset | Licence | Use |
|---|---|---|
| OSM admin relations (districts) | ODbL, same credit as roads | Already used by the map pipeline |
| geoBoundaries ADM2 | CC BY 4.0 (check per-file metadata) ([atlas.co summary](https://atlas.co/data-sources/geo-boundaries/)) | Alternative district polygons; credit "geoBoundaries" |
| **GADM** | "Redistribution or commercial use is not allowed without prior permission" ([gadm.org](https://gadm.org/license.html)) | **Do not use** |
| ESA WorldCover 10 m, Sentinel-2 imagery | CC BY 4.0 / Copernicus free data (credit wording "Contains modified Copernicus Sentinel data [year]"; WorldCover credit text UNVERIFIED) | Forest/field masks for PCG vegetation bands |

### 5.4 India boundary note

India's 2021 geospatial guidelines let Indian entities create and publish maps freely, subject to a negative list ([JSA Law](https://jsalaw.com/?p=4559)). The **Kalapani-Lipulekh-Limpiyadhura** strip is disputed with Nepal, and India rejected Nepal's 2020 map ([The Week](https://www.theweek.in/news/india/2020/05/20/india-reacts-sharply-to-nepal-releasing-new-map.amp.html)). Safe options for the in-game map: show Indian administration (as roads, posts and permits do) without drawing a labelled international line through the disputed strip, or follow Survey of India lines for an Indian release. Get publisher legal review before release (UNVERIFIED legal position).

### 5.5 Suggested credits block

```
Map data from OpenStreetMap, © OpenStreetMap contributors, available under the Open Database License (openstreetmap.org/copyright).
Elevation: SRTM data courtesy of the U.S. Geological Survey (via AWS Terrain Tiles / Tilezen; GMTED2010 data courtesy of the U.S. Geological Survey).
[If Copernicus DEM is added] Produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved. The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-30.
Road distances and place names are based on real places; the world is compressed and not suitable for navigation.
```

---

## 6. Open items

1. Exact NH309 line beyond Marchula (Dhumakot/Bubakhal) and NH109K line Kapkot-Tejam (Shama or not).
2. Status of the Rampur-Kathgodam and Nagina-Kashipur 4-laning, and the Char Dham-standard width actually built on NH9 Tanakpur-Pithoragarh.
3. Munsiyari-Milam road completion (target March 2026) and the Dharchula motor bridge to Nepal.
4. Bazaar coordinates for Bhanoli, Jainti, Dhari, Kotmanya, Padampuri and the Patal Bhuvaneshwar spur.
5. Annual rainfall normals per district (IMD Dehradun publishes them; only seasonal figures were found).
6. Kilometre-stone colours for MDR/ODR from the IRC:8-1980 text itself.
