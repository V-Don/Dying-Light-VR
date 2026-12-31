# Candidates for new props (PROPS AP2, round 20, 2026-12-29)

What stands fixed in the open Slums and Old Town, is hand-sized, and could be picked up and thrown. Counted from the game's maps with `tools/worldlist` (things.tsv, 375 fixed
meshes of 0.12 to 1.35 m once decals, plants, bodies and what is already physical are out) and `roofs.py`. Read in the files; none of it was seen in a log.

- **copies** = Slums + Old Town. **sky** = under the open sky, **edge** = at a drop of 3 m or more (both a good guess: `roofs.py` says how).
- **stuck** = goes into a fixed thing. Shelves and sinks count too, so it is an upper bound.
- The declaration works per mesh and skin, not per copy: one bolted copy rules a skin out.

## In: 31 meshes

Few of them stand on roofs. The roofs belong to the bricks and the pots; these are for rooms, shops and terraces, and to be carried up.

| batch | mesh | copies | sky | edge | stuck | kg | use |
|---|---|---:|---:|---:|---:|---:|---|
| 1 | kitchen_pot_a, b, c (skins default, clean, old, burned) | 993 | 92 | 2 | 684 | 2, 2, 1 | everywhere in kitchens; a and b are heavy enough for an x-ray |
| 1 | hookah_a (6 skins) | 230 | 21 | 1 | 151 | 2 | Old Town terraces |
| 1 | tv_old (default, electronic) | 211 | 8 | 0 | 93 | 16 | a heavy drop |
| 1 | fruit_box (empty only) | 231 | 60 | 0 | 229 | 3 | markets; the full skin is one solid piece with its fruit |
| 1 | computer_a | 206 | 2 | 0 | 159 | 9 | offices |
| 1 | books_d | 155 | 23 | 0 | 93 | 5 | |
| 1 | pouffa_a (default, red_a) | 143 | 14 | 1 | 82 | 7 | soft |
| 1 | speaker_a | 129 | 48 | 13 | 33 | 10 | the best of the list on edges |
| 1 | monitor_b (default, broken) | 102 | 0 | 0 | 82 | 15 | |
| 1 | int_microwave_a (4 skins) | 77 | 2 | 0 | 46 | 13 | |
| 1 | welded_water_a | 68 | 3 | 0 | 43 | 9 | six bottles in film |
| 1 | coffee_machine_a | 66 | 0 | 0 | 32 | 8 | |
| 1 | vise_b | 48 | 1 | 0 | 2 | 14 | small and heavy; stands free. vise_a is bolted to its bench: out |
| 1 | printer_a, fax_a | 70 | 0 | 0 | 44 | 9, 4 | |
| 2 | bowl_a (default) | 280 | 153 | 5 | 88 | 0.8 | light |
| 2 | cup_a, cup_c (their Old Town and Slums skins) | 407 | 39 | 1 | 193 | 0.3 | light; a noise to lure with |
| 2 | coffee_can_a (4 skins) | 206 | 1 | 0 | 86 | 0.5 | light |
| 2 | salt_cellar_a | 153 | 92 | 0 | 4 | 0.6 | cafe tables outside |
| 2 | lamp_workbench_a (default, the unlit one) | 160 | 1 | 0 | 93 | 3 | |
| 2 | washing_powder_a | 108 | 1 | 0 | 61 | 2 | |
| 2 | road_barrier_d | 54 | 45 | 0 | 8 | 12 | steel post, stands free in the street |
| 2 | breadbox_a, knife_stand_a | 88 | 0 | 0 | 18 | 2, 1.5 | |
| 2 | kettle_a, watering_can_a | 95 | 7 | 0 | 27 | 1.2, 1.5 | |
| 2 | hotel_bed_lamp (off) | 45 | 0 | 0 | 13 | 3 | the lit skin stays: its light would hang in the air |
| 2 | microscope_a | 25 | 12 | 0 | 2 | 4.5 | |

## Out, and why

| mesh | copies | reason |
|---|---:|---|
| garbage_bag_a | 1320 | 1172 of 1319 stand inside other bags, sandbags or walls: heaps, not single bags. Set loose they would push each other out |
| sand_bag_a, sand_bag_b | 1504 | barricades: 1446 of 1504 are built into one, and 60 carry something |
| truck_battery_a | 539 | 527 of 534 are the battery in a wrecked car's engine bay |
| furniture_int_drawer_* | 2998 | drawers inside their cupboards |
| travel_bag_e, tools_box_a, furniture_chest, first_aid_container_o, post_box_a | 2142 | the game makes them loot containers (or they are drawn as one) |
| slums_plank_a, slums_plank_b | 1111 | nailed on barricades; 6 stand on spikes |
| crate_full_a, chair_folding_a, tin_basin_a | 788 | the game declares them loose itself, but not in these maps. Ours next to its line needs the special sub brick_a has: for a later round |
| rounded_rock_a | 5006 | 177 litres: a boulder of 460 kg, part of the ground |
| radio_b | 213 | 12 copies stand around a switch the game uses |
| radio_cb_a, teddy_bear_a, food_cans_a, food_cans_b, crates_wooden_a_ho | 444 | named by quests, by people who use them, or as things the game lets you carry |
| photo_frame_a, photo_frame_c, school_clock_a | 538 | hang on walls, or one skin belongs to a quest |
| lamp_a, lamp_bar_a, lamp_bar_b, simple_lamp, lamp_top_a, ot_lamp_b, halogen_lamp_* | 3351 | hang on walls and ceilings |
| speaker_horn_a, bicycle_wheel, lifering_a, car_seat, vise_a, drill_a, bottle_crate_a | 327 | fixed to a post, a bicycle, a boat, a van, a bench, a lamp stand, a sandbag wall |
| slums_metal_base_b, gas_box, manhole_a | 821 | hold a barrier up, sit on a pipe, close a hole |
| generator_portable | 84 | 50 kg, runs in some places (skins working, standby): cables and light belong to it |
| market_food_a to d, dvd_set*, cement_bag_pile_a | 1379 | several separate things in one mesh |
| furniture_pillow*, cloth_stack_*, karimat_roll_a, towel_*, shoe_*, and paper | 2445 | soft or paper-light: nothing a throw could do, and hundreds of copies to pay for |
| plate_c, bowl_b, can_a, can_b, opened_can, book_a, candle_* | 1521 | light, and stacked in and under other things |
| int_cooker_a, int_washer_a, furniture_int_*, mattress_*, slums_armchair_a | 7628 | furniture, 20 kg and up, against the wall; other things stand on it |
| tea_pot_a | 23 | fits no boxes that both stand level and follow its round belly (three tries); 1.2 kg |

## gen_propphys.py's two old proposals

- **shoping_cart_b, drop: no.** It is approved, has its own cart code, and 78 of its 239 copies stand free. The proposal only means that its family is not in the automatic list.
- **barrel_toxic_a (4 skins, 852 copies), add: not yet.** 77 % of the copies stand pressed into something fixed, mostly each other, and 37 stand on rebars. They would be good empty
  10 kg barrels for a throw. I would try the one skin `default` first, and only after a test has shown that the 992 barrel_a do not crowd the running limit.

## Round 22: 52 meshes more, 14710 fixed copies on all maps (5241 in Slums and Old Town)

| batch | mesh | skins | copies, all maps | Slums + Old Town (every kind) | kg | hands | breaks | sound |
|---|---|---:|---:|---:|---:|---|---|---|
| LP1 | roof_bush_a | 1 | 1008 | 842 | 18 | one | ours | stone |
| LP1 | pot_palm_a | 9 | 841 | 452 | 40 | two | ours | stone |
| LP1 | plant_b | 2 | 708 | 500 | 6 | one | no | plastic_bucket |
| LP1 | roof_bush_b | 2 | 124 | 11 | 3 | one | ours | stone |
| LP1 | plant_a | 2 | 74 | 20 | 6 | one | no | plastic_bucket |
| LP2 | bowl_b | 1 | 484 | 297 | 2.2 | one | no | metal_bucket |
| LP2 | plate_tray_a | 2 | 416 | 54 | 0.8 | one | no | metal_bucket |
| LP2 | bowl_c | 1 | 326 | 10 | 0.25 | one | ours | glass |
| LP2 | saucer_a | 6 | 286 | 61 | 0.25 | one | ours | glass |
| LP2 | sugar_bowl_a | 6 | 253 | 0 | 0.5 | one | ours | glass |
| LP2 | tin_basin_a | 1 | 212 | 68 | 5 | one | no | metal_bucket |
| LP2 | water_tank_barricade_a | 1 | 162 | 98 | 22 | one | no | sheet_metal |
| LP2 | chair_folding_a | 1 | 142 | 92 | 4 | one | no | metal_chair |
| LP2 | barrel_plastic_a | 3 | 134 | 0 | 10.5 | one | no | plastic_barrel |
| LP2 | tea_pot_a | 2 | 66 | 23 | 1.2 | one | ours | glass |
| LP2 | dlc_kitchen_pot_a | 1 | 25 | 0 | 2 | one | no | metal_bucket |
| LP3 | photo_frame_a | 21 | 2063 | 230 | 0.8 | one | no | glass |
| LP3 | book_a | 1 | 763 | 190 | 0.9 | one | no | paper |
| LP3 | book_b | 1 | 397 | 51 | 0.5 | one | no | paper |
| LP3 | book_c | 1 | 254 | 22 | 0.5 | one | no | paper |
| LP3 | toy_train_cart | 1 | 142 | 18 | 0.6 | one | no | wooden_chair |
| LP3 | deckchair_a | 1 | 128 | 116 | 6 | one | no | wooden_chair |
| LP3 | speaker_b | 1 | 127 | 13 | 6 | one | no | wooden_crate |
| LP3 | phone_b | 1 | 119 | 32 | 0.9 | one | no | plastic_bucket |
| LP3 | lab_dish_a | 1 | 114 | 61 | 1.8 | one | no | metal_bucket |
| LP3 | clipboard | 1 | 101 | 66 | 0.3 | one | no | wooden_chair |
| LP3 | photo_frame_b | 4 | 98 | 1 | 0.8 | one | no | glass |
| LP3 | construction_helmet | 1 | 73 | 3 | 0.4 | one | no | plastic_bucket |
| LP3 | toy_train | 1 | 71 | 6 | 0.6 | one | no | wooden_chair |
| LP3 | phone_a | 1 | 68 | 24 | 0.9 | one | no | plastic_bucket |
| LP3 | toy_car_a | 1 | 61 | 5 | 1.5 | one | no | wooden_chair |
| LP3 | toy_car_b | 1 | 56 | 4 | 1.5 | one | no | wooden_chair |
| LP4 | can_b | 4 | 492 | 254 | 1.08 | one | no | metal_bucket |
| LP4 | cup_coffee_a | 1 | 468 | 291 | 0.015 | one | no | paper |
| LP4 | opened_can | 1 | 387 | 233 | 0.2 | one | no | metal_bucket |
| LP4 | can_a | 4 | 369 | 68 | 2.04 | one | no | metal_bucket |
| LP4 | cosmetics_d | 2 | 351 | 91 | 0.2434 | one | no | plastic_bottle |
| LP4 | cosmetics_e | 1 | 271 | 80 | 0.3273 | one | no | plastic_bottle |
| LP4 | can_c | 2 | 265 | 14 | 2.04 | one | no | metal_bucket |
| LP4 | sauce_c | 1 | 245 | 111 | 0.55 | one | ours | glass |
| LP4 | cosmetics_a | 3 | 237 | 96 | 0.5 | one | no | metal_bucket |
| LP4 | cosmetics_g | 3 | 225 | 49 | 0.25 | one | ours | glass |
| LP4 | cosmetics_f | 3 | 190 | 35 | 0.1988 | one | no | plastic_bottle |
| LP4 | cosmetics_b | 2 | 188 | 18 | 0.4602 | one | no | plastic_bottle |
| LP4 | shortglass | 1 | 185 | 131 | 0.25 | one | ours | glass |
| LP4 | loot_nails_a | 1 | 183 | 76 | 2.5 | one | no | metal_solid |
| LP4 | loot_batteries_a | 1 | 165 | 81 | 1.385 | one | no | metal_solid |
| LP4 | cosmetics_c | 2 | 145 | 19 | 0.378 | one | no | plastic_bottle |
| LP4 | loot_sugar_a | 2 | 136 | 86 | 1 | one | no | carton |
| LP4 | loot_metal_scraps | 1 | 131 | 62 | 2.108 | one | no | metal_solid |
| LP4 | loot_bleach_a | 1 | 111 | 53 | 2.2 | one | no | plastic_bucket |
| LP4 | glass_b | 1 | 70 | 23 | 0.25 | one | ours | glass |

Looked at in round 22 and left out:

| mesh | reason |
|---|---|
| flowerpot_a, flowerpot_b, metal_pot_a, metal_pot_b | the soil or the flowers are other meshes that would hang in the air; 2.5 m long, or 280 l and more (over 250 kg) |
| di_flowerpotclaya | a jar of 250 l full of earth: over 100 kg |
| dlc_flower_pot_big_a | a window box, it hangs on its wall |
| dead_flower_a | its fallen leaves are part of the mesh |
| school_clock_a, kitchen_dryer, kitchen_accesories_a/b/c, candle_a, wheel_rim_a, drill_a, lamp_old_a | no collision shape. The hand can find such things since round 24 (3e03c84); these hang, burn or are not judged yet |
| food_juices_a/b/c | blocks of cartons with a shape of their own, 0.62 x 0.27 x 0.63 m: not judged yet |
| garbage_bag_a, sand_bag_a/b, karimat_roll_a, furniture_pillow, wooden_bricks_a | heaps: 89 % and more stand inside others |
| bottle_crate_a | 57 of 73 carry a fixed sandbag |
| pallet_a, planks | a third of the pallets carry things; planks hold other planks up and close barricades |
| crate_full_a, travel_bag_a, tin_bathtub_a, fuel_distributor_a, lab_stuff_a | 80 kg with fixed things on it, or a place to loot |
| food_cans_a/b, teddy_bear_a, radio_b | quests name them, or a quest switch stands among them |
| paper_box, truck_battery_a, mattresses, hung lamps | holds other goods, is climbed on, or hangs |

A fixed small thing on one of them stays in the air when it is taken, as with the tables: a booklet or a cigarette on one book in seven, a pencil on one clipboard in five. Cups on saucers and cans on cans are props themselves and come loose.

## Round 24, LP5: 11 meshes without a collision shape

The hand finds them by their placed box (PHYSICS, 3e03c84); of a pile it takes the top one. copies = all maps.

| mesh | copies | kg | what |
|---|---:|---:|---|
| plate_b, plate_c | 1949, 845 | 0.5 | plates, breakable; the museum skins too. Not the one with a broken skin name (5 copies) |
| bottle_trash_a, b, c, d | 1985, 958, 1051, 1374 | 0.25, d 0.6 | halves of broken bottles (seen in their pictures); they do not break again |
| photo_frame_c | 512 | 0.8 | the standing frame, 9 skins. The two that hide a switch are another class and stay |
| lab_bottle_a, lab_bottle_b | 184, 490 | 0.8, 0.45 | empty dark bottles, breakable. The potion skins of b are inventory items and stay |
| glass_a | 227 | 0.25 | drinking glass, breakable |
| cola_can | 99 | 0.4 | full; the 112 quest item points are another class and stay |

One plate in five has another fixed thing on it (a flat box, a spoon) that stays in the air when the plate is taken. Plates on plates come loose.
