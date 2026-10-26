# Indian fuel station: reference for the kit and the placement (2026-10-26)

Asked by the main chat (rule 11 of `ENGINEERING_RULES.md`: real numbers, checked against sources, written down). Web reading only (search and page text): no file was downloaded, no Fab pack was opened (none is in the project; the producer's Fab stations are reference only and are not used). **Honest limit:** the official layout drawings (oil company standard designs, PESO retail outlet layout tables, the MoRTH circular pages) could not be read: the MoRTH PDFs open as blank pages in the reading tool and the search snippets give only parts. Every number below carries a tag: **[S]** read in a source (URL below), **[O]** measured in our own OSM extract, **[E]** engineering judgement from general practice (not found in a source: to be replaced when the drawings are in hand), **[D]** a design decision of the game (a clearance or a grid we chose).

## 1. What a fuel station is (India)
- A retail outlet is a steel-framed canopy over raised concrete islands with dispensers, underground tanks under the forecourt (manholes in the slab), a sales room / office, and a boundary. The oil company's own standard design fixes canopy size, dispenser layout and clearances; the safety distances come from the Petroleum Rules 2002 (PESO) [S: BPCL annexure, constructionestimatorindia.com, Lok Sabha reply]. A cost template of a typical outlet: forecourt **36 x 30 m**, canopy **24 x 12 m**, **4 dispensers**, **3 underground tanks**, canopy clear height **5 m** [S: infralens.in BOQ; illustrative, not official]. Solar installers quote canopies of **18-24 m x 12-15 m** [S: heavengreenenergy.com].
- Clearance under a canopy: a building code gives **at least 13 ft 6 in = 4.115 m** for the drive-through area [S: California Building Code ch. 4 as reproduced on regulations.justia.com]. Indian trucks of the game reach 3.4 to 4.35 m, so **the kit uses 5.2 m under the canopy beam (highway variant 6.0 m)** [D]: the brief's 5 m minimum, and room for a truck with a roof load.
- Safety siting: new outlets keep **50 m** (hard minimum 30 m) from schools, hospitals of 10 beds and more, and designated residential areas, measured from the nearest fill point, dispenser or vent pipe; **3 m** all round to structures is quoted for the canopy / sales building [S: CPCB criteria of 7.1.2020 as cited by the National Green Tribunal filings; BPCL annexure; the 3 m text is garbled: treat as a hint] and **50 m** from water bodies [S]. Vent pipes: **3.6 m** minimum height in a comparable national rule [S: Tanzania approval order; Indian value not found: use 3.6 m [E]].

## 2. Highway siting, entry and exit (MoRTH / IRC:12)
- A fuel station must sit a minimum distance from an intersection (a median gap counts as one), measured between the tangent points of the side road curves and the station's access roads [S: IRC:12 as quoted on the search result of law.resource.org / MoRTH circular 2003]. MoRTH 2003 norms for National Highways: rural plain / rolling **1000 m** from intersections with NH / SH / MDR, **300 m** from rural roads of 3.5 m and more, **100 m** from narrower tracks; **hilly terrain 300 m and 100 m**; urban **300 m / 100 m**. A **deceleration lane of at least 70 m x 5.5 m** into the station and an **acceleration lane of at least 100 m** out of it; no toll plaza or check barrier within **1 km** [S: the same circular, quoted by the search tool; page not readable here]. A 2020 MoRTH circular refuses access closer than 300 m (rural) / 100 m (urban and mountain) to an intersection or median gap [S, same caveat].
- Facilities: drinking water and toilets open round the clock, with a board before the entry that says so [S: NHAI wayside amenity text quoted in search result]. NHAI plans separate "Truckers Blocks" at large amenities: truck and trailer parking, dormitory, washing and cooking areas, showers [S: NHAI WSA brochure listing]. The draft 2025 private-land policy asks that 60 % of the land stay open for parking and landscaping and that the franchisee builds its own acceleration / deceleration lanes [S: foxmandal.in, draft, may have changed].
- **For the game** (map scale 1:19 horizontally, real-size vehicles): the lane geometry of the station is real-size and the road is real-width, so the 70 m / 100 m lanes are drawn as a **wide apron with a taper of 20 m** on the highway variant [D] (the game roads are not built with separate decel lanes); the siting distances are NOT enforced on OSM positions (the real stations exist where they are).

## 3. Layout elements (real sizes in metres)
| Element | Size | Tag |
|---|---|---|
| Island (raised kerb), the dispensers stand on it | 1.2 m wide, kerb 0.18 m high, length 1.2 m per dispenser pair plus 0.5 m each end | [E] |
| Lane beside an island | cars 4.5 m, highway (trucks) 5.5 m | [E]; the 5.5 m matches the 5.5 m deceleration lane width [S] |
| Canopy bay (module along the islands) | 6.0 m per bay; 2 / 4 / 6 bays = 12 / 24 / 36 m; **4 bays = 24 x 12 m** | [S] for 24 x 12 with 4 dispensers; the 6 m grid [D] |
| Canopy span | 12 m (car variant), 15 m (highway variant) | [S] 12-15 m |
| Canopy columns | 0.45 m square at the four corners of every 12 m, clear of the lanes | [E] |
| Dispenser | 0.75 m wide x 0.45 m deep x 1.75 m high, hose on a boom, nozzle holster, display slot (blank texture: the UI writes the numbers) | [E]: forecourt dispensers; the self-contained bunded units found are 1.2 x 0.8 x 1.8 m and 1.28 x 1.28 x 1.93 m [S: kingfisherdirect.co.uk, rix.co.uk] |
| Hose / nozzle | hose reach 3.5 m, nozzle 0.4 m | [E] |
| Sales room / office with a shop window | 4 x 6 m, height 3.0 m, flat roof with a parapet | [E] |
| Toilet block | 3 x 6 m with two doors | [E]; open round the clock [S] |
| Air and water stand | pole 1.1 m with a hose reel and a gauge, a tap beside it | [E]; reviews confirm free air and water at highway pumps [S: IOCL locator reviews, unverified] |
| Price board (pylon at the road) | 1.6 m wide x 6.0 m tall, two faces, rows PETROL / DIESEL with a blank number slot, Hindi and English | [E] |
| Tank cover plates | 3 round cast-iron manholes 0.6 m on a 1.4 m square frame in the slab, a vent pipe 3.6 m high at the edge | [E]; the manhole count follows the 3 tanks of the template [S] |
| Bollards | 0.15 m round x 0.9 m, yellow / black | [E] |
| Lamp post | 7 m pole with a 0.8 m LED head | [E] |
| Truck apron (highway variant) | 12 m x 35 m beside the forecourt with 6 bays of 3.5 x 14 m at an angle of 90 degrees | [E] |
| Hill variant | one island, one bay each side, canopy 9 x 7 m, a roadside pylon, no apron; a single lane each way of 3.5 m | [E] |
Signage is Hindi and English (Devanagari text is rendered with the system's shaping, see `Docs/FUEL_STATION.md`). **Fictional brand** "Kumaon Fuel Point": deep teal, off-white and charcoal with a thin violet line; no real oil company name, logo, colour scheme or number (the common company colours are orange / blue, yellow / green, blue / red and red / white: none is used).

## 4. What OSM gives (our own extract, `Data/Raw/osm/uttarakhand/pois.json`)
- Tag `amenity=fuel` as a **node** (the mapper marks the centre of the station; areas are also allowed) with optional `brand`, `operator`, `fuel:*`, `hgv=yes`, `shop`, `toilets`, `compressed_air`, `capacity` [S: wiki.openstreetmap.org Tag:amenity=fuel]. In our extract every fuel element is a bare node with only `amenity=fuel` (no name or brand tags kept).
- **[O] 248 fuel nodes in the Uttarakhand extract; 199 of them fall inside the Kumaon map square** (game x, y within +-8128 m, geo origin 29.95 N / 79.30 E, 19 real metres per game metre horizontally). Their game coordinates are written by the placement stage (`fuel_stations.json`). Dense groups: the Dehradun / Rishikesh side (x -8000 to -5000), the Terai (x 4000 to 7800, y 5500 to 7200), the Nainital / Almora hills fewer.
- The road graph has a place kind `"fuel"` in its schema (`ROAD_GRAPH_SCHEMA.md`) but the built graph has none (0): the stations come from the OSM nodes, snapped to the nearest road at placement.

## 5. Sources (read 2026-10-26)
- infralens.in/boq/petrol-pump-civil-works; constructionestimatorindia.com/?p=17163 (structural design, OMC standard designs); heavengreenenergy.com/blog/solar-for-petrol-pump-hp-ioc (canopy sizes, PESO zones)
- bharatpetroleum.in/pdf/Annexure--2-WSA-RANIPET-LHS-sep-26-cf76e9.pdf (3 m, 50 m); greentribunal.gov.in (CPCB criteria 7.1.2020, 50 m / 30 m, 50 m water); eparlib.nic.in/bitstream/123456789/974035/1/AU64.pdf (PESO Rules 2002 govern the safety distances)
- morth.gov.in circular RSA 2003.09.25 "Fuel station" and morth.gov.in Guidlines-Norms-for-grant-of-permission... (intersection distances, 70 m / 100 m lanes; content as quoted by the search tool); law.resource.org IRC:12-2009
- regulations.justia.com (California Building Code 406.5: 13 ft 6 in canopy clearance); trucknetuk.com forum on canopy clearance (anecdotal)
- thebetterindia.com/117457 (Maharashtra: toilets, ATMs, restaurants at highway pumps); NHAI WSA brochure (evyatra.beeindia.gov.in); foxmandal.in (draft private-land WSA policy)
- wiki.openstreetmap.org/wiki/Tag:amenity%3Dfuel
- kingfisherdirect.co.uk, rix.co.uk (dispenser unit sizes, UK, not forecourt pumps)

## 6. Open (to replace [E] values when the drawings are in hand)
Oil company standard design drawing for a 4-dispenser outlet; PESO layout distances (dispenser to boundary, tank to building); the MoRTH circular tables read from the PDF itself; island and lane dimensions of a real highway pump measured from a satellite photo (no photo was used: the offline office laptop reads text only).
