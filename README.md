# PLC Controlled Water Treatment Plant Simulator

An educational C project that simulates a **PLC-based water treatment plant** with a graphical Human Machine Interface (HMI). Built for embedded systems and industrial automation learning.

## Project Overview

This simulator demonstrates how a real Programmable Logic Controller (PLC) automates an industrial water treatment process. The software separates **PLC logic** from **physical plant behavior** and **operator display** — the same architecture used in factory automation.

Key concepts demonstrated:

- PLC scan cycle
- Finite State Machine (FSM) automation
- Simulated PLC I/O memory (arrays)
- Structures for plant components
- Singly linked list event logging
- File handling for persistent history

## Industrial Process

The plant treats raw water through a simple pipeline:

```
WATER SOURCE
     │
  Valve V1
     │
 Raw Tank T1
     │
  Pump P1
     │
 Filter F1
     │
  Valve V2
     │
Clean Tank T2
     │
  Valve V3
     │
WATER OUTLET
```

### Automation Sequence

| State | Actions | Transition When |
|-------|---------|-----------------|
| **PLANT_STOPPED** | All outputs off | Operator presses Start |
| **FILL_TANK1** | Open Valve 1, fill raw tank | Tank 1 reaches 80% |
| **TRANSFER_TO_TANK2** | Close V1, open V2, start pump | Tank 2 reaches 90% |
| **SUPPLY_WATER** | Stop pump, close V2, open V3 | Tank 2 drops to 20% |
| *(repeat)* | Return to FILL_TANK1 | Cycle continues |

The operator only uses **Start**, **Stop**, and **Reset**. Valves and pump are fully automatic.

## PLC Scan Cycle

Every frame, the main loop runs the same four steps — mimicking a real PLC scan:

```
1. ReadInputs()         → Read sensors and buttons into Inputs[]
2. ExecuteStateMachine() → Run FSM, write results to Outputs[]
3. UpdatePlant()        → Apply outputs to tanks, pump, valves
4. DrawGUI()            → Display HMI (reads plant state for display)
```

**Important:** The GUI does **not** control valves directly. It only sets button flags. The PLC writes `Outputs[]`, and the plant physics follow those outputs.

```
GUI (buttons)  →  Inputs[]  →  PLC (FSM)  →  Outputs[]  →  Plant
                                                      ↓
                                              GUI (display)
```

## Finite State Machine

The entire automation is controlled by one `switch(currentState)` block — not a long chain of `if` statements. States are:

```c
typedef enum {
    PLANT_STOPPED,
    FILL_TANK1,
    TRANSFER_TO_TANK2,
    SUPPLY_WATER
} PlantState;
```

Each state performs **one industrial process** and transitions only when sensor conditions are met. This is how ladder logic and structured text programs are organized in real PLCs.

## Arrays as PLC Memory

Simulated PLC memory uses integer arrays:

```c
int Inputs[10];   // Sensors and operator buttons
int Outputs[10];  // Valves and pump commands
```

| Input | Description |
|-------|-------------|
| Tank1 Low | Tank 1 below 25% |
| Tank1 High | Tank 1 at or above 80% |
| Tank2 Low | Tank 2 at or below 20% |
| Tank2 High | Tank 2 at or above 90% |
| Start Button | Operator start |
| Stop Button | Operator stop |

| Output | Description |
|--------|-------------|
| Valve1 | Raw water inlet |
| Pump | Transfer pump P1 |
| Valve2 | Transfer to clean tank |
| Valve3 | Supply outlet |

## Structures

Plant equipment is modeled with C structures stored in arrays:

```c
typedef struct { float level; float capacity; } Tank;
typedef struct { bool running; } Pump;
typedef struct { bool open; } Valve;

Tank  tanks[2];    // T1 (raw), T2 (clean)
Valve valves[3];   // V1, V2, V3
Pump  pump;        // P1
```

## Linked List Event History

A **singly linked list** records industrial events with timestamps:

- Plant Started / Stopped
- Valve opened / state changes
- Tank full conditions
- Cycle complete

Events appear in the HMI event panel and are saved when the program exits.

## File Handling

- **On startup:** `history.txt` is read and previous events are loaded into the linked list.
- **On exit:** All events are written to `history.txt`.

Format: `YYYY-MM-DD HH:MM:SS | Event Message`

## How to Compile

### Prerequisites

Install [raylib](https://www.raylib.com/) for your platform.

### Windows (MinGW / w64devkit)

```bash
gcc main.c -o WaterPlant.exe -std=c99 -lraylib -lopengl32 -lgdi32 -lwinmm
```

If raylib is not in your default path:

```bash
gcc main.c -o WaterPlant.exe -std=c99 -I C:/raylib/include -L C:/raylib/lib -lraylib -lopengl32 -lgdi32 -lwinmm
```

### Linux

```bash
gcc main.c -o WaterPlant -std=c99 -lraylib -lm -lpthread -ldl -lrt
```

### macOS

```bash
gcc main.c -o WaterPlant -std=c99 -lraylib -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo
```

## How to Run

```bash
./WaterPlant        # Linux / macOS
WaterPlant.exe      # Windows
```

### Operator Controls

1. Click **START** to begin the automatic sequence.
2. Click **STOP** to halt the plant (all outputs off).
3. Click **RESET** to clear tanks and return to stopped state.

Watch the status panel, PLC monitor, and animated pipes while the plant runs.

## Project Files

| File | Purpose |
|------|---------|
| `main.c` | Complete simulator (PLC, plant, HMI, events) |
| `history.txt` | Persistent event log |
| `README.md` | This documentation |

## Interview Talking Points

When presenting this project, emphasize:

1. **Separation of concerns** — PLC logic, I/O memory, plant physics, and HMI are distinct.
2. **FSM-driven automation** — One state, one process; transitions on sensor feedback.
3. **Scan cycle discipline** — Fixed order every cycle, like embedded control loops.
4. **Data structures in practice** — Arrays for I/O, structs for equipment, linked list for logging.

This project is intentionally simple so you can explain every line in a technical interview.
