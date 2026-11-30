/*
 * Bubble Shooter: aim with the mouse or trackpad, click to shoot.
 * Match 3 or more of the same SHAPE to pop them.
 * Each bubble has a shape inside, so you do not need to tell colors apart.
 */

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "GameObject.h"
#include "ObjectPool.h" // Milestone 5 Section 1: memory pool
#include "Components.h"
#include "GameObjectOps.h"
#include "Physics.h"
#include "Collision.h"
#include "Input.h"
#include "Timeline.h"
#include "EventManager.h"
#include "InputChords.h" // Milestone 5 Section 2: chords

// Basic numbers
const int   W = 640;                // Window width
const int   H = 760;                // Window height
const float R = 20.0f;              // Bubble radius
const float D = 40.0f;              // Bubble width (2 * R)
const int   COLS = 15;              // Bubbles in a wide row
const int   ROWS = 16;              // Most rows the grid can hold
const float LEFT = 20.0f;           // Left wall x
const float PLAY_W = 600.0f;        // Play area width
const float TOP = 64.0f;            // Top of play area (under the score bar)
const float ROW_H = 35.0f;          // Space between rows
const float SX = W / 2.0f;          // Shooter x
const float SY = H - 70.0f;         // Shooter y
const float NX = SX - 150.0f;       // Next bubble x
const float SHOT_SPEED = 900.0f;    // Flying bubble speed (pixels per second)
const float PI_F = 3.14159265f;
const float AIM_MIN = 0.20f;        // Lowest aim angle (radians)
const float AIM_MAX = PI_F - 0.20f; // Lowest aim angle on the left (radians)

const int KINDS = 5; // Five shapes
const int BOMB = 5;  // Special bomb bubble

// Easy and hard settings
struct Mode {
    const char* name;
    int   colors;    // how many shapes are used
    int   startRows; // rows at the start
    int   dropEvery; // misses before the ceiling drops
    float lineY;     // danger line (bubbles below it end the game)
    bool  guide;     // show the dotted aim line
    float timer;     // seconds per shot (0 = no timer)
    int   bombNeed;  // shots needed to charge the bomb
};

const Mode MODES[2] = {
    {"EASY", 4, 5, 7, H - 170.0f, true,  0.0f,  6},
    {"HARD", 5, 6, 5, H - 290.0f, false, 10.0f, 8}
};

// Colors that are easy to tell apart
const SDL_Color KIND_COLORS[KINDS] = {
    {230, 159, 0, 255},  // orange
    {86, 180, 233, 255}, // sky blue
    {0, 158, 115, 255},  // green
    {240, 228, 66, 255}, // yellow
    {204, 121, 167, 255} // pink
};

enum GameState { TITLE, PLAYING, GAME_OVER, WIN };

// Extra data stored on each bubble
struct BubbleComponent : public Component {
    int   kind = 0; // 0-4 shape, 5 bomb
    int   row = -1;
    int   col = -1;
    int   fx = 0;   // 0 = none, 1 = popping, 2 = falling
    float t = 0.0f; // Time spent in the effect
};

using BubblePool = ObjectPool<GameObject>;

// Random number from 0.0 to 1.0
float rand01() { return (float)rand() / (float)RAND_MAX; }

// Make a temporary box around a center point for hit checks
GameObject makeHitbox(float cx, float cy, float w, float h) {
    GameObject box("hitbox");
    box.addComponent<TransformComponent>(cx - w * 0.5f, cy - h * 0.5f, w, h);
    box.addComponent<CollidableComponent>();
    return box;
}

// Get a bubble's shape/type ID
int kindOf(const GameObject& o) {
    auto* b = o.getComponent<BubbleComponent>();
    return b ? b->kind : 0;
}

// Check if a point is inside a rectangle
bool pointIn(const SDL_FRect& r, float x, float y) {
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

// Convert 0-255 RGBA values into SDL_FColor
SDL_FColor fcol(int r, int g, int b, int a = 255) {
    return SDL_FColor{r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f};
}

struct Game {
    SDL_Window*   window = nullptr;
    SDL_Renderer* renderer = nullptr;

    Physics physics{900.0f}; // gravity for falling bubbles
    Timeline timeline{1.0};  // game clock (milliseconds)
    EventManager events;     // event queue and listeners
    GameState state = TITLE;

    int   modeIdx = 0;       // 0 = easy, 1 = hard
    int   score = 0;
    int   high[2] = {0, 0};  // best score for each mode

    // Milestone 5 Section 1: all bubbles live in this pool.
    static constexpr std::size_t POOL_SIZE = 320;
    BubblePool pool{POOL_SIZE};
    BubblePool::Handle grid[ROWS][COLS];     // bubbles stuck to the top
    BubblePool::Handle current;              // bubble in the shooter
    BubblePool::Handle next;                 // bubble waiting
    BubblePool::Handle shot;                 // bubble in the air
    std::vector<BubblePool::Handle> effects; // popping or falling bubbles
    int nextId = 0;

    int   rowParity = 0; // flips each time a new row is added on top
    float aimAngle = PI_F / 2; // straight up at the start
    float lastMx = -1, lastMy = -1; // last mouse position checked
    int   missCount = 0; // shots that did not pop anything
    float shotTimer = 0; // time left before ceiling drops (hard mode)
    int   bombCharge = 0; // shots counted toward the bomb
    bool  bombArmed = false; // true when current bubble is a bomb
    std::string flashText; // short message shown on screen
    float flashTime = 0; // how long the message stays up
    float animClock = 0; // timer for title screen bobbing
    int   lastMode = 0; // mode started most recently

    // Milestone 5 Section 2: chord detector uses the keyboard through Input.
    ChordDetector chords{events, [](int key) { return Input::isKeyPressed(static_cast<SDL_Scancode>(key)); }};

    const Mode& mode() const { return MODES[modeIdx]; }

    /* Events */
    // Queue an event with the current game time
    void emitEvent(EventType type, const std::string& detail,
                   float x = 0.0f, float y = 0.0f,
                   EventPriority prio = EventPriority::Normal,
                   int sourceId = 0, int targetId = 0) {
        GameEvent ev;
        ev.type = type;
        ev.priority = prio;
        ev.timestamp = timeline.getTime();
        ev.sourceId = sourceId;
        ev.targetId = targetId;
        ev.detail = detail;
        ev.x = x;
        ev.y = y;
        events.raise(std::move(ev));
    }

    // Add points and update the high score for this mode
    void addScore(int n) {
        score += n;
        if (score > high[modeIdx]) high[modeIdx] = score;
    }

    // Show a short message on screen for 2 seconds
    void flash(const std::string& text) {
        flashText = text;
        flashTime = 2.0f;
    }

    // Listen for events and react to them
    void setupEvents() {
        // Input: mouse clicks and keys become events, then these run the action.
        events.subscribe(EventType::Input, [this](const GameEvent& e) {
            std::cout << "[t=" << e.timestamp << "] Input: " << e.detail << "\n";
            if (state != PLAYING || timeline.isPaused()) return;
            if (e.detail == "shoot") fire();
            else if (e.detail == "swap") swapBubbles();
        });
        events.subscribe(EventType::Spawn, [](const GameEvent& e) {
            std::cout << "[t=" << e.timestamp << "] Spawn: " << e.detail << "\n";
        });
        events.subscribe(EventType::Collision, [](const GameEvent& e) {
            std::cout << "[t=" << e.timestamp << "] Collision: " << e.detail << "\n";
        });
        // Death: bubbles popped, bubbles dropped, game over. Score is added here.
        events.subscribe(EventType::Death, [this](const GameEvent& e) {
            std::cout << "[t=" << e.timestamp << "] Death: " << e.detail << "\n";
            if (e.detail == "Bubbles popped") addScore((int)e.x * 10);
            else if (e.detail == "Bubbles dropped") addScore((int)e.x * 20);
        });

        // Chord: A + D together arms the bomb (A and D alone nudge the aim).
        chords.addChord("bomb", {SDL_SCANCODE_A, SDL_SCANCODE_D}, 120);
        events.subscribe(EventType::InputChord, [this](const GameEvent& e) {
            if (state != PLAYING || timeline.isPaused()) return;
            if (e.detail != "bomb") return;
            std::cout << "[t=" << e.timestamp << "] Chord: bomb\n";
            if (bombArmed) return;
            if (bombCharge < mode().bombNeed) {
                flash("Bomb needs " + std::to_string(mode().bombNeed - bombCharge) + " more shots");
                return;
            }
            if (!current) return;
            auto* b = current->getComponent<BubbleComponent>();
            if (b) b->kind = BOMB;
            bombArmed = true;
            bombCharge = 0;
            flash("Bomb ready! It blasts bubbles near it.");
        });
    }

    /* High score file */
    // Load saved best scores if the file exists
    void loadHighScores() {
        FILE* f = fopen("bubble_shooter_highscore.txt", "r");
        if (!f) return;
        int a = 0, b = 0;
        if (fscanf(f, "%d %d", &a, &b) == 2) { high[0] = a; high[1] = b; }
        fclose(f);
    }

    // Save best scores for easy and hard mode
    void saveHighScores() {
        FILE* f = fopen("bubble_shooter_highscore.txt", "w");
        if (!f) return;
        fprintf(f, "%d %d\n", high[0], high[1]);
        fclose(f);
    }

    /* Setup */
    // Start SDL, create the window and renderer, and load high scores
    bool init() {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            SDL_Log("SDL_Init failed: %s", SDL_GetError());
            return false;
        }
        window = SDL_CreateWindow("Bubble Shooter", W, H, 0);
        if (!window) {
            SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
            return false;
        }
        renderer = SDL_CreateRenderer(window, nullptr);
        if (!renderer) {
            SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
            return false;
        }
        SDL_SetRenderVSync(renderer, 1);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

        std::cout << "[Memory pool] Reserved " << pool.capacity()
                  << " GameObject slots for bubbles\n";
        loadHighScores();
        setupEvents();
        timeline.getDeltaTime(); // clear first frame time
        return true;
    }

    // Save scores and shut down SDL cleanly
    void cleanup() {
        saveHighScores();
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window)   SDL_DestroyWindow(window);
        SDL_Quit();
    }

    /* Grid helpers */
    // Odd rows are pushed right by half a bubble
    bool shifted(int r) const { return ((r + rowParity) & 1) != 0; }
    int  colsIn(int r) const { return shifted(r) ? COLS - 1 : COLS; }
    float cellX(int r, int c) const { return LEFT + R + (shifted(r) ? R : 0.0f) + c * D; }
    float cellY(int r) const { return TOP + R + r * ROW_H; }

    // Fill out[] with the cells touching (r, c). Returns how many.
    int neighbors(int r, int c, int out[6][2]) const {
        int n = 0;
        auto add = [&](int rr, int cc) {
            if (rr < 0 || rr >= ROWS || cc < 0 || cc >= colsIn(rr)) return;
            out[n][0] = rr;
            out[n][1] = cc;
            n++;
        };
        add(r, c - 1);
        add(r, c + 1);
        int a = shifted(r) ? c : c - 1;
        for (int dr = -1; dr <= 1; dr += 2) {
            add(r + dr, a);
            add(r + dr, a + 1);
        }
        return n;
    }

    // True when no bubbles are left on the grid
    bool gridEmpty() const {
        for (int r = 0; r < ROWS; r++)
            for (int c = 0; c < COLS; c++)
                if (grid[r][c]) return false;
        return true;
    }

    // Make a bubble from the pool (null if the pool is full)
    BubblePool::Handle makeBubble(int kind) {
        auto obj = pool.acquire("bubble", ++nextId);
        if (!obj) return obj;
        obj->addComponent<TransformComponent>(0.0f, 0.0f, D, D);
        obj->addComponent<CollidableComponent>();
        obj->addComponent<BubbleComponent>().kind = kind;
        return obj;
    }

    // Position and read helpers using a bubble's center
    void setCenter(GameObject& o, float cx, float cy) { go::setPosition(o, cx - R, cy - R); }
    float centerX(const GameObject& o) const { return go::getX(o) + R; }
    float centerY(const GameObject& o) const { return go::getY(o) + R; }

    // Put every grid bubble at its cell
    void layoutGrid() {
        for (int r = 0; r < ROWS; r++) {
            for (int c = 0; c < COLS; c++) {
                if (!grid[r][c]) continue;
                setCenter(*grid[r][c], cellX(r, c), cellY(r));
                auto* b = grid[r][c]->getComponent<BubbleComponent>();
                if (b) { b->row = r; b->col = c; }
            }
        }
    }

    // Pick a shape that is still on the board (so every shot can help)
    int pickKind() {
        bool present[KINDS] = {false};
        int count = 0;
        for (int r = 0; r < ROWS; r++) {
            for (int c = 0; c < COLS; c++) {
                if (!grid[r][c]) continue;
                int k = kindOf(*grid[r][c]);
                if (k < KINDS && !present[k]) { present[k] = true; count++; }
            }
        }
        if (count == 0) return rand() % mode().colors;
        int pick = rand() % count;
        for (int k = 0; k < KINDS; k++) {
            if (present[k]) {
                if (pick == 0) return k;
                pick--;
            }
        }
        return 0;
    }

    // Fill one row with random shapes for the active mode
    void fillRow(int r) {
        for (int c = 0; c < colsIn(r); c++) {
            grid[r][c] = makeBubble(rand() % mode().colors);
        }
    }

    // Get the shooter ready: next becomes current, make a new next.
    void reloadBubbles() {
        if (!current) current = std::move(next);
        if (!current) current = makeBubble(pickKind());
        next = makeBubble(pickKind());
        if (current) setCenter(*current, SX, SY);
        if (next)    setCenter(*next, NX, SY);
        if (current) {
            emitEvent(EventType::Spawn, "New bubble in the shooter", SX, SY,
                      EventPriority::Low, current->getId());
        }
    }

    // Start a game in mode m (0 = easy, 1 = hard)
    void startGame(int m) {
        modeIdx = m;
        lastMode = m;
        newGame();
    }

    // Reset board, score, and timers for a fresh round
    void newGame() {
        for (int r = 0; r < ROWS; r++)
            for (int c = 0; c < COLS; c++) grid[r][c].reset();
        effects.clear();
        shot.reset();
        current.reset();
        next.reset();

        rowParity = 0;
        score = 0;
        missCount = 0;
        bombCharge = 0;
        bombArmed = false;
        shotTimer = mode().timer;
        flashTime = 0;
        aimAngle = PI_F / 2;
        chords.reset();
        if (timeline.isPaused()) timeline.unpause();

        for (int r = 0; r < mode().startRows; r++) fillRow(r);
        layoutGrid();
        reloadBubbles();
        state = PLAYING;

        emitEvent(EventType::Spawn, std::string("Board ready (") + mode().name + ")", W / 2.0f, TOP);
        std::cout << "[Memory pool] In use: " << pool.inUse() << "/" << pool.capacity() << "\n";
    }

    /* Actions */
    // Swap the active bubble with the waiting one
    void swapBubbles() {
        if (shot || !current || !next) return;
        std::swap(current, next);
        setCenter(*current, SX, SY);
        setCenter(*next, NX, SY);
    }

    // Launch the current bubble along aimAngle
    void fire() {
        if (shot || !current) return;
        bool isBomb = kindOf(*current) == BOMB;
        shot = std::move(current);
        auto& v = shot->addComponent<VelocityComponent>();
        v.vx = std::cos(aimAngle) * SHOT_SPEED;
        v.vy = -std::sin(aimAngle) * SHOT_SPEED;
        setCenter(*shot, SX, SY);
        if (isBomb) bombArmed = false;
        if (bombCharge < mode().bombNeed) bombCharge++;
        shotTimer = mode().timer;
        reloadBubbles();
    }

    // Find the closest empty cell that touches the top or another bubble
    bool bestCell(float px, float py, int& br, int& bc) const {
        float best = 1e9f;
        bool found = false;
        for (int r = 0; r < ROWS; r++) {
            for (int c = 0; c < colsIn(r); c++) {
                if (grid[r][c]) continue;
                bool ok = (r == 0);
                if (!ok) {
                    int nb[6][2];
                    int n = neighbors(r, c, nb);
                    for (int i = 0; i < n; i++) {
                        if (grid[nb[i][0]][nb[i][1]]) { ok = true; break; }
                    }
                }
                if (!ok) continue;
                float dx = cellX(r, c) - px;
                float dy = cellY(r) - py;
                float d = dx * dx + dy * dy;
                if (d < best) { best = d; br = r; bc = c; found = true; }
            }
        }
        return found;
    }

    // Move a bubble from the grid into the effects list
    void popBubble(int r, int c, int fx) {
        auto h = std::move(grid[r][c]);
        auto* b = h->getComponent<BubbleComponent>();
        if (b) { b->fx = fx; b->t = 0; }
        if (fx == 2) { // falling: gravity from the engine Physics
            h->addComponent<GravityComponent>();
            auto& v = h->addComponent<VelocityComponent>();
            v.vx = (rand01() - 0.5f) * 160.0f;
            v.vy = -120.0f - rand01() * 80.0f;
        }
        effects.push_back(std::move(h));
    }

    // Pop the group of same shapes that touches (r, c), if 3 or more
    int matchAt(int r, int c) {
        int kind = kindOf(*grid[r][c]);
        bool seen[ROWS][COLS] = {};
        std::vector<std::pair<int, int>> stack, group;
        stack.push_back({r, c});
        seen[r][c] = true;
        while (!stack.empty()) {
            auto cur = stack.back();
            stack.pop_back();
            group.push_back(cur);
            int nb[6][2];
            int n = neighbors(cur.first, cur.second, nb);
            for (int i = 0; i < n; i++) {
                int rr = nb[i][0], cc = nb[i][1];
                if (seen[rr][cc] || !grid[rr][cc]) continue;
                if (kindOf(*grid[rr][cc]) != kind) continue;
                seen[rr][cc] = true;
                stack.push_back({rr, cc});
            }
        }
        if (group.size() < 3) return 0;
        float ex = cellX(r, c), ey = cellY(r);
        for (auto& g : group) popBubble(g.first, g.second, 1);
        emitEvent(EventType::Death, "Bubbles popped", (float)group.size(), ey,
                  EventPriority::Normal, (int)ex);
        return (int)group.size();
    }

    // Bomb: pop every bubble close to the bomb.
    int explode(int r, int c) {
        float bx = cellX(r, c), by = cellY(r);
        int count = 0;
        for (int rr = 0; rr < ROWS; rr++) {
            for (int cc = 0; cc < colsIn(rr); cc++) {
                if (!grid[rr][cc]) continue;
                float dx = cellX(rr, cc) - bx;
                float dy = cellY(rr) - by;
                if (dx * dx + dy * dy <= 100.0f * 100.0f) {
                    popBubble(rr, cc, 1);
                    count++;
                }
            }
        }
        emitEvent(EventType::Collision, "Bomb blast", bx, by);
        emitEvent(EventType::Death, "Bubbles popped", (float)count, by);
        return count;
    }

    // Bubbles that no longer touch the top fall down
    int dropFloating() {
        bool linked[ROWS][COLS] = {};
        std::vector<std::pair<int, int>> stack;
        for (int c = 0; c < colsIn(0); c++) {
            if (grid[0][c]) { linked[0][c] = true; stack.push_back({0, c}); }
        }
        while (!stack.empty()) {
            auto cur = stack.back();
            stack.pop_back();
            int nb[6][2];
            int n = neighbors(cur.first, cur.second, nb);
            for (int i = 0; i < n; i++) {
                int rr = nb[i][0], cc = nb[i][1];
                if (linked[rr][cc] || !grid[rr][cc]) continue;
                linked[rr][cc] = true;
                stack.push_back({rr, cc});
            }
        }
        int count = 0;
        for (int r = 0; r < ROWS; r++) {
            for (int c = 0; c < colsIn(r); c++) {
                if (grid[r][c] && !linked[r][c]) {
                    popBubble(r, c, 2);
                    count++;
                }
            }
        }
        if (count > 0) {
            emitEvent(EventType::Death, "Bubbles dropped", (float)count, 0.0f);
        }
        return count;
    }

    // Add a new row on top and push everything down
    void pushRow() {
        for (int c = 0; c < COLS; c++) {
            if (grid[ROWS - 1][c]) { gameOver(); return; }
        }
        for (int r = ROWS - 1; r >= 1; r--)
            for (int c = 0; c < COLS; c++) grid[r][c] = std::move(grid[r - 1][c]);
        rowParity ^= 1; // keeps old rows in the same x spot
        fillRow(0);
        layoutGrid();
        emitEvent(EventType::Spawn, "New row on top", W / 2.0f, TOP);
        flash("The ceiling dropped!");
        checkDanger();
    }

    // Game over if any bubble crosses the danger line
    void checkDanger() {
        if (state != PLAYING) return;
        for (int r = 0; r < ROWS; r++) {
            for (int c = 0; c < COLS; c++) {
                if (grid[r][c] && go::getY(*grid[r][c]) + D >= mode().lineY) {
                    gameOver();
                    return;
                }
            }
        }
    }

    // End the round in defeat and save high scores
    void gameOver() {
        if (state != PLAYING) return;
        state = GAME_OVER;
        shot.reset();
        saveHighScores();
        emitEvent(EventType::Death, "Game over", 0.0f, 0.0f, EventPriority::Critical);
    }

    // The flying bubble stops: snap it to the grid and check matches
    void landShot() {
        float cx = centerX(*shot), cy = centerY(*shot);
        int r = 0, c = 0;
        if (!bestCell(cx, cy, r, c)) { gameOver(); return; }

        int kind = kindOf(*shot);
        int id = shot->getId();
        shot->removeComponent<VelocityComponent>();
        grid[r][c] = std::move(shot);
        setCenter(*grid[r][c], cellX(r, c), cellY(r));
        auto* b = grid[r][c]->getComponent<BubbleComponent>();
        if (b) { b->row = r; b->col = c; }
        emitEvent(EventType::Collision,
                  "Bubble landed at row " + std::to_string(r) + ", col " + std::to_string(c),
                  cx, cy, EventPriority::Normal, id);

        int popped = (kind == BOMB) ? explode(r, c) : matchAt(r, c);
        if (popped > 0) {
            dropFloating();
            missCount = 0;
        } else {
            missCount++;
        }

        if (gridEmpty()) {
            addScore(200); // clear bonus
            state = WIN;
            saveHighScores();
            emitEvent(EventType::Death, "Board cleared", 0.0f, 0.0f, EventPriority::High);
            return;
        }
        if (missCount >= mode().dropEvery) {
            missCount = 0;
            pushRow();
        }
        checkDanger();
    }

    /* Update */
    // Set the aim from a point on screen
    void aimAt(float mx, float my) {
        float a = std::atan2(-(my - SY), mx - SX);
        if (a < 0) a = (mx < SX) ? AIM_MAX : AIM_MIN; // mouse below the shooter
        aimAngle = std::max(AIM_MIN, std::min(AIM_MAX, a));
    }

    // Move the flying bubble in small steps so it never skips a bubble
    void updateShot(float dt) {
        auto* tr = shot->getComponent<TransformComponent>();
        auto* v = shot->getComponent<VelocityComponent>();
        if (!tr || !v) return;

        float cx = tr->x + R, cy = tr->y + R;
        int steps = std::max(1, (int)std::ceil(SHOT_SPEED * dt / 4.0f));
        float sdt = dt / steps;
        bool land = false;

        for (int i = 0; i < steps && !land; i++) {
            cx += v->vx * sdt;
            cy += v->vy * sdt;

            // Bounce off the side walls
            if (cx < LEFT + R) { cx = LEFT + R; v->vx = -v->vx; }
            if (cx > LEFT + PLAY_W - R) { cx = LEFT + PLAY_W - R; v->vx = -v->vx; }

            // Stop at the ceiling
            if (cy <= TOP + R) { cy = TOP + R; land = true; break; }

            // Stop when touching a grid bubble (engine collision check)
            GameObject shotBox = makeHitbox(cx, cy, 34.0f, 34.0f);
            for (int r = 0; r < ROWS && !land; r++) {
                for (int c = 0; c < colsIn(r) && !land; c++) {
                    if (!grid[r][c]) continue;
                    float dx = cellX(r, c) - cx, dy = cellY(r) - cy;
                    if (dx * dx + dy * dy > 46.0f * 46.0f) continue; // too far, skip
                    GameObject bubbleBox = makeHitbox(cellX(r, c), cellY(r), 34.0f, 34.0f);
                    if (Collision::checkCollision(shotBox, bubbleBox)) land = true;
                }
            }
        }
        tr->x = cx - R;
        tr->y = cy - R;
        if (land) landShot();
    }

    // Advance popping and falling bubble animations and remove finished ones
    void updateEffects(float dt) {
        for (auto& h : effects) {
            auto* b = h->getComponent<BubbleComponent>();
            if (!b) continue;
            b->t += dt;
            if (b->fx == 2) physics.update(*h, dt);
        }
        effects.erase(
            std::remove_if(effects.begin(), effects.end(), [](const BubblePool::Handle& h) {
                auto* b = h->getComponent<BubbleComponent>();
                if (!b) return true;
                if (b->fx == 1) return b->t > 0.25f;
                return go::getY(*h) > H + 50.0f;
            }),
            effects.end());
    }

    // Step timers, aiming, chords, shots, and hard-mode ceiling timer
    void update(float dt) {
        if (timeline.isPaused()) return;
        animClock += dt;
        if (flashTime > 0) flashTime -= dt;
        updateEffects(dt);
        if (state != PLAYING) return;

        // Aim with the mouse. A and D nudge the aim too.
        float mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        if (mx != lastMx || my != lastMy) {
            aimAt(mx, my);
            lastMx = mx;
            lastMy = my;
        }
        if (Input::isKeyPressed(SDL_SCANCODE_A)) aimAngle += 1.8f * dt;
        if (Input::isKeyPressed(SDL_SCANCODE_D)) aimAngle -= 1.8f * dt;
        aimAngle = std::max(AIM_MIN, std::min(AIM_MAX, aimAngle));

        // Look for the A + D chord. It is raised as an InputChord event.
        chords.update(timeline.getTime());

        if (shot) {
            updateShot(dt);
        } else if (mode().timer > 0) {
            // Hard mode: too slow and the ceiling drops.
            shotTimer -= dt;
            if (shotTimer <= 0) {
                shotTimer = mode().timer;
                flash("Too slow!");
                pushRow();
            }
        }
    }

    /* Input */
    SDL_FRect easyBtn{60, 410, 240, 110};
    SDL_FRect hardBtn{340, 410, 240, 110};

    // Handle keyboard shortcuts for menus, pause, shooting, and swapping
    void handleKeyDown(SDL_Keycode k, bool& running) {
        if (k == SDLK_ESCAPE) running = false;

        if (state == TITLE) {
            if (k == SDLK_1) startGame(0);
            if (k == SDLK_2) startGame(1);
            if (k == SDLK_RETURN) startGame(lastMode);
            return;
        }
        if (state == GAME_OVER || state == WIN) {
            if (k == SDLK_RETURN) state = TITLE;
            return;
        }
        if (k == SDLK_P) {
            if (timeline.isPaused()) timeline.unpause();
            else timeline.pause();
            emitEvent(EventType::Input, timeline.isPaused() ? "Paused game" : "Unpaused game",
                      0, 0, EventPriority::High);
        }
        if (k == SDLK_M) {
            if (timeline.isPaused()) timeline.unpause();
            state = TITLE;
        }
        if (k == SDLK_SPACE) emitEvent(EventType::Input, "shoot", 0, 0, EventPriority::High);
        if (k == SDLK_S)     emitEvent(EventType::Input, "swap", 0, 0, EventPriority::High);
    }

    // Handle mouse clicks on title buttons, end screens, or the playfield
    void handleMouseDown(Uint8 button, float x, float y) {
        if (state == TITLE) {
            if (button == SDL_BUTTON_LEFT) {
                if (pointIn(easyBtn, x, y)) startGame(0);
                else if (pointIn(hardBtn, x, y)) startGame(1);
            }
            return;
        }
        if (state == GAME_OVER || state == WIN) {
            if (button == SDL_BUTTON_LEFT) state = TITLE;
            return;
        }
        if (button == SDL_BUTTON_LEFT)
            emitEvent(EventType::Input, "shoot", x, y, EventPriority::High);
        if (button == SDL_BUTTON_RIGHT)
            emitEvent(EventType::Input, "swap", x, y, EventPriority::High);
    }

    /* Drawing */
    // Set the active SDL draw color
    void setDraw(int r, int g, int b, int a = 255) { SDL_SetRenderDrawColor(renderer, r, g, b, a); }

    // Draw a filled circle using a triangle fan
    void fillCircle(float cx, float cy, float r, SDL_FColor c) {
        const int N = 28;
        SDL_Vertex v[N + 1];
        int idx[N * 3];
        v[0] = SDL_Vertex{{cx, cy}, c, {0, 0}};
        for (int i = 0; i < N; i++) {
            float a = 2.0f * PI_F * i / N;
            v[i + 1] = SDL_Vertex{{cx + std::cos(a) * r, cy + std::sin(a) * r}, c, {0, 0}};
            idx[i * 3] = 0;
            idx[i * 3 + 1] = i + 1;
            idx[i * 3 + 2] = 1 + (i + 1) % N;
        }
        SDL_RenderGeometry(renderer, nullptr, v, N + 1, idx, N * 3);
    }

    // Draw a circle outline
    void ring(float cx, float cy, float r, SDL_Color c) {
        const int N = 28;
        SDL_FPoint p[N + 1];
        for (int i = 0; i <= N; i++) {
            float a = 2.0f * PI_F * i / N;
            p[i] = SDL_FPoint{cx + std::cos(a) * r, cy + std::sin(a) * r};
        }
        SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
        SDL_RenderLines(renderer, p, N + 1);
    }

    // Fill a convex shape (fan from the first point)
    void fillPoly(const std::vector<SDL_FPoint>& pts, SDL_FColor c) {
        int n = (int)pts.size();
        std::vector<SDL_Vertex> v(n);
        std::vector<int> idx;
        for (int i = 0; i < n; i++) v[i] = SDL_Vertex{pts[i], c, {0, 0}};
        for (int i = 1; i + 1 < n; i++) {
            idx.push_back(0);
            idx.push_back(i);
            idx.push_back(i + 1);
        }
        SDL_RenderGeometry(renderer, nullptr, v.data(), n, idx.data(), (int)idx.size());
    }

    // Draw a filled rectangle
    void fillBox(float x, float y, float w, float h, SDL_FColor c) {
        fillPoly({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}, c);
    }

    // The shape inside a bubble: 0 circle, 1 square, 2 triangle, 3 diamond, 4 plus
    void drawShape(int kind, float cx, float cy, float s, SDL_FColor c) {
        switch (kind) {
            case 0: fillCircle(cx, cy, s * 0.85f, c); break;
            case 1: fillBox(cx - s * 0.8f, cy - s * 0.8f, s * 1.6f, s * 1.6f, c); break;
            case 2: fillPoly({{cx, cy - s}, {cx + s * 0.95f, cy + s * 0.75f},
                              {cx - s * 0.95f, cy + s * 0.75f}}, c); break;
            case 3: fillPoly({{cx, cy - s * 1.1f}, {cx + s, cy}, {cx, cy + s * 1.1f}, {cx - s, cy}}, c); break;
            case 4:
                fillBox(cx - s * 0.3f, cy - s, s * 0.6f, s * 2.0f, c);
                fillBox(cx - s, cy - s * 0.3f, s * 2.0f, s * 0.6f, c);
                break;
        }
    }

    // Draw one bubble (scale and alpha are used for the pop effect)
    void drawBubble(float cx, float cy, int kind, float scale = 1.0f, float alpha = 1.0f) {
        float r = R * scale;
        int a = (int)(255 * alpha);
        if (kind == BOMB) {
            fillCircle(cx, cy, r, fcol(45, 45, 55, a));
            ring(cx, cy, r, SDL_Color{255, 255, 255, (Uint8)a});
            // Star in the middle
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, a);
            for (int i = 0; i < 4; i++) {
                float ang = PI_F * i / 4.0f;
                float dx = std::cos(ang) * r * 0.55f, dy = std::sin(ang) * r * 0.55f;
                SDL_RenderLine(renderer, cx - dx, cy - dy, cx + dx, cy + dy);
            }
            return;
        }
        SDL_Color k = KIND_COLORS[kind];
        fillCircle(cx, cy, r, fcol(k.r, k.g, k.b, a));
        ring(cx, cy, r, SDL_Color{255, 255, 255, (Uint8)(a * 0.8f)});
        drawShape(kind, cx, cy, r * 0.5f, fcol(25, 25, 40, a));
        fillCircle(cx - r * 0.45f, cy - r * 0.45f, r * 0.16f, fcol(255, 255, 255, (int)(a * 0.4f)));
    }

    // Measure text width using SDL's 8px-wide debug font
    float measureText(const char* text, float scale) const {
        return (float)std::strlen(text) * 8.0f * scale;
    }

    // Draw scaled text at (x, y)
    void drawText(float x, float y, float scale, SDL_Color c, const char* text) {
        SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
        SDL_SetRenderScale(renderer, scale, scale);
        SDL_RenderDebugText(renderer, x / scale, y / scale, text);
        SDL_SetRenderScale(renderer, 1.0f, 1.0f);
    }

    // Draw text centered around cx
    void drawCentered(float y, float scale, SDL_Color c, const char* text, float cx = W / 2.0f) {
        drawText(cx - measureText(text, scale) * 0.5f, y, scale, c, text);
    }

    // Dotted line that shows where the bubble will go (easy mode)
    void drawGuide() {
        float x = SX, y = SY;
        float dx = std::cos(aimAngle), dy = -std::sin(aimAngle);
        int dots = 0;
        for (int i = 0; i < 600; i++) {
            x += dx * 5.0f;
            y += dy * 5.0f;
            if (x < LEFT + R) { x = LEFT + R; dx = -dx; }
            if (x > LEFT + PLAY_W - R) { x = LEFT + PLAY_W - R; dx = -dx; }
            if (y <= TOP + R) break;
            if (touchesGrid(x, y)) break;
            if (++dots % 3 == 0) {
                setDraw(255, 255, 255, 200);
                SDL_FRect d{x - 2.0f, y - 2.0f, 4.0f, 4.0f};
                SDL_RenderFillRect(renderer, &d);
            }
        }
        // Ghost circle where it will land
        int r = 0, c = 0;
        if (bestCell(x, y, r, c)) {
            ring(cellX(r, c), cellY(r), R - 1, SDL_Color{255, 255, 255, 140});
        }
    }

    // Same box rule as the engine collision check, no allocation (used for the guide)
    bool touchesGrid(float x, float y) const {
        for (int r = 0; r < ROWS; r++) {
            for (int c = 0; c < colsIn(r); c++) {
                if (!grid[r][c]) continue;
                if (std::fabs(cellX(r, c) - x) < 34.0f && std::fabs(cellY(r) - y) < 34.0f) return true;
            }
        }
        return false;
    }

    // Dashed red danger line across the playfield
    void drawDangerLine() {
        setDraw(255, 90, 90, 220);
        for (float x = LEFT; x < LEFT + PLAY_W; x += 20.0f) {
            SDL_RenderLine(renderer, x, mode().lineY, x + 12.0f, mode().lineY);
            SDL_RenderLine(renderer, x, mode().lineY + 1, x + 12.0f, mode().lineY + 1);
        }
    }

    // Draw the aiming barrel, current/next bubbles, and bomb meter
    void drawShooter() {
        // Barrel
        float dx = std::cos(aimAngle), dy = -std::sin(aimAngle);
        float px = -dy * 6.0f, py = dx * 6.0f;
        float len = 56.0f;
        fillCircle(SX, SY, R + 10.0f, fcol(60, 65, 95));
        fillPoly({{SX + px, SY + py}, {SX + dx * len + px, SY + dy * len + py},
                  {SX + dx * len - px, SY + dy * len - py}, {SX - px, SY - py}},
                 fcol(110, 120, 160));
        if (current) drawBubble(SX, SY, kindOf(*current));
        if (next)    drawBubble(NX, SY, kindOf(*next));
        SDL_Color gray{190, 195, 215, 255};
        drawCentered(SY + 30.0f, 1.0f, gray, "NOW", SX);
        drawCentered(SY + 30.0f, 1.0f, gray, "NEXT", NX);

        // Bomb meter
        float bx = SX + 100.0f;
        int need = mode().bombNeed;
        for (int i = 0; i < need; i++) {
            bool on = i < bombCharge || bombArmed;
            SDL_FColor c = on ? fcol(255, 200, 60) : fcol(70, 75, 100);
            fillBox(bx + i * (96.0f / need), SY - 8.0f, 96.0f / need - 3.0f, 16.0f, c);
        }
        const char* label = bombArmed ? "BOMB ARMED" : (bombCharge >= need ? "BOMB: A + D" : "BOMB");
        drawCentered(SY + 30.0f, 1.0f, bombCharge >= need || bombArmed ? SDL_Color{255, 200, 60, 255} : gray,
                     label, bx + 48.0f);
    }

    // Draw top bar with score, high score, misses left, and hard-mode timer
    void drawHud() {
        setDraw(15, 18, 32);
        SDL_FRect bar{0, 0, (float)W, 58};
        SDL_RenderFillRect(renderer, &bar);

        char buf[120];
        snprintf(buf, sizeof(buf), "Score: %d", score);
        drawText(14, 8, 1.75f, SDL_Color{255, 255, 255, 255}, buf);
        snprintf(buf, sizeof(buf), "High: %d", high[modeIdx]);
        drawText(W - 14 - measureText(buf, 1.75f), 8, 1.75f, SDL_Color{255, 220, 100, 255}, buf);

        int left = mode().dropEvery - missCount;
        snprintf(buf, sizeof(buf), "%s  |  Ceiling drops in %d %s", mode().name, left,
                 left == 1 ? "miss" : "misses");
        drawCentered(34, 1.0f, SDL_Color{170, 180, 210, 255}, buf);

        // Hard mode timer bar
        if (mode().timer > 0) {
            float frac = std::max(0.0f, std::min(1.0f, shotTimer / mode().timer));
            setDraw(50, 55, 80);
            SDL_FRect back{LEFT, 50, PLAY_W, 5};
            SDL_RenderFillRect(renderer, &back);
            if (frac < 0.3f) setDraw(255, 90, 90); else setDraw(120, 220, 140);
            SDL_FRect fill{LEFT, 50, PLAY_W * frac, 5};
            SDL_RenderFillRect(renderer, &fill);
        }
    }

    // Draw the start screen, rules, mode cards, and high scores
    void drawTitle() {
        SDL_Color white{255, 255, 255, 255}, cyan{120, 230, 255, 255}, gold{255, 220, 100, 255};
        drawCentered(60, 4.0f, white, "BUBBLE SHOOTER");
        for (int i = 0; i < KINDS; i++) {
            drawBubble(W / 2.0f + (i - 2) * 60.0f, 165.0f + std::sin(animClock * 2 + i) * 6.0f, i);
        }
        drawCentered(235, 1.5f, cyan, "Use your mouse/trackpad to aim and shoot.");
        drawCentered(270, 1.25f, white, "Left-click: shoot   Right-click: swap bubble");
        drawCentered(295, 1.25f, white, "Match 3 or more of the same SHAPE to pop them.");
        drawCentered(320, 1.1f, white, "Cut a group loose from the top for bonus points.");
        drawCentered(375, 1.5f, gold, "Choose a mode:");

        float mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        for (int i = 0; i < 2; i++) {
            const SDL_FRect& b = (i == 0) ? easyBtn : hardBtn;
            bool hover = pointIn(b, mx, my);
            setDraw(hover ? 70 : 40, hover ? 80 : 46, hover ? 120 : 75);
            SDL_RenderFillRect(renderer, &b);
            setDraw(180, 190, 230);
            SDL_RenderRect(renderer, &b);
            float cx = b.x + b.w / 2;
            drawCentered(b.y + 12, 2.5f, white, i == 0 ? "EASY" : "HARD", cx);
            if (i == 0) {
                drawCentered(b.y + 52, 1.0f, cyan, "Dotted aim guide", cx);
                drawCentered(b.y + 68, 1.0f, cyan, "4 shapes", cx);
                drawCentered(b.y + 84, 1.0f, cyan, "Danger line is close to you", cx);
            } else {
                drawCentered(b.y + 52, 1.0f, cyan, "No aim guide", cx);
                drawCentered(b.y + 68, 1.0f, cyan, "5 shapes, 10 second timer", cx);
                drawCentered(b.y + 84, 1.0f, cyan, "Danger line is far from you", cx);
            }
        }

        drawCentered(550, 1.0f, white, "Bomb: charge it by shooting, then press A + D together.");
        drawCentered(572, 1.0f, white, "Keys: A/D nudge aim, SPACE shoot, S swap, P pause, M menu");
        char buf[100];
        snprintf(buf, sizeof(buf), "Best   Easy: %d    Hard: %d", high[0], high[1]);
        drawCentered(620, 1.25f, gold, buf);
        drawCentered(700, 1.0f, SDL_Color{170, 180, 210, 255}, "Press 1 for Easy, 2 for Hard, ESC to quit");
    }

    // Draw the win or game-over overlay with final score
    void drawEndScreen(bool won) {
        setDraw(0, 0, 0, 170);
        SDL_FRect box{0, 0, (float)W, (float)H};
        SDL_RenderFillRect(renderer, &box);
        char buf[80];
        drawCentered(250, 3.0f, won ? SDL_Color{120, 230, 255, 255} : SDL_Color{255, 120, 120, 255},
                     won ? "YOU WIN!" : "GAME OVER");
        snprintf(buf, sizeof(buf), "Score: %d", score);
        drawCentered(320, 2.0f, SDL_Color{255, 255, 255, 255}, buf);
        snprintf(buf, sizeof(buf), "High: %d", high[modeIdx]);
        drawCentered(360, 1.5f, SDL_Color{255, 220, 100, 255}, buf);
        if (score >= high[modeIdx] && score > 0)
            drawCentered(392, 1.25f, SDL_Color{255, 220, 100, 255}, "New high score!");
        drawCentered(440, 1.25f, SDL_Color{255, 255, 255, 255}, "Click or press ENTER for the menu");
    }

    // Draw the full frame in back-to-front order
    void render() {
        setDraw(24, 27, 46);
        SDL_RenderClear(renderer);

        if (state == TITLE) {
            drawTitle();
            SDL_RenderPresent(renderer);
            return;
        }

        // Play area
        setDraw(32, 36, 60);
        SDL_FRect field{LEFT, TOP, PLAY_W, H - TOP};
        SDL_RenderFillRect(renderer, &field);
        setDraw(120, 130, 170);
        SDL_RenderLine(renderer, LEFT, TOP, LEFT, (float)H);
        SDL_RenderLine(renderer, LEFT + PLAY_W, TOP, LEFT + PLAY_W, (float)H);

        // Bottom area under the danger line
        setDraw(20, 22, 38);
        SDL_FRect bottom{LEFT, mode().lineY, PLAY_W, H - mode().lineY};
        SDL_RenderFillRect(renderer, &bottom);

        // Grid bubbles
        for (int r = 0; r < ROWS; r++) {
            for (int c = 0; c < COLS; c++) {
                if (!grid[r][c]) continue;
                drawBubble(centerX(*grid[r][c]), centerY(*grid[r][c]), kindOf(*grid[r][c]));
            }
        }
        // Popping and falling bubbles
        for (const auto& h : effects) {
            auto* b = h->getComponent<BubbleComponent>();
            if (!b) continue;
            if (b->fx == 1) {
                float t = b->t / 0.25f;
                drawBubble(centerX(*h), centerY(*h), b->kind, 1.0f + t * 0.6f, 1.0f - t);
            } else {
                drawBubble(centerX(*h), centerY(*h), b->kind);
            }
        }

        drawDangerLine();
        if (state == PLAYING && mode().guide && !shot) drawGuide();
        drawShooter();
        if (shot) drawBubble(centerX(*shot), centerY(*shot), kindOf(*shot));

        drawHud();

        if (flashTime > 0 && state == PLAYING) {
            drawCentered(mode().lineY + 14, 1.25f, SDL_Color{255, 220, 100, 255}, flashText.c_str());
        }
        drawCentered(H - 16.0f, 1.0f, SDL_Color{150, 158, 190, 255},
                     "Click: shoot  |  Right-click: swap  |  P: pause  |  M: menu");

        if (timeline.isPaused()) {
            setDraw(0, 0, 0, 150);
            SDL_FRect box{0, 0, (float)W, (float)H};
            SDL_RenderFillRect(renderer, &box);
            drawCentered(H / 2.0f - 20, 2.5f, SDL_Color{255, 255, 255, 255}, "PAUSED");
            drawCentered(H / 2.0f + 25, 1.25f, SDL_Color{255, 255, 255, 255}, "Press P to continue");
        }
        if (state == GAME_OVER) drawEndScreen(false);
        if (state == WIN) drawEndScreen(true);

        SDL_RenderPresent(renderer);
    }
};

// Main loop: read input, update, dispatch events, draw
int main(int, char**) {
    srand((unsigned)time(nullptr));
    Game game;
    if (!game.init()) { game.cleanup(); return 1; }

    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) running = false;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) game.handleKeyDown(e.key.key, running);
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) game.handleMouseDown(e.button.button, e.button.x, e.button.y);
        }

        // Cap big frame jumps so things do not teleport
        float dt = static_cast<float>(game.timeline.getDeltaTime());
        if (dt > 0.05f) dt = 0.05f;

        game.update(dt);
        game.events.dispatch();
        game.render();
    }
    game.cleanup();
    return 0;
}