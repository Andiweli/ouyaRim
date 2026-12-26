# What a player can do, checked on a real Vita

One line for each kind of thing a player does in Skyrim LE. **Seen** = done with the buttons on a real Vita by an app script (`script.txt`) and
looked at in its pictures, beside the original game where the looks matter. **Works** = done on the Vita, its result read from the log.
**Mac** = only proven by the scenario tests there so far. **Differs** = done, but not as in the original: see the note.
The scripts and pictures stay on the development machine (the pictures show Skyrim's own art).

| What | State | Run | Note |
|---|---|---|---|
| **Moving** | | | |
| Walk, run, sprint, jump, sneak | Seen | a_world | |
| First and third person, zoom | Seen | a_world | |
| Swim, dive, drown | Seen | 1.1 water | |
| Ride a horse: mount, gallop, dismount, fight from it | Seen | horse | |
| Carriage: climb in, ride, arrive | Seen | b_ride4 | |
| Fast travel from the map | Seen | g_travel | |
| Doors, load doors, trapdoors | Seen | a_town | a ladder is a load door in Skyrim |
| **Hands** | | | |
| One-handed, two weapons, two-handed: light, power, sprint attacks | Seen | bl_dag, bl_2h | |
| Fists | Seen | bl_fist | |
| Shield and blade blocking, bash | Seen | a_fight, m_shield2 | |
| Bow, crossbow arrows, zoom | Seen | a_fight, 1.1 bows | |
| Staffs | Seen | a_fight | |
| Weapon + spell, spell + spell | Seen | bl_equip | |
| Torch in hand | Seen | m_torch | |
| Being hurt, dying (its camera, limp body, slow motion), coming back | Seen | a_fight, dv1 | |
| **Magic** | | | |
| Flames, Sparks, Frostbite, bolts, Ice Storm, walls, runes, cloaks | Seen | a_magic, a_magic2, t_rune | runes and cloaks compared with the original side by side |
| Healing, wards | Seen | heal, a_magic | |
| Candlelight, Oakflesh, Detect Life, Telekinesis | Seen | a_magic | |
| Conjured creatures, bound weapons | Seen | a_magic, a_magic2, t_swap, t_swap2 | with the bound weapons' own movement |
| Another weapon, shield or spell while the hands are up | Seen | t_swap, t_swap2 | each with its movement, first and third person |
| Invisibility, Muffle | Seen | a_magic, a_magic2 | |
| Calm, Fear, Frenzy, Rally | Seen | c_mind | |
| Soul Trap | Seen | h_soul, i_soul | |
| Lightning: Sparks, bolts, shock explosions | Seen | s_bolt | its arcs by the original's rule |
| Detect Life, Aura Whisper: people seen through walls | Seen | aura | |
| Scrolls | Seen | 1.1 scrolls | |
| Shouts | Seen | b_shout to e_shout, s_storm4 | twelve of them; Storm Call's flash, sparks and rain, and it strikes everybody around |
| Powers, Beast Form | Seen | ww1-ww4 | |
| **Things and places** | | | |
| Containers, bodies: take and put | Seen | a_town, a_fight | |
| Reading books and notes, spell tomes | Seen | a_town | |
| Picking plants | Seen | a_world | |
| Carrying and dragging things and bodies | Seen | a_fight | |
| Locks | Seen | m_lock | |
| Levers, chains, pillars, claw doors | Seen | 1.1 levers, solve | |
| Standing stones | Seen | a_world, t_a0 | dark at rest, lit when used |
| Shrines | Seen | b_work | the blessing since the scripts' spells work: Mac |
| Magic traps, taking their soul gem | Seen | s_stand | |
| Finding things on shelves and tables | Seen | s_stand | what the levelled lists give |
| Coming back to a place after ten days (thirty when cleared) | Seen | s_anew | enemies, chests, things |
| Clearing a dungeon | Seen | s_anew2 | the map says so |
| Chairs, beds, waiting | Seen | a_work, b_trade | |
| Sleeping | Seen | b_sleep2 | |
| Chopping wood | Seen | a_chop | |
| Mining | Seen | b_work | an ore every 4.7 s |
| **Crafting** | | | |
| Forge, grindstone, armour workbench, tanning rack, smelter | Seen | a_work, b_work | |
| Alchemy, enchanting, cooking | Seen | a_work, a_town | |
| **People** | | | |
| Talking | Seen | a_town2 | |
| Buying and selling | Seen | c_shop | |
| Pickpocketing | Seen | a_town2 | |
| Crime, arrest, jail | Seen | b_law | |
| Hiring a follower, telling them what to do | Seen | b_order, j_hire | |
| Training with a teacher | Seen | k_train | |
| **Menus** | | | |
| Items, magic, skills, map, journal, system | Seen | a_town2 | |
| Favourites | Seen | e_menu, f_menu | |
| Potions, food, poison | Seen | j_poison | |
| Settings, controls, help, quitting | Seen | j_set, p_set | |
| Quick save, quick load | Seen | b_sleep2 | |
| Help boxes, the manual | Seen | b_help | |
| Recharging a weapon from soul gems | Seen | c_menus | |
| Character creation | Seen | b_sleep2 | |
| **Beasts** | | | |
| Dragon fight, its soul | Seen | g_drag | |
| Enemies' fights and guards | Seen | f_fight | |
| The screen when hit, near an explosion, with little health | Seen | n_flash, n_low, l_blur, blood | |
| Coming too near giants, wolves, horkers, a bandit camp: they threaten first, then attack | Seen | th_v | three rings, 15 s in the middle one |
| Finishing moves: persons, draugr, Falmer, beasts, giants, dragons, beheading | Seen | s_km1, s_km2, s_km4, dv2 | through his own eyes a third of the time (fp1); people use them on the player too (kf2); creatures do not, as in the game |
| The arrow or spell that ends a fight: the camera flies with it, circles the dead one | Seen | ak2 | arrows stay in the body as it falls |
| Vampirism: caught, turned, in the sun | Seen | j_vamp, k_vamp | |
| **The land** | | | |
| Rain, snow, storms, how they come and go | Seen | s_rain | |
| Grass and undergrowth | Seen | s_g0 | about 50 to 57 fps in the Rift's aspen forest |
