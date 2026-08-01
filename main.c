/*
 * PLC Controlled Water Treatment Plant Simulator
 * Educational industrial automation demo using raylib HMI
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>
#include <math.h>
#include "raylib.h"

/* -------------------------------------------------------------------------- */
/* PLC Memory - Inputs and Outputs (like real PLC I/O modules)                */
/* -------------------------------------------------------------------------- */

#define IN_TANK1_LOW   0
#define IN_TANK1_HIGH  1
#define IN_TANK2_LOW   2
#define IN_TANK2_HIGH  3
#define IN_START       4
#define IN_STOP        5

#define OUT_VALVE1     0
#define OUT_PUMP       1
#define OUT_VALVE2     2
#define OUT_VALVE3     3

int Inputs[10];
int Outputs[10];

/* -------------------------------------------------------------------------- */
/* Plant Components (Structures stored in arrays)                               */
/* -------------------------------------------------------------------------- */

typedef struct {
    float level;      /* Current water level (0.0 to 1.0) */
    float capacity;   /* Maximum volume in liters */
} Tank;

typedef struct {
    bool running;
} Pump;

typedef struct {
    bool open;
} Valve;

Tank  tanks[2];
Pump  pump;
Valve valves[3];

/* -------------------------------------------------------------------------- */
/* Finite State Machine - controls entire automation sequence                 */
/* -------------------------------------------------------------------------- */

typedef enum {
    PLANT_STOPPED,
    FILL_TANK1,
    TRANSFER_TO_TANK2,
    SUPPLY_WATER
} PlantState;

PlantState currentState = PLANT_STOPPED;
int plcCycleCount = 0;
int prevOutputs[4] = {0, 0, 0, 0};

/* Thresholds for level sensors and state transitions */
#define TANK1_FILL_TARGET   0.80f
#define TANK2_FILL_TARGET   0.90f
#define TANK2_SUPPLY_LOW    0.20f
#define SENSOR_LOW_LEVEL    0.25f

/* -------------------------------------------------------------------------- */
/* Event History - Singly Linked List                                         */
/* -------------------------------------------------------------------------- */

typedef struct EventNode {
    char message[64];
    char timestamp[32];
    struct EventNode *next;
} EventNode;

EventNode *eventHead = NULL;
EventNode *eventTail = NULL;

/* GUI button flags (operator panel) */
bool btnStartPressed = false;
bool btnStopPressed  = false;
bool btnResetPressed = false;

/* Animation helper for water flow dots in pipes */
float flowAnimOffset = 0.0f;

/* Industrial HMI color palette */
static const Color COL_BG          = {28, 30, 36, 255};
static const Color COL_PANEL       = {45, 48, 55, 255};
static const Color COL_PANEL_BD    = {70, 75, 85, 255};
static const Color COL_PIPE        = {55, 58, 65, 255};
static const Color COL_WATER       = {35, 100, 180, 255};
static const Color COL_PUMP_RUN    = {45, 140, 70, 255};
static const Color COL_PUMP_OFF    = {90, 92, 98, 255};
static const Color COL_VALVE_OPEN  = {45, 140, 70, 255};
static const Color COL_VALVE_CLOSED = {160, 45, 45, 255};
static const Color COL_FILTER      = {110, 112, 118, 255};
static const Color COL_TITLE_BAR   = {25, 28, 35, 255};
static const Color COL_STATUS_BAR  = {22, 24, 30, 255};
static const Color COL_SENSOR_ON   = {45, 140, 70, 255};
static const Color COL_SENSOR_OFF  = {70, 72, 78, 255};
static const Color COL_WARN        = {220, 140, 40, 255};
static const Color COL_ALARM       = {200, 50, 50, 255};
static const Color COL_BTN_START   = {35, 100, 55, 255};
static const Color COL_BTN_STOP    = {140, 45, 45, 255};
static const Color COL_BTN_RESET   = {75, 78, 85, 255};
static const Color COL_DIM_TEXT    = {150, 152, 158, 255};

#define SCREEN_W 1280
#define SCREEN_H 720
#define TITLE_H  58
#define STATUS_H 36

/* -------------------------------------------------------------------------- */
/* Event Log Functions                                                        */
/* -------------------------------------------------------------------------- */

/* Get current time as a readable string */
static void GetTimestamp(char *buf, int bufsize)
{
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(buf, bufsize, "%Y-%m-%d %H:%M:%S", t);
}

/* Add a new event to the linked list tail */
static void LogEvent(const char *message)
{
    EventNode *node = (EventNode *)malloc(sizeof(EventNode));
    if (node == NULL) return;

    strncpy(node->message, message, sizeof(node->message) - 1);
    node->message[sizeof(node->message) - 1] = '\0';
    GetTimestamp(node->timestamp, sizeof(node->timestamp));
    node->next = NULL;

    if (eventTail == NULL) {
        eventHead = node;
        eventTail = node;
    } else {
        eventTail->next = node;
        eventTail = node;
    }
}

/* Free all nodes in the event list */
static void FreeEventList(void)
{
    EventNode *current = eventHead;
    while (current != NULL) {
        EventNode *next = current->next;
        free(current);
        current = next;
    }
    eventHead = NULL;
    eventTail = NULL;
}

/* Write all events to history.txt on program exit */
static void SaveHistoryToFile(void)
{
    FILE *file = fopen("history.txt", "w");
    if (file == NULL) return;

    EventNode *current = eventHead;
    while (current != NULL) {
        fprintf(file, "%s | %s\n", current->timestamp, current->message);
        current = current->next;
    }
    fclose(file);
}

/* Read previous events from history.txt at startup */
static void LoadHistoryFromFile(void)
{
    FILE *file = fopen("history.txt", "r");
    if (file == NULL) return;

    char line[128];
    while (fgets(line, sizeof(line), file) != NULL) {
        /* Remove trailing newline */
        int len = (int)strlen(line);
        if (len > 0 && line[len - 1] == '\n') line[len - 1] = '\0';

        char *sep = strstr(line, " | ");
        if (sep == NULL) continue;

        *sep = '\0';
        char *ts = line;
        char *msg = sep + 3;

        EventNode *node = (EventNode *)malloc(sizeof(EventNode));
        if (node == NULL) continue;

        strncpy(node->timestamp, ts, sizeof(node->timestamp) - 1);
        node->timestamp[sizeof(node->timestamp) - 1] = '\0';
        strncpy(node->message, msg, sizeof(node->message) - 1);
        node->message[sizeof(node->message) - 1] = '\0';
        node->next = NULL;

        if (eventTail == NULL) {
            eventHead = node;
            eventTail = node;
        } else {
            eventTail->next = node;
            eventTail = node;
        }
    }
    fclose(file);
}

/* Log event when plant state changes */
static void OnStateChange(PlantState newState)
{
    switch (newState) {
        case PLANT_STOPPED:       LogEvent("Plant Stopped"); break;
        case FILL_TANK1:          LogEvent("State: Fill Tank 1"); break;
        case TRANSFER_TO_TANK2:   LogEvent("State: Transfer to Tank 2"); break;
        case SUPPLY_WATER:        LogEvent("State: Supply Water"); break;
    }
}

/* -------------------------------------------------------------------------- */
/* PLC Scan Cycle Functions                                                   */
/* -------------------------------------------------------------------------- */

/* Step 1: Read physical inputs into PLC memory */
static void ReadInputs(void)
{
    /* Level sensors from tank levels */
    Inputs[IN_TANK1_LOW]  = (tanks[0].level < SENSOR_LOW_LEVEL) ? 1 : 0;
    Inputs[IN_TANK1_HIGH] = (tanks[0].level >= TANK1_FILL_TARGET) ? 1 : 0;
    Inputs[IN_TANK2_LOW]  = (tanks[1].level < TANK2_SUPPLY_LOW) ? 1 : 0;
    Inputs[IN_TANK2_HIGH] = (tanks[1].level >= TANK2_FILL_TARGET) ? 1 : 0;

    /* Operator buttons */
    Inputs[IN_START] = btnStartPressed ? 1 : 0;
    Inputs[IN_STOP]  = btnStopPressed  ? 1 : 0;

    btnStartPressed = false;
    btnStopPressed  = false;
}

/* Step 2: Execute FSM and write outputs to PLC memory */
static void ExecuteStateMachine(void)
{
    /* Handle stop from any state */
    if (Inputs[IN_STOP] == 1) {
        if (currentState != PLANT_STOPPED) {
            currentState = PLANT_STOPPED;
            OnStateChange(currentState);
        }
    }

    /* Handle reset */
    if (btnResetPressed) {
        btnResetPressed = false;
        currentState = PLANT_STOPPED;
        tanks[0].level = 0.0f;
        tanks[1].level = 0.0f;
        plcCycleCount = 0;
        prevOutputs[0] = 0;
        prevOutputs[1] = 0;
        prevOutputs[2] = 0;
        prevOutputs[3] = 0;
        OnStateChange(currentState);
        LogEvent("Plant Reset");
    }

    switch (currentState) {
        case PLANT_STOPPED:
            Outputs[OUT_VALVE1] = 0;
            Outputs[OUT_PUMP]   = 0;
            Outputs[OUT_VALVE2] = 0;
            Outputs[OUT_VALVE3] = 0;

            if (Inputs[IN_START] == 1) {
                currentState = FILL_TANK1;
                OnStateChange(currentState);
                LogEvent("Plant Started");
            }
            break;

        case FILL_TANK1:
            Outputs[OUT_VALVE1] = 1;
            Outputs[OUT_PUMP]   = 0;
            Outputs[OUT_VALVE2] = 0;
            Outputs[OUT_VALVE3] = 0;

            if (Inputs[IN_TANK1_HIGH] == 1) {
                currentState = TRANSFER_TO_TANK2;
                OnStateChange(currentState);
                LogEvent("Tank1 Full");
            }
            break;

        case TRANSFER_TO_TANK2:
            Outputs[OUT_VALVE1] = 0;
            Outputs[OUT_PUMP]   = 1;
            Outputs[OUT_VALVE2] = 1;
            Outputs[OUT_VALVE3] = 0;

            if (Inputs[IN_TANK2_HIGH] == 1) {
                currentState = SUPPLY_WATER;
                OnStateChange(currentState);
                LogEvent("Tank2 Full");
            }
            break;

        case SUPPLY_WATER:
            Outputs[OUT_VALVE1] = 0;
            Outputs[OUT_PUMP]   = 0;
            Outputs[OUT_VALVE2] = 0;
            Outputs[OUT_VALVE3] = 1;

            if (Inputs[IN_TANK2_LOW] == 1) {
                plcCycleCount++;
                currentState = FILL_TANK1;
                OnStateChange(currentState);
                LogEvent("Cycle Complete - Refill Tank1");
            }
            break;
    }

    /* Log valve and pump output changes (industrial event log) */
    if (Outputs[OUT_VALVE1] != prevOutputs[0]) {
        LogEvent(Outputs[OUT_VALVE1] ? "Valve1 Opened" : "Valve1 Closed");
        prevOutputs[0] = Outputs[OUT_VALVE1];
    }
    if (Outputs[OUT_PUMP] != prevOutputs[1]) {
        LogEvent(Outputs[OUT_PUMP] ? "Pump Started" : "Pump Stopped");
        prevOutputs[1] = Outputs[OUT_PUMP];
    }
    if (Outputs[OUT_VALVE2] != prevOutputs[2]) {
        LogEvent(Outputs[OUT_VALVE2] ? "Valve2 Opened" : "Valve2 Closed");
        prevOutputs[2] = Outputs[OUT_VALVE2];
    }
    if (Outputs[OUT_VALVE3] != prevOutputs[3]) {
        LogEvent(Outputs[OUT_VALVE3] ? "Valve3 Opened" : "Valve3 Closed");
        prevOutputs[3] = Outputs[OUT_VALVE3];
    }
}

/* Step 3: Update plant physics based on PLC outputs */
static void UpdatePlant(void)
{
    float dt = GetFrameTime();
    const float fillRate   = 0.15f;
    const float pumpRate   = 0.12f;
    const float supplyRate = 0.08f;

    /* Apply outputs to components (GUI reads these, not outputs directly) */
    valves[0].open = (Outputs[OUT_VALVE1] == 1);
    valves[1].open = (Outputs[OUT_VALVE2] == 1);
    valves[2].open = (Outputs[OUT_VALVE3] == 1);
    pump.running   = (Outputs[OUT_PUMP] == 1);

    /* Fill Tank 1 through Valve 1 */
    if (valves[0].open && tanks[0].level < 1.0f) {
        tanks[0].level += fillRate * dt;
        if (tanks[0].level > 1.0f) tanks[0].level = 1.0f;
    }

    /* Transfer from Tank 1 to Tank 2 through pump and filter */
    if (pump.running && valves[1].open) {
        if (tanks[0].level > 0.0f) {
            tanks[0].level -= pumpRate * dt;
            if (tanks[0].level < 0.0f) tanks[0].level = 0.0f;
            tanks[1].level += pumpRate * 0.9f * dt;
            if (tanks[1].level > 1.0f) tanks[1].level = 1.0f;
        }
    }

    /* Supply water from Tank 2 through Valve 3 */
    if (valves[2].open && tanks[1].level > 0.0f) {
        tanks[1].level -= supplyRate * dt;
        if (tanks[1].level < 0.0f) tanks[1].level = 0.0f;
    }

    /* Animate flow dots only when pump is running */
    if (pump.running) {
        flowAnimOffset += dt * 60.0f;
        if (flowAnimOffset > 100.0f) flowAnimOffset = 0.0f;
    }
}

/* -------------------------------------------------------------------------- */
/* GUI Drawing Helpers                                                        */
/* -------------------------------------------------------------------------- */

static const char *StateName(PlantState s)
{
    switch (s) {
        case PLANT_STOPPED:       return "STOPPED";
        case FILL_TANK1:          return "FILL TANK 1";
        case TRANSFER_TO_TANK2:   return "TRANSFER";
        case SUPPLY_WATER:        return "SUPPLY WATER";
        default:                  return "UNKNOWN";
    }
}

/* FSM state name for status bar (matches enum identifiers) */
static const char *StateNameFSM(PlantState s)
{
    switch (s) {
        case PLANT_STOPPED:       return "PLANT_STOPPED";
        case FILL_TANK1:          return "FILL_TANK1";
        case TRANSFER_TO_TANK2:   return "TRANSFER_TO_TANK2";
        case SUPPLY_WATER:        return "SUPPLY_WATER";
        default:                  return "UNKNOWN";
    }
}

/* Draw a labeled panel box */
static void DrawPanel(int x, int y, int w, int h, const char *title)
{
    DrawRectangle(x, y, w, h, COL_PANEL);
    DrawRectangleLines(x, y, w, h, COL_PANEL_BD);
    DrawText(title, x + 10, y + 8, 14, COL_DIM_TEXT);
    DrawLine(x + 8, y + 28, x + w - 8, y + 28, COL_PANEL_BD);
}

/* Draw ON/OFF text from a digital input or output bit */
static const char *IoState(int bit)
{
    return (bit == 1) ? "ON" : "OFF";
}

/* Draw a sensor lamp with ON (green) / OFF (gray) indicator */
static void DrawSensorLamp(int x, int y, const char *name, int active)
{
    Color lamp = active ? COL_SENSOR_ON : COL_SENSOR_OFF;
    DrawRectangle(x, y, 14, 14, lamp);
    DrawRectangleLines(x, y, 14, 14, COL_PANEL_BD);
    DrawText(name, x + 20, y, 11, WHITE);
    DrawText(active ? "ON" : "OFF", x + 68, y, 11, active ? COL_SENSOR_ON : COL_DIM_TEXT);
}

/* Draw a pipe line between two points */
static void DrawPipe(int x1, int y1, int x2, int y2, bool flowing)
{
    DrawLineEx((Vector2){(float)x1, (float)y1}, (Vector2){(float)x2, (float)y2}, 6.0f, COL_PIPE);

    if (flowing) {
        int dots = 4;
        int i;
        for (i = 0; i < dots; i++) {
            float t = fmodf((flowAnimOffset + i * 25.0f) / 100.0f, 1.0f);
            int dx = x1 + (int)((x2 - x1) * t);
            int dy = y1 + (int)((y2 - y1) * t);
            DrawCircle(dx, dy, 4, COL_WATER);
        }
    }
}

/* Draw a tank with animated water level and equipment tag */
static void DrawTank(int x, int y, int w, int h, float level, const char *tag)
{
    DrawRectangle(x, y, w, h, COL_PIPE);
    DrawRectangleLines(x, y, w, h, COL_PANEL_BD);

    int waterH = (int)(level * (h - 4));
    if (waterH > 0) {
        DrawRectangle(x + 2, y + h - 2 - waterH, w - 4, waterH, COL_WATER);
    }

    char lvl[16];
    snprintf(lvl, sizeof(lvl), "%.0f%%", level * 100.0f);
    DrawText(lvl, x + w / 2 - MeasureText(lvl, 12) / 2, y + h / 2 - 6, 12, WHITE);
    DrawText(tag, x + w + 10, y + h / 2 - 7, 14, WHITE);
}

/* Draw a valve symbol with equipment tag */
static void DrawValve(int x, int y, bool open, const char *tag)
{
    Color c = open ? COL_VALVE_OPEN : COL_VALVE_CLOSED;
    DrawCircle(x, y, 14, c);
    DrawCircleLines(x, y, 14, COL_PANEL_BD);
    DrawText(tag, x + 22, y - 7, 14, WHITE);
    DrawText(open ? "OPEN" : "CLOSED", x - MeasureText(open ? "OPEN" : "CLOSED", 10) / 2, y - 6, 10, WHITE);
}

/* Draw pump symbol with equipment tag */
static void DrawPump(int x, int y, bool running)
{
    Color c = running ? COL_PUMP_RUN : COL_PUMP_OFF;
    DrawRectangle(x - 20, y - 15, 40, 30, c);
    DrawRectangleLines(x - 20, y - 15, 40, 30, COL_PANEL_BD);
    DrawText("P1", x - MeasureText("P1", 12) / 2, y - 6, 12, WHITE);
    DrawText(running ? "RUN" : "OFF", x + 26, y - 5, 11, running ? COL_PUMP_RUN : COL_DIM_TEXT);
}

/* Draw filter block with equipment tag */
static void DrawFilter(int x, int y, int w, int h)
{
    DrawRectangle(x, y, w, h, COL_FILTER);
    DrawRectangleLines(x, y, w, h, COL_PANEL_BD);
    DrawText("F1", x + w + 8, y + h / 2 - 7, 14, WHITE);
}

/* Draw a clickable industrial button with hover effect */
static bool DrawButton(int x, int y, int w, int h, const char *label, Color baseColor)
{
    Vector2 mouse = GetMousePosition();
    bool hover = (mouse.x >= x && mouse.x <= x + w && mouse.y >= y && mouse.y <= y + h);
    Color face = baseColor;
    if (hover) {
        face.r = (unsigned char)(baseColor.r + 25 > 255 ? 255 : baseColor.r + 25);
        face.g = (unsigned char)(baseColor.g + 25 > 255 ? 255 : baseColor.g + 25);
        face.b = (unsigned char)(baseColor.b + 25 > 255 ? 255 : baseColor.b + 25);
    }

    DrawRectangle(x, y, w, h, face);
    DrawRectangleLines(x, y, w, h, hover ? WHITE : COL_PANEL_BD);
    if (hover) DrawRectangle(x + 2, y + 2, w - 4, h - 4, (Color){255, 255, 255, 30});
    DrawText(label, x + w / 2 - MeasureText(label, 14) / 2, y + h / 2 - 7, 14, WHITE);

    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

/* Draw alarm panel with simple status messages */
static void DrawAlarmPanel(int x, int y, int w, int h)
{
    DrawPanel(x, y, w, h, "ALARMS / STATUS");

    int lineY = y + 38;
    if (currentState == PLANT_STOPPED) {
        DrawText("SYSTEM READY", x + 12, lineY, 13, COL_SENSOR_ON);
    } else {
        DrawText("PLANT RUNNING", x + 12, lineY, 13, COL_SENSOR_ON);
    }

    if (Inputs[IN_TANK2_HIGH] == 1) {
        DrawText("TANK2 HIGH LEVEL", x + 12, lineY + 22, 13, COL_WARN);
    }
    if (Inputs[IN_TANK2_LOW] == 1 && currentState != PLANT_STOPPED) {
        DrawText("LOW WATER LEVEL", x + 12, lineY + 44, 13, COL_ALARM);
    }
}

/* Draw bottom status bar */
static void DrawStatusBar(void)
{
    int barY = SCREEN_H - STATUS_H;
    char timeBuf[16];
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(timeBuf, sizeof(timeBuf), "%H:%M:%S", t);

    DrawRectangle(0, barY, SCREEN_W, STATUS_H, COL_STATUS_BAR);
    DrawLine(0, barY, SCREEN_W, barY, COL_PANEL_BD);

    const char *plantStatus = (currentState == PLANT_STOPPED) ? "STOPPED" : "RUNNING";
    const char *pumpStatus = pump.running ? "RUNNING" : "STOPPED";

    DrawText(TextFormat("Plant : %s", plantStatus), 16, barY + 10, 14, WHITE);
    DrawText(TextFormat("State : %s", StateNameFSM(currentState)), 200, barY + 10, 14, WHITE);
    DrawText(TextFormat("Cycle : %d", plcCycleCount), 520, barY + 10, 14, WHITE);
    DrawText(TextFormat("Pump  : %s", pumpStatus), 660, barY + 10, 14, WHITE);
    DrawText(TextFormat("Time  : %s", timeBuf), 900, barY + 10, 14, WHITE);
}

/* Step 4: Draw the HMI (reads plant state and PLC memory for display) */
static void DrawGUI(void)
{
    int contentBottom = SCREEN_H - STATUS_H;
    bool flowActive = pump.running;

    ClearBackground(COL_BG);

    /* Title bar */
    DrawRectangle(0, 0, SCREEN_W, TITLE_H, COL_TITLE_BAR);
    DrawLine(0, TITLE_H, SCREEN_W, TITLE_H, COL_PANEL_BD);
    DrawText("PLC Controlled Water Treatment Plant Simulator", 20, 12, 20, WHITE);
    DrawText("Finite State Machine Demonstration", 20, 36, 14, COL_DIM_TEXT);

    int cx = 200;
    int topY = TITLE_H + 12;

    /* Plant layout - vertical pipe diagram with equipment tags */
    DrawText("WATER SOURCE", cx - 55, topY, 13, COL_DIM_TEXT);
    DrawPipe(cx, topY + 18, cx, topY + 38, flowActive);

    DrawValve(cx, topY + 55, valves[0].open, "V1");
    DrawPipe(cx, topY + 70, cx, topY + 90, flowActive);

    DrawTank(cx - 40, topY + 95, 80, 70, tanks[0].level, "T1");
    DrawPipe(cx, topY + 165, cx, topY + 185, flowActive);

    DrawPump(cx, topY + 200, pump.running);
    DrawFilter(cx - 25, topY + 238, 50, 22);
    DrawPipe(cx, topY + 260, cx, topY + 280, flowActive);

    DrawValve(cx, topY + 295, valves[1].open, "V2");
    DrawPipe(cx, topY + 310, cx, topY + 330, flowActive);

    DrawTank(cx - 40, topY + 335, 80, 70, tanks[1].level, "T2");
    DrawPipe(cx, topY + 405, cx, topY + 425, flowActive);

    DrawValve(cx, topY + 440, valves[2].open, "V3");
    DrawPipe(cx, topY + 455, cx, topY + 475, flowActive);

    DrawText("WATER OUTLET", cx - 55, topY + 485, 13, COL_DIM_TEXT);

    int px = 400;
    int panelH = contentBottom - topY - 10;

    /* Process status panel */
    DrawPanel(px, topY, 300, 130, "PROCESS STATUS");
    DrawText(TextFormat("Mode: %s", StateName(currentState)), px + 12, topY + 40, 13, WHITE);
    DrawText(TextFormat("Tank T1: %.0f%%", tanks[0].level * 100), px + 12, topY + 62, 13, WHITE);
    DrawText(TextFormat("Tank T2: %.0f%%", tanks[1].level * 100), px + 12, topY + 84, 13, WHITE);
    DrawText(TextFormat("V1:%s  V2:%s  V3:%s",
        valves[0].open ? "OPEN" : "CLOSED",
        valves[1].open ? "OPEN" : "CLOSED",
        valves[2].open ? "OPEN" : "CLOSED"), px + 12, topY + 106, 12, COL_DIM_TEXT);

    /* Sensor indicators panel */
    DrawPanel(px, topY + 140, 300, 110, "LEVEL SENSORS");
    DrawText("T1", px + 12, topY + 168, 12, COL_DIM_TEXT);
    DrawSensorLamp(px + 40, topY + 166, "LOW",  Inputs[IN_TANK1_LOW]);
    DrawSensorLamp(px + 160, topY + 166, "HIGH", Inputs[IN_TANK1_HIGH]);
    DrawText("T2", px + 12, topY + 198, 12, COL_DIM_TEXT);
    DrawSensorLamp(px + 40, topY + 196, "LOW",  Inputs[IN_TANK2_LOW]);
    DrawSensorLamp(px + 160, topY + 196, "HIGH", Inputs[IN_TANK2_HIGH]);

    /* PLC I/O panel */
    DrawPanel(px, topY + 260, 300, 200, "PLC I/O MONITOR");

    DrawText("INPUTS", px + 12, topY + 292, 13, COL_DIM_TEXT);
    DrawText(TextFormat("Tank1 Low   %s", IoState(Inputs[IN_TANK1_LOW])),  px + 12, topY + 312, 12, WHITE);
    DrawText(TextFormat("Tank1 High  %s", IoState(Inputs[IN_TANK1_HIGH])), px + 12, topY + 330, 12, WHITE);
    DrawText(TextFormat("Tank2 Low   %s", IoState(Inputs[IN_TANK2_LOW])),  px + 12, topY + 348, 12, WHITE);
    DrawText(TextFormat("Tank2 High  %s", IoState(Inputs[IN_TANK2_HIGH])), px + 12, topY + 366, 12, WHITE);
    DrawText(TextFormat("Start Btn   %s", IoState(Inputs[IN_START])),       px + 12, topY + 384, 12, WHITE);
    DrawText(TextFormat("Stop Btn    %s", IoState(Inputs[IN_STOP])),        px + 12, topY + 402, 12, WHITE);

    DrawText("OUTPUTS", px + 155, topY + 292, 13, COL_DIM_TEXT);
    DrawText(TextFormat("Valve1  %s", IoState(Outputs[OUT_VALVE1])), px + 155, topY + 312, 12, WHITE);
    DrawText(TextFormat("Pump    %s", IoState(Outputs[OUT_PUMP])),   px + 155, topY + 330, 12, WHITE);
    DrawText(TextFormat("Valve2  %s", IoState(Outputs[OUT_VALVE2])), px + 155, topY + 348, 12, WHITE);
    DrawText(TextFormat("Valve3  %s", IoState(Outputs[OUT_VALVE3])), px + 155, topY + 366, 12, WHITE);

    /* Alarm panel */
    DrawAlarmPanel(px, topY + 470, 300, 90);

    /* Operator buttons */
    int btnY = contentBottom - 48;
    if (DrawButton(px, btnY, 90, 36, "START", COL_BTN_START))
        btnStartPressed = true;
    if (DrawButton(px + 100, btnY, 90, 36, "STOP", COL_BTN_STOP))
        btnStopPressed = true;
    if (DrawButton(px + 200, btnY, 90, 36, "RESET", COL_BTN_RESET))
        btnResetPressed = true;

    /* Event history - latest 5 events, newest at top */
    DrawPanel(720, topY, 540, panelH, "EVENT HISTORY");

    EventNode *recent[5];
    int total = 0;
    EventNode *cur = eventHead;
    while (cur != NULL) {
        total++;
        cur = cur->next;
    }

    int n = 0;
    int skip = (total > 5) ? total - 5 : 0;
    cur = eventHead;
    int idx = 0;
    while (cur != NULL) {
        if (idx >= skip) {
            recent[n] = cur;
            n++;
        }
        idx++;
        cur = cur->next;
    }

    int row;
    for (row = 0; row < n; row++) {
        EventNode *ev = recent[n - 1 - row];
        int y = topY + 38 + row * 24;
        DrawText(TextFormat("[%s] %s", ev->timestamp, ev->message), 732, y, 12, COL_DIM_TEXT);
    }

    DrawStatusBar();
}

/* -------------------------------------------------------------------------- */
/* Main Entry Point                                                           */
/* -------------------------------------------------------------------------- */

int main(void)
{
    /* Initialize plant components */
    tanks[0].level = 0.0f;
    tanks[0].capacity = 1000.0f;
    tanks[1].level = 0.0f;
    tanks[1].capacity = 1000.0f;
    pump.running = false;
    valves[0].open = false;
    valves[1].open = false;
    valves[2].open = false;

    /* Load previous event history from file */
    LoadHistoryFromFile();
    LogEvent("Simulator Started");

    InitWindow(SCREEN_W, SCREEN_H, "PLC Water Treatment Plant Simulator");
    SetTargetFPS(60);

    /* Main loop - imitates PLC scan cycle every frame */
    while (!WindowShouldClose()) {
        ReadInputs();
        ExecuteStateMachine();
        UpdatePlant();

        BeginDrawing();
        DrawGUI();
        EndDrawing();
    }

    /* Save event log on exit */
    LogEvent("Simulator Closed");
    SaveHistoryToFile();
    FreeEventList();

    CloseWindow();
    return 0;
}
