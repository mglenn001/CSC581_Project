# CSC 581 Individual Project
This project is my individual game developed using the game engine created by Team 8. While the engine and its core systems are developed collaboratively as a team, my individual work focuses on using those shared engine features to design, implement, and refine my own playable game. The game demonstrates the functionality of the team engine while allowing me to make my own gameplay, design, and implementation decisions.

## Team 8

Mia Glenn, mglenn2

Sabah Afroz, safroz

Tram Nguyen, tnnguy22

## Games

**1. Bogrunner**: A side-scrolling jungle and swamp platformer where you leap across water pits, moving platforms, patrolling slimes, and falling stars to reach the flag before the 60-second timer runs out, with multiplayer revival and instant replay support.

**2. Space Invaders**: A classic arcade shooter with three levels of faster and busier invaders. Move and shoot to clear each level before the invaders reach you, and use the shield and dash moves to stay alive.

**3. Bubble Shooter**: An arcade puzzle shooter where you match 3 or more bubbles of the same shape to pop them, drop floating bubbles for bonus points, and arm a bomb. Includes an easy mode with an aim guide and a harder timed mode with no guide.

##  Setup Instructions

Follow these steps to clone, build, and run the project on your machine:

### 1. Clone the repository

```bash
git clone https://github.com/mglenn001/CSC581_Project.git
```

----------

### 2. Install SDL3

> SDL3 is the latest major release. You’ll need both SDL3 and optionally `SDL3_image` if the sprite sheet is in PNG format.

#### On **macOS** (with Homebrew):

```bash
brew install sdl3

```

#### On **Ubuntu/Debian**:

```bash
sudo apt install libsdl3-dev

```

#### On **Arch Linux**:

```bash
sudo pacman -S sdl3

```

#### On **Windows**:

Use [MSYS2](https://www.msys2.org/) or [vcpkg](https://vcpkg.io/) for easiest installation.

```bash
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-SDL3

```

Then launch the MinGW64 shell and continue.

----------

### 3. Build the project

```bash
mkdir build && cd build
cmake ..
make

```

> Ensure `SDL3_DIR` is correctly set if CMake cannot find SDL.

----------

### 4. Run the games (in the build folder)

#### For Bogrunner

No need to run `./server` command. Every player runs the game as a peer with its own ID.

You can run up to **4** clients (`./main 1` to `./main 4`) for the Jungle game.

Optional: add a data format after the ID. `text` is the default.

**first terminal**:

```bash
./main 1

```

**second terminal**:

```bash
./main 2 binary

```

#### For Space Invaders 

**On a different terminal**:

```bash
./space_invaders

```

#### For Bubble Shooter 

**On a different terminal**:

```bash
./bubble_shooter

```

You should see the game screen successfully open.

## Game Control

### Bogrunner (`./main`)

* **A** — Move Left
* **D** — Move Right
* **W** — Jump
* **Shift** — Hold to Run
* **T** — Toggle Resolution Scaling (Proportional vs. Pixel)
* **P** — Pause / Unpause
* **F** — Freeze / Unfreeze
* **+/-** — Increase / Decrease game speed and replay speed
* **R** — Start / Stop recording a replay
* **V** — Play the replay (or skip it while it plays)
* **G** — Auto death replay on / off
* **Enter** — To restart the game

### Space Invaders (`./space_invaders`)

* **A** — Move Left
* **D** — Move Right
* **A + D** — Activate Shield (1.5s duration, 5s recharge)
* **Double-tap A / D** — Dash Left / Dash Right
* **Space** — Shoot
* **P** — Pause / Unpause
* **Enter** — Start / Restart game
* **Esc** — Quit

### Bubble Shooter (`./bubble_shooter`)

* **Mouse/Trackpad** — Choose a mode / Aim / Shoot
* **1 / 2** — Start Easy / Hard mode
* **Right-click** — Swap bubble
* **A** — Aim Left
* **D** — Aim Right
* **A + D** — Activate bomb
* **Space** — Shoot
* **P** — Pause / Unpaus
* **S** — Swap bubble
* **M** — Back to Menu
* **Enter** — Start the last mode or return to the menu after game ends
* **Esc** — Quit

## Resources

https://gandalfhardcore.itch.io/2d-pixel-art-male-and-female-character

https://free-game-assets.itch.io/free-swamp-2d-tileset-pixel-art

https://issdev.delta.ncsu.edu/courses/csc481-sprite-selector/

https://craftpix.net/freebies/free-pixel-magic-sprite-effects-pack/

https://www.magnific.com/free-vector/bring-night-space-wallpaper-with-glowing-starfield_230268028.htm#fromView=search&page=1&position=0&uuid=5b3ac109-9394-4ef2-b847-9f475f372d55&track=ais_hybrid&query=Space+stars?sign-up=google
