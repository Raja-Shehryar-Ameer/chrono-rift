# Multiplayer Game Setup & Tmux Guide

This is the complete, step-by-step command guide to building the project, launching Docker, using **tmux** to play the multiplayer game, and understanding the core gameplay mechanics!

---

## 🛠️ Phase 1: Build & Enter the Environment (Your Host Machine)

Run these commands in your normal Linux terminal:

**1. Go to your project folder:**
```bash
cd ~/chrono-rift/submission
```

**2. Build the Docker Image:**
*(This will download and install `tmux` alongside the C++ build tools)*
```bash
docker build -t chrono-rift-env .
```

**3. Launch the Docker Container:**
```bash
docker run -it --rm -v $(pwd):/app chrono-rift-env
```

---

## 🖥️ Phase 2: Compile & Start Tmux (Inside Docker)

You are now inside the Docker container shell (e.g., `root@...:/app#`). 

**1. Start tmux:**
```bash
tmux
```
*(Notice the green bar at the bottom of your screen? You are now in a tmux session!)*

**2. Compile the game:**
```bash
make clean all
```

---

## 🎮 Phase 3: Start the Game Host (Player 1)

**1. Go to the binaries folder and launch the Arbiter (Server):**
```bash
cd bin
./arbiter
```
**2. Configure the game:** 
Using your arrow keys, select **2 Players** and press Enter. The main game UI will appear and wait for players.

---

## 🤝 Phase 4: Split Screen & Connect the Client (Player 2)

Now split your terminal screen into two halves so you can see both screens at once.

**1. Split the screen:**
*   Press and hold **`Ctrl`** and tap **`b`**. 
*   Let go of both keys.
*   Type **`"`** (Shift + Quote). 
*(Your screen is now split top and bottom!)*

**2. Connect the Client:**
In the new bottom terminal pane, type:
```bash
cd bin
./client 127.0.0.1
```
*(The bottom pane will instantly render the exact same game UI. You are now connected as Player 2!)*

---

## ⌨️ Tmux Cheat Sheet (How to navigate)

If you have never used `tmux` before, here is how you control it. Every command starts with the "Prefix" (**`Ctrl+b`**):

*   **Switch between top and bottom screens:** Press **`Ctrl+b`**, let go, then press the **Up** or **Down** arrow key.
*   **Split side-by-side (Vertical):** Press **`Ctrl+b`**, let go, then type **`%`**
*   **Make the current screen fullscreen (Zoom):** Press **`Ctrl+b`**, let go, then press **`z`**. (Do it again to un-zoom).
*   **Close a split screen:** Type `exit` and press Enter.

*Gameplay Tip: When it is Player 1's turn, make sure your cursor is in the **Top Pane** and press your keys (1, 2, 3...). When it is Player 2's turn, switch to the **Bottom Pane** and press your keys!*

---

## ⚔️ How to Play: Game Mechanics

### The Objective
Work together to defeat **10 Enemies** before all the players' HP drops to zero. 
The game uses an Active Time Battle system: characters take turns when their **Stamina (ST)** bar fills up.

### Turn Actions (Controls)
When it is your turn, use the number keys to choose an action:
*   **`1` - Strike:** A basic physical attack. You will be prompted to select an enemy (e.g., press `1` for the first enemy, `2` for the second).
*   **`2` - Exhaust:** Attack the enemy's Stamina bar instead of their HP to delay their turn.
*   **`3` - UseWpn:** Attack using a weapon from your active Inventory.
*   **`4` - SwapIn:** Move a weapon from your Long Term Storage (LTS) into your active Inventory.
*   **`5` - Heal:** Recover 10% of your maximum HP.
*   **`6` - Skip:** Pass your turn. This instantly recovers 50% of your stamina so your next turn comes faster.
*   **`7` - Lock Artifact:** Attempt to grab/lock a global artifact (0: Solar Core, 1: Lunar Blade, 2: Eclipse Relic).
*   **`8` - Unlock Artifact:** Release an artifact you are currently holding.
*   **`Q` - Quit:** End the session.

### Weapons & Drops
*   When you kill an enemy, there is a **40% chance** they will drop a weapon.
*   The game will pause and ask if the killer wants to pick it up (`y` or `n`).
*   **Watch out!** If you say `n` (No), another living enemy might scramble and pick it up to use against you!

### Artifacts & The Ultimate Ability
*   **Solar Core & Lunar Blade:** If you attack with either of these, the targeted enemy will be **Stunned** for 3 seconds.
*   **The Ultimate Ability:** If a single player manages to hold BOTH the Solar Core and Lunar Blade in their inventory and attacks with one of them, it triggers the **Ultimate**. Time freezes and all enemies are suspended for **10 seconds**!
*   **Eclipse Relic:** This is a dynamic artifact that has a chance to spawn after the team reaches 3 kills. 

### Resource Locking (Deadlock Mechanics)
Artifacts are shared global resources. If Player 1 locks the Solar Core (`7` then `0`) and Player 2 locks the Lunar Blade (`7` then `1`), and then they both try to lock the other's artifact... they will cause a **Deadlock**!
The game's background Arbiter thread constantly scans for these circular waits and will aggressively force one of the players to drop their artifact to resolve the lockup. Play smart!