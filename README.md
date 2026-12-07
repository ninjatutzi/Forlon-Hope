# Forlon Hope

A top-down 2D grand strategy game of the Napoleonic age (1800–1815), written in C++ with
[raylib](https://www.raylib.com/) and [Dear ImGui](https://github.com/ocornut/imgui).
Lead one of 50+ nations through the wars of the coalitions: raise regiments, appoint marshals,
forge alliances, impose embargoes and dictate peace treaties.

## Starting the game

| System | How |
|---|---|
| **Windows** | Double-click **`ForlonHope.exe`**. It starts the prebuilt game in `bin/`, or compiles the game first if you have CMake and a compiler installed and the sources have changed. |
| **Linux / macOS** | Run **`./play.sh`**. It builds the small launcher, which compiles the game with CMake the first time and then starts it. |

Launcher options: `--rebuild` forces a recompile. All other arguments are passed through to the game.

### Compiling by hand

Requirements: CMake ≥ 3.20 and a C++17 compiler (Visual Studio 2022, MinGW-w64, GCC, or Clang).
The dependencies (raylib 5.5, Dear ImGui 1.92, rlImGui, nlohmann/json) are downloaded automatically.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build --config Release --parallel
```

```bash
./build/forlon_hope
```

On Linux you need the X11/OpenGL development packages:

```bash
sudo apt install cmake g++ libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
```

To cross-compile the Windows build from Linux:

```bash
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build-win -j
```

### Command line

| Option | Effect |
|---|---|
| `--scenario 1800` / `1805` | Choose the start date (otherwise chosen in the menu) |
| `--country FRA` | Skip the menu and play this nation (`NONE` = observer) |
| `--simulate DAYS [seed]` | Run the simulation headless and print statistics |
| `--days N` | Fast-forward N days before showing the map |
| `--screenshot file.png` | Render a few frames, save a screenshot and quit |

## Title screen and start dates

The game opens on a title screen with the map of Europe drifting behind the menu (New Game, Settings, How to Play, Quit). **New Game** leads to the choice of start date and nation.


* **1 January 1800 – The Second Coalition.** Bonaparte is First Consul. Austria holds northern Italy, a French army is stranded in Egypt, and the Royal Navy blockades Malta. Lunéville, the Act of Union, Amiens, the Imperial Recess and the coronation all follow as events.
* **1 January 1805 – The Third Coalition.** The Empire stands at the Channel, while Austria and Russia prepare for war.

## Controls

| Input | Action |
|---|---|
| Mouse wheel | Zoom towards the cursor (zoom deep into a battle to watch it) |
| WASD / arrow keys / middle mouse | Move the map |
| Left click | Select a province or army; **Shift** adds to the selection; drag to box-select |
| Right click | March the selected armies |
| Space · 1–5 | Pause · game speed |
| Q / E | Previous / next map mode |
| R | Raise regiments (for the selected army, or in the selected province) |
| F1–F11 | Military, Generals, Diplomacy, Wars, Economy, Production, Research, Population, Ledger, Messages, Help |
| Esc | Close windows · in-game menu |
| Ctrl + Plus / Minus / 0 | Interface size larger / smaller / reset |

**Settings** (title screen or in-game menu → Settings): interface size from 75% to 250% (fonts, windows, buttons and map markers scale together), size of the province names on the map, borderless fullscreen, FPS display and edge scrolling. Settings are saved in `settings.json` in the game folder.

## Main systems

### Armies, regiments and generals
* **Regiment types** include line infantry, grenadiers, light infantry, riflemen, guards, militia, hussars, dragoons, lancers, cuirassiers, cossacks, janissaries, sipahis, and foot, horse and siege artillery. Each has its own fire, shock, defence, morale, discipline, skirmish, pursuit, anti-cavalry, speed and supply values, so the biggest army does not automatically win.
* **Raising regiments.** Select an army and click **"+ Raise regiments for this army"** (or press **R**). The recruitment window works in three steps: (1) choose the army (or "Reserve"), (2) choose the province to raise them in, sorted by marching days to the army, and (3) click **Raise**, **x3** or **x5** on a regiment card. Each card shows men, cost, training time, equipment and bars for fire, shock, defence, morale and speed. The right side previews the army after training (infantry/cavalry/artillery bar, size limit and command limit) and lists the regiments in training (the **x** button cancels and refunds them). Trained regiments join the army directly if it is in the same province. Otherwise they march to it as "Reinforcements for ..." and merge on their own, following it if it moves. Reserves and small armies can be sent to another army with **"Send to army..."**. The Military screen (F1) lists the whole recruitment queue.
* **Battles** run in skirmish, fire and shock phases each day. Terrain limits the frontage, and fortresses and rivers favour the defender.
* **Reinforcing battles.** Battles last several days, and armies of every nation on a side can march in and join while they are fought. The army panel lists "Battles nearby" with the marching time, and the battle view shows reinforcements on the way. An ally that is not yet in the war can join the war and the battle together. AI allies hurry to battles their side is losing.
* **Generals.** Great powers have about 8–12 generals and small states about 4. Generals have attack, defence, manoeuvre and logistics skills plus traits. In battle every commander starts from a solid professional base (3) and adds half his attack or defence skill, and an army without a general fights at the base value. A great general therefore tips the scales but cannot win a battle on his own; troops, numbers, terrain and morale still decide. Experienced generals can be promoted to **Field Marshal**, which doubles the command limit and adds bonuses.
* **Army size.** Historically, corps of 20,000–30,000 men lived off the land, while giant columns starved (the Grande Armée of 1812). The ideal size is 30,000 men, +1,500 per logistics point and +15,000 with a field marshal. Every 1,000 men above it costs about 0.9% speed (down to a minimum of 45%) and 1.8% more supply. Battles also suffer a command penalty.

### Manpower and mobilisation (HOI4-style)
* **Conscription laws** set the share of the population that may serve: Volunteer Army 0.5%, Limited 1%, Extensive 1.8%, Levée en Masse 3%, and Total Mobilisation 4.5%. The last two are only available in war. Harsher laws cost taxes, production and stability.
* **The pool refills as a percentage.** Each month it gains 12% of the gap to its ceiling, never a flat amount.
* **Casualties are gone for good.** Men killed in battle or lost to attrition are subtracted from the recruitable population, and only slowly replaced by a new generation.

### Resources and production (HOI4-style)
* **Strategic resources** (iron, coal, timber, horses, wool, saltpetre) are monthly flows rather than stockpiles. Deficits are traded from other nations, unless war or an embargo blocks the trade.
* **Manufactories** are assigned to production lines for muskets, cannons, uniforms, gunpowder and remounts. A line slows down when its inputs are missing.
* **Equipment** is needed to raise and reinforce regiments, and it wears out.
* **Food.** Grain and wine are stored in granaries and cellars.

### Map, biomes and seasons
* **Map.** 533 land provinces on a hand-tuned map of Europe, North Africa and the Near East, from Portugal to Persia.
* **Biomes.** Forests, hills, mountains, marshes and steppe affect combat, movement and supply; deserts are impassable wasteland.
* **Seasons.** Snow covers the north and east in winter, and the spring thaw and autumn rains bring mud. Both slow armies, lower supply limits and cause frostbite.
* **Towns.** Zooming in shows towns made of grey houses with coloured roofs. A town's size depends on its population.

### Politics
* **Agreements and pressure.** Alliances, non-aggression pacts, trade agreements, military access, guarantees, gifts, improving relations and embargoes.
* **Opinion** depends on culture, religion, rivalries, infamy and history. North and South Germans are separate cultures.
* **Peace treaties** can take provinces, demand reparations, humiliate, release nations, impose embargoes, break alliances, annex, or create **puppet states**.
* **Population.** Cultures, religions, literacy and birth and mortality rates drive research and the economy.

## Project layout

```
src/world    data model, loading, scripted events
src/sim      economy, resources, military, battles, diplomacy, AI
src/render   map renderer (shader, biomes, towns) and the battle diorama
src/ui       ImGui interface
data/        countries, cultures, units, techs, rules, events, scenarios
tools/       map generator (Python) and the launcher
```

Fonts: EB Garamond and Cinzel (SIL Open Font License).
