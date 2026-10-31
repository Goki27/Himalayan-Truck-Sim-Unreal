# Overcast light applied once (sky session, 31 Oct 2026)

Kumaon hero road, OvercastWet (25 Aug 10:30, cloud 0.89), the same pose, private game build (= main + the change), game frames only; the reference photo (Lansdowne in monsoon, Navdeep Gusain, CC BY-SA 4.0) stays outside the project, the sheet is `claude_temp/sky_p5/sheets/overcast_boost_once_vs_lansdowne.png`.

| File | What | Ground / sky (display) |
|---|---|---|
| overcast_kumaon_boost_on_light_and_dome_before.png | SkyDiffuseBoost on the SkyLight intensity AND the dome (main 303c37e8b): the ground gets the boost squared | verge 0.43-0.55, cut face 0.47 |
| overcast_kumaon_boost_on_dome_only_after.png | the boost on the dome only, the SkyLight capture follows it | verge 0.12-0.16, cut face 0.12 (= the verge albedo) |

Physics: under a uniform overcast a flat Lambertian ground reads albedo x sky luminance. Write-up: `Docs/LIGHTING.md` section 5.
