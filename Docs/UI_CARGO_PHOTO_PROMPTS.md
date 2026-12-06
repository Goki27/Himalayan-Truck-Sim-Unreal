# Cargo photos still needed (Leonardo prompts)

Spec: JPG, 132x88 shown (make 528x352, 3:2), file `Data/Ui/art/cargo_<id>.jpg`. Already present: apples, cement_bags, gas_cylinders, timber.
Style for all: "photo of <subject> loaded on an Indian truck, warm dusk light, Uttarakhand hills, painted-art look matching the game concept, no text, no brand names, no logos".

Missing ids and subjects: vegetables (crates of cabbage and cauliflower), potatoes (jute sacks of potatoes), rice_sacks, cement_bulk (bulk cement tanker), steel (rebar bundles), bricks (stacked red bricks), sand (heap of river sand in a tipper), gravel, paper_reels, packaged_food (cartons), medicine (sealed cartons), water (tanker or jerry cans), concrete (mixer), machinery (crated machine), army_stores (olive crates with tarpaulin).

Drop the files in `Data/Ui/art/`; no code change needed (the card loads `cargo_<id>.jpg` by name); cards without a photo keep the accent stripe.
