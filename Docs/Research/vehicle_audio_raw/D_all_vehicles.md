# D: Real engine facts for all game vehicles (raw research)

Read 2026-10-27, web only (WebSearch / WebFetch). Every fact is tagged:

- **[source]** with its URL. "(page)" = the page itself was fetched and read; "(search)" = the figure came from the search engine's summary of that URL because the page itself could not be fetched (403/502/binary PDF). Treat "(search)" as one notch weaker.
- **[judgement]** = no source found; this is an engineering estimate. Never ship a judgement value as "sourced".

General caveat: Indian spec aggregators (trucksbuses.com, carwale, cardekho, 91wheels) copy brochure numbers and often disagree by a few hp or a few hundred rpm. Where two sources disagree, both are given.

Idle rpm is almost never published for Indian vehicles (it sits in workshop manuals, which are paywalled or binary PDFs). All idle values below are [judgement] unless tagged otherwise.

---

## 1. Magirus-Deutz 290 D 26 tipper ("Markhor"), Deutz F10L413 air-cooled V10

| Item | Value | Tag |
|---|---|---|
| Truck / engine pairing | M 290 D 26 K/L 6x4 three-axle, 26 t GVW, engine Deutz F10L413 direct-injection V10, 290 hp | [source] (search) https://curbsideclassic.com/blog/truck-stop-classics-1971-and-1975-magirus-deutz-eckhauber-6x6-square-lined-and-air-cooled |
| Family | FL 413: air-cooled DI V-engines, 6/8/10/12 cyl, 100-500 hp; "particular attention was paid to noise abatement" (ATZ 74(3), 1972) | [source] (page) https://trid.trb.org/View/138504 |
| Family | SAE 700028 "The FL 413 - A New Series of Deutz Air-Cooled, V-Type Diesel Engines" | [source] (search) https://papers.sae.org/publications/technical-papers/content/700028/ |
| V angle | 90 deg (stated for F8L413 V8, same family; museum object record, Ulm production from 1968) | [source] (search) https://nds.museum-digital.de/pdf/object/85476.pdf?lang=de |
| Bore x stroke, displacement | 125 x 130 mm, ~15.95 L for F10L413**F** (later "F" version). Another source gives 14.1 L for the original F10L413 (that would fit 120 x 125 mm) | [source] (search) https://www.plantandequipment.com/equipment-items/deutz-f10l413f-used ; 14.1 L figure via search summary of the curbsideclassic pages |
| Aspiration | NA ("F" = no turbo; "BF" prefix = turbo) | [judgement] from Deutz naming (F = Fahrzeug/air-cooled, B = turbo); confirm |
| Rated rpm | Not found for the 290 hp V10. Same-family V8 (232 D 30 FK, 229 bhp) rated **2,650 rpm** (1975); later 413F range "reduced the rated speed of the engines to **2,500 rpm**" (1978). Use 2,650 for the 1970s 290 D 26 | [source] (search) https://archive.commercialmotor.com/article/7th-november-1975/59/magirus-deutz ; https://archive.commercialmotor.com/article/6th-october-1978/31/new-maggies-take-their-bow ; mapping to the 290 D 26 = [judgement] |
| Firing order | **Not found** (needs Deutz 413 workshop manual) | — |
| Even / uneven firing | A V10 with a 5-throw crank (throws 72 deg apart) and shared crankpins on a 90 deg block fires **unevenly**, alternating 90 / 54 deg crank intervals (mean 72 deg). An even-firing 90 deg V10 needs split (offset) crankpins. Whether Deutz split the pins is unknown. Wikipedia only confirms the general case: Dodge Viper V10 is "a 90-degree engine with odd firing order" | [source] (page) https://en.wikipedia.org/wiki/V10_engine ; the 90/54 split for the Deutz = [judgement] |
| Deutz V10s existed for Magirus | "Deutz AG produced V10 diesel engines for Magirus-Deutz and Iveco trucks in 1960s-1980s" | [source] (page) https://en.wikipedia.org/wiki/V10_engine |
| Cooling fan | FL 413 family: thermostatically controlled fan, **oil-hydraulically driven** (fluid drive, not a fixed belt) | [source] (search) https://nds.museum-digital.de/pdf/object/85476.pdf?lang=de |
| Fan type | "integrated high-capacity **axial-flow** fan" (distributor text for F8L413FW) | [source] (search) https://www.mascus.es/construccion/motores-construccion/deutz-f8l413fw-engine/atds7pfp.html |
| Fan speed / blades | Not found. General air-cooled practice: fan "driven by the crankshaft and has the same or even higher RPMs" | [source] (page) https://www.kfz-tech.de/Engl/Geblaesekuehlung.htm ; blade count = not found |
| Fan noise research | Deutz SAE 900907 "Cooling Fans of Air-Cooled DEUTZ Diesel Engines and their Noise Generation" (abstract only: low noise was a design target) | [source] (page) https://saemobilus.sae.org/papers/cooling-fans-air-cooled-deutz-diesel-engines-noise-generation-900907 |
| **Sound** | Magirus-Deutz "drew attention to itself through the **circular-saw like noise** caused by its air-cooling" | [source] (page) https://www.kfz-tech.de/Engl/Geblaesekuehlung.htm |
| Idle | ~600-650 rpm | [judgement] |
| Gearbox | Not found for the 290 D 26 | — |
| Engine brake | Exhaust (butterfly) brake was standard German truck practice in the period; not confirmed for this model | [judgement] |

Sound design notes [judgement]: uneven 90/54 firing gives a lumpy V10 burble (2.5 order plus strong sub-harmonics); the fan adds a broadband + blade-pass tonal "saw" that rises with engine rpm (hydraulic drive, so with a short lag and thermostat-dependent level). No water-jacket damping, so mechanical clatter is louder than a water-cooled diesel.

---

## 2. Caterpillar CT680 day cab 6x4

| Item | Value | Tag |
|---|---|---|
| Standard engine | Cat CT13 = Navistar-built 13 L (12.4 L) inline-6, SCR; 410/430/475 hp, 1,450/1,550/1,700 lb-ft | [source] (page) https://concreteproducts.com/index.php/2016/02/05/caterpillar-rounds-out-class-8-truck-offering-with-heavy-haul-ct680/ |
| Rated / torque rpm | 475 hp at **1,700 rpm**, 1,750 lb-ft at **1,000 rpm**; test truck had an engine brake (maker not stated) | [source] (page) https://www.truckinginfo.com/articles/test-drive-caterpillar-ct680-tractor |
| CT13 base | "based on Navistar's MaxxForce 13" | [source] (search) https://www.trucknews.com/transportation/brake-for-cats/1003117586/ |
| Engine brake (MaxxForce 13 base) | "MaxxForce Engine Brake by Jacobs": **three-stage compression-release brake**, 415-470 brake hp at **1,900-2,100 rpm** | [source] (page) https://www.trucknews.com/mobile-and-it/mats-navistar-s-maxxforce-diesels-include-new-engine-brake-boost-power-options/1000365217 ; applying it to the CT13 = [judgement] (CT13 brake maker not confirmed) |
| 15 L option | CT15 (from C15 block) up to 550 hp / 1,850 lb-ft, optional engine brake >600 bhp (on CT660, 2012); a 15 L CT680 option was announced for "later this year" (2015) | [source] (search) https://www.truckinginfo.com/articles/cat-adds-ct15-to-ct660-engine-options ; https://www.ttnews.com/articles/caterpillar-adds-ct680-model-its-line-vocational-trucks |
| Cummins ISX15 in CT680 | **Not confirmed** by any source; Cummins supplied the SCR hardware. ISX15 itself: inline-6, 14.9 L, 430-620 hp, up to 2,050 lb-ft | [source] (page) https://en.wikipedia.org/wiki/Cummins_ISX |
| Governed rpm | Not found. A forum note says Cat C13 max ~2,100 rpm; brake peak band 1,900-2,100 fits that | [judgement] use 2,100 high idle / governed |
| Firing order | Inline-6: 1-5-3-6-2-4 (industry standard for I6 diesels) | [judgement] |
| Gearbox | Cat CX31 6-speed torque-converter automatic (standard), Eaton UltraShift Plus, manuals; road test tractor had Eaton Fuller **18-speed** manual | [source] (page) https://www.truckinginfo.com/articles/test-drive-caterpillar-ct680-tractor |
| Idle | ~600-700 rpm | [judgement] |
| **Sound** | Quiet cab, engine "growling just enough to be pleasurable" on grades; Jacobs-type compression brake = the classic staccato "Jake" bark | [source] (page) truckinginfo above; Jake character = [judgement] |

---

## 3. Bajaj RE auto-rickshaw

| Item | Value | Tag |
|---|---|---|
| Engine | 236.2 cc, single-cylinder, 4-stroke, air-cooled; petrol, CNG, LPG versions (diesel RE is a different engine) | [source] (page) https://bajajauto.com/three-wheelers/re/specifications (cc, power, torque); 4-stroke/air-cooled (search) https://trucksbuses.com/3-wheeler/passenger/bajaj-re-cng/specifications |
| Petrol | 7.6 kW @ **4,500 rpm**, 19.2 Nm @ 3,250 rpm | [source] (page) bajajauto.com above |
| CNG | 6.90 kW @ **4,750 rpm**, 16.18 Nm @ 3,000 rpm | [source] (page) bajajauto.com above |
| LPG | 7.42 kW @ 5,000 rpm, 17.65 Nm @ 3,500 rpm | [source] (page) bajajauto.com above |
| Diesel RE | 8.4 hp @ 3,000 rpm, 24 Nm @ 1,800 rpm | [source] (search) https://trucksbuses.com/3-wheeler/passenger/bajaj-re-diesel/specifications |
| Gearbox | 4-speed (4F+1R); wet multiplate clutch | [source] trucksbuses (search) above; clutch (page) bajajauto.com |
| Idle | ~1,200-1,400 rpm | [judgement] |
| Redline | ~5,500-6,000 rpm | [judgement] (peak power at 4,500-5,000) |
| **Sound** | Single-cylinder 4-stroke thump: firing frequency = rpm/120 Hz (idle ~10-12 Hz pulses), strong odd orders; air-cooled fins ring; CNG slightly softer | [judgement] |

---

## 4. Motorcycles

### 4a. Hero Splendor Plus (commuter)

| Item | Value | Tag |
|---|---|---|
| Engine | Air-cooled, 4-stroke single-cylinder OHC, 97.2 cc, bore x stroke 50.0 x 49.5 mm | [source] (page) https://www.heromotocorp.com/en-np/products/commuter/splendor-plus.html |
| Power | 6.15 kW (8.36 PS) @ **8,000 rpm** (Nepal page); Indian listings 7.91 bhp / 8.02 PS @ 8,000 | [source] (page) Hero NP above; (search) https://www.bikewale.com/hero-bikes/splendor-plus/ |
| Torque | 8.05 Nm @ 5,000 rpm (Hero) or 6,000 rpm (bikewale) | as above |
| Gearbox | 4-speed constant mesh | [source] (page) Hero NP above |
| Idle | ~1,400 rpm; i3S idle-stop shuts engine off when idling in neutral | idle = [judgement]; i3S (search) https://www.notice-facile.com/en/manual/887576/hero+splendor-ismart-110-2016 |
| Redline | ~9,000 rpm | [judgement] |

### 4b. Bajaj Pulsar 150 / NS200 (sport singles)

| Item | Value | Tag |
|---|---|---|
| Pulsar 150 | 149.5 cc single, air-cooled, 10.3 kW (14 PS) @ **8,500 rpm**, 13.25 Nm @ 6,500 rpm, 5-speed | [source] (search) https://www.bajajauto.com/bikes/pulsar/pulsar-150/specifications ; 5-speed/air-cooled (search) https://www.team-bhp.com/new-bikes/bajaj/pulsar-150/specifications/ |
| Pulsar NS200 | 199.5 cc single (liquid-cooled, triple-spark), 18 kW (24.5 PS) @ **9,750 rpm**, 18.74 Nm @ 8,000 rpm, 6-speed | power/torque (search) https://www.bajajauto.com/en-ec/bikes/pulsar-ns200 ; liquid-cooled + 6-speed = [judgement] (well known, not fetched) |
| Idle | ~1,300-1,500 rpm | [judgement] |
| Redline | 150: ~9,500; NS200: ~10,500 | [judgement] |
| **Sound** | Single-cylinder 4-stroke: one pulse per 2 revs. Splendor = soft muffled putter; Pulsar = sharper, louder bark | [judgement] |

---

## 5. Maruti Alto 800 (F8D) and Swift / WagonR K12

| Item | Value | Tag |
|---|---|---|
| F8D | 796 cc inline-3 petrol, SOHC 12-valve, NA, 47 PS @ **6,000 rpm**, 69 Nm @ 3,500 rpm | [source] (page) https://en.wikipedia.org/wiki/Suzuki_F_engine |
| F8D gearbox | 5-speed manual | [judgement] (all Alto 800 manuals; not fetched) |
| F8D redline | Wikipedia note gives 6,500-7,000 rpm as the range for 800-1,100 cc Suzuki F engines | [source] (page) Suzuki_F_engine above |
| F8D idle | Owner on Team-BHP: ~950-1,000 rpm on the old Maruti 800 tacho (anecdote); spec idle likely ~750-850 warm | anecdote (search) https://www.team-bhp.com/forum/modifications-accessories/6757-tachometers-post1120238.html ; spec = [judgement] |
| F8D firing order | 1-2-3 | [judgement] (standard I3) |
| K12M / K12N | 1,197 cc inline-4, 73 x 71.5 mm, 83-90 PS @ **6,000 rpm**, 108-113 Nm @ 4,000-4,400 rpm | [source] (page) https://en.wikipedia.org/wiki/Suzuki_K_engine |
| K12C (DualJet) | 1,242 cc, 90-91 PS @ 6,000, 120 Nm @ 4,400 | [source] (page) Suzuki_K_engine above |
| K family max speed | Infobox: "6200-8500 rpm" family-wide | [source] (page) Suzuki_K_engine above |
| K12 redline | ~6,200-6,500 rpm | [judgement] |
| K12 idle | ~700-800 rpm | [judgement] |
| Firing order (I4) | 1-3-4-2 | [judgement] (standard I4) |
| Gearbox | 5-speed manual (AMT option) | [judgement] |
| **Sound** | Alto I3: 1.5-order firing, gravelly, slightly uneven-sounding thrum; K12 I4: smooth 2nd-order buzz | [judgement] |

---

## 6. Mahindra Bolero (mHawk75) and Scorpio (2.2 mHawk)

| Item | Value | Tag |
|---|---|---|
| Bolero mHawk75 | 1,493 cc **3-cylinder** diesel, turbo, 75 bhp @ **3,600 rpm**, 210 Nm @ 1,600-2,200 rpm, 5-speed manual (Team-BHP wrongly lists 4 cyl) | [source] (search) https://www.smartprix.com/cars/mahindra-bolero-ppd1v8fup18x ; https://www.trucksbuses.com/scv/vans-and-maxi-cab/mahindra-bolero/specifications |
| Scorpio Classic 2.2 mHawk (Gen 2) | 2.2 L 4-cylinder turbo-diesel, all-aluminium, 130 bhp @ **3,750 rpm**, 300 Nm @ 1,600-2,800 rpm, 6-speed manual; 230 Nm at 1,000 rpm | [source] (search) https://svb1.cartoq.com/mahindra-cars/scorpio-classic/s ; https://www.rushlane.com/amp/2022-mahindra-scorpio-classic-officially-revealed-ahead-of-launch-12446165.html |
| Idle | ~750-800 rpm | [judgement] |
| Redline | ~4,200-4,500 rpm (diesel) | [judgement] |
| Firing order | Bolero I3: 1-2-3; Scorpio I4: 1-3-4-2 | [judgement] |
| **Sound** | Bolero I3 diesel: notably clattery, lumpy 1.5-order idle shake; Scorpio: deeper I4 diesel with audible turbo whistle | [judgement] |

---

## 7. MPVs: Toyota Innova (2GD-FTV) and Maruti Ertiga (K15)

| Item | Value | Tag |
|---|---|---|
| 2GD-FTV | 2,393 cc inline-4 common-rail diesel, 92 x 90 mm, CR 15.6:1, **variable-nozzle turbo** + intercooler | [source] (page) https://en.wikipedia.org/wiki/Toyota_GD_engine |
| Innova power/torque | 149 PS @ **3,400 rpm**; 343 Nm (MT) / 360 Nm @ 1,200-2,600 (AT). Indian listings: 343 Nm @ 1,400-2,800 | [source] (page) Toyota_GD_engine; (search) https://www.carDekho.com/toyota/innova-crysta/specs |
| Innova gearbox | 5-speed manual (current Crysta diesel); 6-speed AT earlier | [source] (search) https://www.spinny.com/cars/toyota/innova-crysta/specs-and-features |
| Ertiga K15C | 1,462 cc inline-4 petrol, 74 x 85 mm, NA, 103 PS @ **6,000 rpm**, 136.8 Nm @ 4,400 rpm, 5-speed MT / 6-speed AT | [source] (page) https://en.wikipedia.org/wiki/Suzuki_K_engine ; (search) https://www.carwale.com/maruti-suzuki-cars/ertiga/lxi-o/ |
| Idle | Innova ~750, Ertiga ~700-750 | [judgement] |
| Redline | Innova ~4,500; Ertiga ~6,200-6,500 | [judgement] |
| Firing order | 1-3-4-2 both | [judgement] |

---

## 8. Maruti Eeco and Force Traveller

| Item | Value | Tag |
|---|---|---|
| Eeco engine | 1,197 cc inline-4 petrol (K12N in current passenger Eeco), ~80 bhp @ **6,000 rpm**, 104.4 Nm @ 3,000 rpm; older/commercial G12B 1,196 cc 72-74 PS @ 6,000, 98 Nm @ 3,000. Front-mid engine under the seats | [source] (search) https://91wheels.com/cars/maruti/eeco/specifications ; https://www.trucksbuses.com/scv/pickups-and-mini-trucks/maruti-suzuki-eeco-cargo/specifications ; under-seat layout = [judgement] |
| Eeco gearbox | 5-speed manual | [judgement] |
| Force Traveller | FM 2.6 CR (Mercedes-derived) 2,596 cc diesel, turbo, BS VI: 85 kW (114 PS) @ **2,950 rpm**, 350 Nm @ 1,400-2,200 rpm; 5-speed (5F+1R) | [source] (search) https://en.wikipedia.org/wiki/Force_Traveller ; https://www.trucksbuses.com/scv/vans-and-maxi-cab/force-tempo-traveller-26/specifications |
| Older BS IV FM 2.6 (Trax) | 84 hp @ 3,200, 230 Nm | [source] (search) https://www.trucksbuses.com/scv/vans-and-maxi-cab/force-trax-cruiser-deluxe/specifications |
| Idle / redline | Eeco ~750 / ~6,000; Traveller ~700 / ~3,500-3,800 | [judgement] |
| **Sound** | Eeco: engine under the front seats, so loud in-cabin; Traveller: heavy 4-cyl diesel clatter | [judgement] |

---

## 9. Tata Ace (700 cc tempo)

| Item | Value | Tag |
|---|---|---|
| Engine | 702 cc **2-cylinder** diesel, NA, **indirect injection**, 16 hp @ **3,200 rpm**, 37.5 Nm @ 2,000 rpm (Ace HT / High Deck) | [source] (search) https://www.trucksbuses.com/scv/pickups-and-mini-trucks/tata-ace-ht/specifications |
| Ace Gold diesel | 20 PS / 45 Nm (4- or 5-speed, sources disagree) | [source] (search) https://91trucks.com/trucks/tata/ace-gold-diesel |
| Gearbox | 4-speed (4F+1R) synchro | [source] (search) Ace HT page above |
| Idle | ~800-900 rpm | [judgement] |
| Governed | ~3,400-3,600 rpm | [judgement] |
| Firing | Inline-2 with 360 deg crank = even firing every 360 deg (one pulse per rev); if 180 deg crank, uneven 180/540. Not published | [judgement] |
| **Sound** | Loud tinny 2-cyl diesel chug, strong 1st order shake at idle, IDI = softer knock than DI | [judgement] |

---

## 10. Old 2-axle lorries and hill buses

### 10a. Tata 1210 / LPT 1613 with Tata 697

| Item | Value | Tag |
|---|---|---|
| Tata 697 NA | Inline-6, built under licence from Mercedes-Benz **OM 352**, 5.755 L, 130 hp @ **2,400 rpm**, 416-430 Nm @ 1,400-1,700 rpm; Tata GBS-40 **5-speed** | [source] (page) https://en.wikipedia.org/wiki/Tata_LPT_613 |
| OM 352 base | 5.675 L I6, 97 x 128 mm, direct injection, inline (Bosch PES type) pump; **firing order 1-5-3-6-2-4**; Unimog rating 65 PS at 2,550 rpm | [source] (page) https://en.wikipedia.org/wiki/Mercedes-Benz_OM352_engine |
| Later LPT 1613 | 697 TCIC CRDi (turbo, intercooled), 5,675 cc, 136 hp @ 2,400, 490 Nm @ 1,400-1,800, 6-speed GBS 600 OD; **exhaust brake: Yes** | [source] (search) https://www.trucksbuses.com/trucks/cargo-truck/tata-lpt-1613-bsiv/specifications ; exhaust brake (search) https://www.trucksbuses.com/compare-trucks-tippers-tractor/tata-lpt-1613-vs-tata-1512-lpt |
| Idle | ~550-650 rpm | [judgement] |
| Governed | ~2,600-2,800 rpm (high idle above 2,400 rated) | [judgement] |

### 10b. Ashok Leyland Comet / hill buses

| Item | Value | Tag |
|---|---|---|
| Comet in India | Built by Ashok Motors / Ashok Leyland from 1951 into the 1990s | [source] (page) https://en.wikipedia.org/wiki/Leyland_Comet |
| Leyland engines | O.350 5.76 L, 100 hp @ **2,200 rpm** (1955 Mk III); later cross-flow 370 (6.1 L, 110 hp) and **400 (6.6 L, 125 hp)** (British data) | [source] (page) Leyland_Comet above |
| Indian Comet (1998-2006 catalogue) | 6,531 cc "AL 6.65", 79-86 kW | [source] (search) https://shop.rolling.hu/catalog/SCHAEFFLER/ashok-leyland-comet-co-1611 |
| AL400 | 6 cyl, ~6.5 L, 107.2 x 120.7 mm | [source] (search) https://www.lectura-specs.com/en/model/components/engines-ashok-leyland/al400-11688886 |
| ALU 400 rated rpm | Not found; ~2,400 rpm | [judgement] |
| Modern H-series (Cheetah/Viking buses) | 5,660 cc 6-cyl common-rail turbo, 200 hp @ 2,400 rpm, 700 Nm @ 1,200-1,900; 6-speed | [source] (search) https://www.trucksbuses.com/buses/inter-city/ashok-leyland-cheetah/specifications |
| Exhaust brake | Fitted on LPT 1613 per listing; for Comet not found. Exhaust brake = butterfly valve in exhaust after turbo, closes when driver lifts off | LPT [source] above; mechanism (search) https://dieselhub.com/performance/exhaust-brake.html ; Comet = [judgement] likely |
| Firing order | I6 1-5-3-6-2-4 | [judgement] for Leyland |
| **Sound** | NA I6 diesel: no turbo whistle, deep even 3rd-order hum, loud injection knock; exhaust brake = muffled "chuff"/hiss + rising backpressure drone, NOT a Jake bark | [judgement] |

---

## 11. City bus and Army truck

| Item | Value | Tag |
|---|---|---|
| Tata Starbus (LP 613 type) | Tata 697 TCIC 5.7 L 6-cyl DI diesel, 128 hp, 416 Nm, 6-speed (no rpm given) | [source] (search) https://www.truckdeal.com.ph/trucks/tata/starbus/lp-613/25-35-seater |
| Newer Starbus | 4SPCR 2,956 cc 4-cyl, 125 hp, 350 Nm, GB400 | [source] (search) https://www.trucksbuses.com/buses/staff-tourist/tata-starbus-ultra-lpo-7-5-34-seater/specifications |
| AL JanBus | 235 hp turbocharged BS IV **CNG** MPFI engine, LEYMATIC AMT | [source] (search) https://www.motorindiaonline.in/ashok-leyland-premieres-janbus-37-tonne-truck/ |
| Stallion Mk III | Ashok Leyland W06DT (Hino-derived) 6-cyl turbo DI, 5.759 L, 160 PS @ **2,400 rpm**, 50.5 kgm @ 1,600; 6-speed + 2-range transfer | [source] (page) https://truck-encyclopedia.com/modern/india/ashok-leyland-stallion.php |
| Stallion 4x4 Mk IV | 6-cyl water-cooled turbo, inline pump, 180 hp, 670 Nm, 6-speed manual | [source] (page) https://www.ashokleyland.com/in/defence/logistics/stallion-4x4-mk-iv/specification |
| Idle / governed | ~600 / ~2,600-2,800 | [judgement] |
| **Sound** | Inline-pump turbo diesel I6: hard mechanical clatter, turbo whistle; bus adds air-brake hiss and door air | [judgement] |

---

## 12. Medium truck: Tata LPT 1109 / Eicher Pro 1110

| Item | Value | Tag |
|---|---|---|
| Tata 497 TCIC | 3,783 cc 4-cyl turbo-intercooled diesel, ~123 hp @ **2,400 rpm**, 400 Nm @ 1,300-1,500 (1,600); GBS 40 5-speed (older) / GBS 550 6-speed (HEx2) | [source] (search) https://www.trucksbuses.com/trucks/cargo-truck/tata-lpt-1109-ex/specifications |
| Eicher E494 | 3,760 cc 4-cyl 4-valve CRS + EGR, 135 hp @ **2,600 rpm**, 490 Nm @ 1,400-1,800; 7-speed 5M72N (cargo) / 5-speed (tipper) | [source] (search) https://www.trucksbuses.com/trucks/cargo-truck/eicher-pro-1110-bsiv/specifications |
| Eicher turbo | Not explicitly stated in listing; 135 hp from 3.76 L implies turbo | [judgement] |
| Exhaust brake | Not found for either | — |
| Idle / governed | ~650 / ~2,800-3,000 | [judgement] |
| Firing order | 1-3-4-2 | [judgement] |

---

## 13. Tandem road roller (India)

| Item | Value | Tag |
|---|---|---|
| Case 752EX tandem (made at Pithampur, launched EXCON 2017) | FPT 3.9 L **4-cylinder**, mechanical injection, internal EGR, 76 hp @ **2,200 rpm**, 332 Nm @ 1,300 rpm | [source] (search) https://commercialvehicle.in/case-delivers-5000th-vibratory-tandem-compactor/ |
| Dynapac CC425 tandem | Kirloskar **4R1040TC** (4-cyl, turbo, intercooled), 76 hp @ **2,200 rpm** | [source] (search) https://www.ritchiespecs.com/model/dynapac-cc425-vibratory-smooth-drum-roller |
| Larger Dynapac | Kirloskar 4R1040TA3, 105 hp @ 2,200 rpm | [source] (search) https://www.directindustry.com/prod/dynapac-road-construction-equipment/product-40114-2289352.html |
| Escorts EC5250 | 105 hp @ 2,200 rpm (marketplace listing; engine maker not named) | [source] (search) https://m.indiamart.com/impcat/escorts-road-roller.html |
| 3-cylinder claim | **Not supported**; Indian tandem rollers found are 4-cyl | — |
| Idle | ~800-900 rpm | [judgement] |
| **Sound** | Constant-speed machine: engine sits at 2,200 rated when working; hydrostatic pump whine; vibratory drum hum at drum frequency (typ. 40-70 Hz) plus rattle | [judgement] |

---

## 14. Turn-signal flash rate

| Item | Value | Tag |
|---|---|---|
| UN R48 / FMVSS 108 | "steady rate of between **60 and 120** pulses per minute (1-2 Hz)" = 90 +/- 30 per minute | [source] (page) https://en.wikipedia.org/wiki/Automotive_lighting (cites FMVSS 108 and R48) |
| Inspection practice | Fail if faster than 2 flashes/s or slower than 1/s; fail if it "does not begin flashing within **one second** of switching on" | [source] (page) https://vehicleinspection.nzta.govt.nz/virms/in-service-wof-and-cof/tractors/lighting/direction-indicator-lamps |
| OEM targets | Saab: 90 +/- 5 per minute; doubles on bulb failure (90 -> 180) | [source] (search) https://saabwisonline.com/9-3-9400/1998/3-electrical-system/lighting-and-signalling-systems/technical-description/direction-indicators |
| Lada flasher relay spec | 90 +/- 30 cycles/min at 10.8-15 V | [source] (search) https://www.vazbook.ru/en/Niva/21213/electrics/device/rele-preryvatel-ukazateley-povorota-i-avariynoy-signalizacii |
| India AIS-008 Rev 1 | Installation standard aligned with "ECE R 48 (Revision 4-Amendment 1-03 series)"; so the R48 1-2 Hz band applies | alignment (search) https://law.resource.org/pub/in/bis/ais/arai.in.ais.008.2013.pdf ; exact AIS clause text not read (binary PDF) |
| Failure tell-tale | R48 requires LED indicator failure to be signalled; flasher units do it by doubling frequency | [source] (search) https://hella.com/soe/en/Products/Product-detail-4957/?pid=3143 |

Game value: 90 per minute (1.5 Hz, 50 % duty), first flash within 1 s; double rate on "bulb failure" if ever modelled.

---

## 15. Tyre/road noise vs power-unit noise

| Item | Value | Tag |
|---|---|---|
| Crossover (constant speed) | Tyre/road noise dominates above ~**30 km/h** for cars and above ~**50 km/h** for heavy vehicles (Haider, PIARC 2007, citing Sandberg & Ejsmont Tyre/Road Noise Reference Book) | [source] (search) https://proceedings-paris2007.piarc.org/ressources/files/7/Presentation-C42-3-HAIDER.pdf |
| Older figure | Sandberg 1979: tyre noise dominates for passenger cars above ~40-50 km/h | [source] (search) https://swov.nl/en/publicatie/road-surface-reduction-tire-noise-emission-presented-international-conference-noise |
| Lower estimate | Hamet (INRETS): above 15-25 km/h at constant speed | [source] (search) cited via https://osiris.df.unipi.it/dida/dottorato/SeminariStudenti/DelPizzoPreTesi2019.pdf |
| Speed slope, cars | 9.3-10.8 dB per speed doubling (12.2 for bias snow tyres) = ~31-36 log10 v | [source] (search) https://www.ioa.org.uk/system/files/publications/Y%20SUZUKI%20F%20SAITO%20M%20KUMAGAI%20T%20SONE%20COMPARISON%20AMONG%20SOUND%20POWER%20LEVELS%20OF%20PASSENGER%20CARS%20WITH%20VARIOUS%20TYPES%20OF%20TYRES.pdf |
| Speed slope (OBSI 2026) | 9.9 dB per doubling (~33 log10 v) | [source] (search) https://dael.euracoustics.org/confs/fa2026/data/articles/000040.pdf |
| Mechanisms | Components grow with v^2 and v^4 (20 and 40 dB/decade): tyre vibration vs air pumping | [source] (search) https://research.chalmers.se/en/publication/243548 |
| EU model form | CNOSSOS-EU: rolling noise = A_R + B_R log10(v/70) per octave band and vehicle category; propulsion noise linear in (v-70)/70 | [source] (search) https://doku.datakustik.com/CadnaA/en/Str_CNOSSOS.html ; numeric table not read |
| US | FHWA TNM REMELs are speed/vehicle-type curves; heavy trucks above ~50 mph match REMELs | [source] (search) https://www.nap.edu/read/24704/chapter/2 |

Game values [judgement from the sources above]: tyre noise L = L70 + 33*log10(v/70); crossover cars 30-40 km/h, heavy trucks 50-60 km/h (higher on a climb, where engine load raises power-unit noise).

---

## 16. Air brakes: dryer purge and release puff

| Item | Value | Tag |
|---|---|---|
| Governor | Compressor stops (cut-out) at ~**125 psi**, restarts (cut-in) at ~**100 psi**; cut-out 120-140 psi per maker | [source] (search) https://dmv.ri.gov/sites/g/files/xkgbur556/files/documents/manuals/Section5_Air_Brakes.pdf ; https://certprep.kaptest.com/static/downloads/cdl_air_brake_quick_reference.pdf |
| Purge trigger | "When air brake system pressure reaches the cutout setting of the governor, the compressor unloads ... and the purge cycle of the air dryer begins"; AD-9si cut-out ~130 psi | [source] (search) https://static.nhtsa.gov/odi/tsbs/2014/SB-10054115-7675.pdf |
| Purge event | Water and contaminants "expelled immediately when the purge valve opens" = one sharp burst (the familiar "pssht" a few seconds after the compressor stops); ~30 s purge cycle; purge valve then stays open until next cut-in | [source] (search) same NHTSA bulletin; https://techpub.prevostcar.com/content/media/18586/view |
| Release puff | Quick-release valve vents brake-chamber air to atmosphere through its exhaust port as soon as the driver's control pressure drops | [source] (search) https://patents.google.com/patent/US4596265 |
| Release "honk" | Diaphragm vibrating against the exhaust seat can produce a honking noise on release | [source] (search) quick-release patents via https://patents.google.com/patent/US4596265 |
| Relay valves | Many trucks use axle-mounted relay valves (tank air direct to chambers) instead of QRVs; release exhausts at the relay | [source] (search, forum) https://www.trucknetuk.com/t/a-wee-question-about-brakes/229351 |
| Game rule | Purge: one 0.3-0.6 s hiss burst at governor cut-out (125 psi), then compressor tone stops; release: short hiss proportional to pressure released, located at each axle; parking brake set = long loud hiss | [judgement] |

---

## Gaps (honest list)

- Deutz F10L413 firing order, crank pin layout, fan blade count and drive ratio: not found online. Need Deutz 413 workshop manual or SAE 900907 full text.
- Magirus 290 D 26 gearbox and exact rated rpm: not found (2,650 inferred from V8 sibling).
- Cat CT13 governed rpm and brake maker: not confirmed; CT680 Cummins ISX15 option: not confirmed.
- Idle rpm for every Indian vehicle: not found (workshop manuals). All idle numbers are judgement.
- Redlines for Indian petrol cars: not published; judgement.
- AIS-008 clause text: PDF not readable here; alignment to R48 confirmed.
- CNOSSOS-EU numeric A/B coefficients: not read.
