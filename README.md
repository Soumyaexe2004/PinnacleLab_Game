# PinnacleLab_Game
# EREBUS-9: The Lazarus Lattice

A dark sci-fi branching adventure game built completely from scratch in **C++** using the **Windows Win32 API & double-buffered GDI graphics** — with zero external game engines or third-party GUI libraries.

## Overview

Your salvage cutter *Kestrel* docks with derelict Research Station **Erebus-9** inside the magnetar shadow of Theta-4. Navigate 4 acts, manage your health and energy, unlock gear and clues, and shape the station's fate through consequence-driven choices.

## Key Features

- **Custom Double-Buffered Win32 GUI (`GuiWindow`)**
  - Smooth flicker-free rendering (`CreateCompatibleDC` + `BitBlt`) at 20 FPS animation tick.
  - Procedural starfield, Theta-4 magnetar, and dynamic scene illustrations (airlock spores, Cryo-Med ECG monitor, VESPERS AI optic core, Lazarus Lattice crystal spire, and *Kestrel* ship hull).
  - Live **Station Schematic & Consequence Flag Tracker** (`AIRLOCK → SPINE B → MED-BAY → VAULT → REACTOR → CORE → GANTRY`).
  - **Player Telemetry HUD** displaying Health, Energy, Tech/Intellect, and Inventory pills.
- **3 Playable Specialist Archetypes**
  - **Systems Engineer** (`100 HP`, `100 Energy`, `Tech/Int: 9`, *Diagnostic Multi-Tool*) — silent overrides, drone hijacking, and Ark buffer wiring.
  - **Security Officer** (`135 HP`, `90 Energy`, `Tech/Int: 5`, *Pulse Baton*) — breaches bulkheads, shatters Hunter-Drones, and intimidates station AI.
  - **Xenobiologist** (`80 HP`, `110 Energy`, `Tech/Int: 10`, *Bio-Scanner*) — analyzes alien spores, synthesizes Anti-Resonance Serum, and decodes harmonic frequencies.
- **4-Act Consequence Engine & 4 Endings**
  - Choices set persistent world flags (e.g., rescuing Dr. Thorne, sealing bulkheads, triggering security alerts) that dynamically change later scenes, hazards, and dialogue.
  - **4 Distinct Endings:** *Heroic Escape*, *Moral Compromise*, *Tragic Doom*, and the *Secret True Ending (Harmonic Singularity)*.

## Project Structure

```text
actiongame/
├── game.cpp              # Complete C++ game state machine & Win32 GDI renderer
├── game.exe              # Compiled Windows GUI executable
└── pinnacle lab games.mp4# Gameplay showcase video
```

## Controls

- **Mouse:** Click callsign input, archetype cards, or action cards.
- **Keyboard:**
  - `1–3`: Select archetype on the title screen.
  - `1–6`: Choose actions during gameplay.
  - `R`: Restart expedition anytime.

## Build & Run (Windows)

Compile with MinGW `g++`:

```powershell
g++ -std=c++14 -O2 -Wall -Wextra game.cpp -mwindows -lgdi32 -luser32 -o game.exe
.\game.exe
```
