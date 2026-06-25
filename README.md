# ⚔️ Chrono-Rift

> A fast-paced, terminal-based multiplayer game utilizing an Active Time Battle (ATB) system, Docker, and Tmux!

Welcome to **Chrono-Rift**, a collaborative multiplayer battle game played right inside your terminal. Team up with another player, manage resources, and defeat waves of enemies before your HP runs out. This project is built using C++ and demonstrates advanced concepts in networking, multithreading, concurrent resource management, and deadlock prevention.

---

## 🚀 Features

- **Active Time Battle System:** Turn-based mechanics where characters act when their Stamina (ST) fills up.
- **Client-Server Architecture:** Connect multiple players (Clients) to a central Arbiter (Server).
- **Concurrency & Multithreading:** Real-time gameplay, AI enemy actions, and lock resolutions running simultaneously.
- **Global Artifacts & Deadlock Handling:** Pick up global artifacts with active thread scanning to resolve deadlocks safely.
- **Dockerized Environment:** Pre-packaged environment with `tmux` and C++ build tools for hassle-free setup.

---

## 🛠️ Installation & Setup (Host Machine)

**1. Clone the repository and navigate to the project folder:**
```bash
git clone https://github.com/Raja-Shehryar-Ameer/chrono-rift.git
cd chrono-rift
```

**2. Build the Docker Image:**
*(This will download and install `tmux` alongside the necessary C++ build tools)*
```bash
docker build -t chrono-rift-env .
```

**3. Launch the Docker Container:**
```bash
docker run -it --rm -v $(pwd):/app chrono-rift-env
```

---

## 🖥️ Compilation & Tmux Setup (Inside Docker)

Once you are inside the Docker container shell (e.g., `root@...:/app#`):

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

## 🎮 How to Run

### Phase 1: Start the Game Host (Player 1)

1. Go to the binaries folder and launch the Arbiter (Server):
   ```bash
   cd bin
   ./arbiter
   ```
2. **Configure the game:** 
   Using your arrow keys, select **2 Players** and press Enter. The main game UI will appear and wait for players.

### Phase 2: Split Screen & Connect the Client (Player 2)

Split your terminal screen into two halves so you can see both screens at once.

1. **Split the screen:**
   - Press and hold **`Ctrl`** and tap **`b`**. 
   - Let go of both keys.
   - Type **`"`** (Shift + Quote). 
   *(Your screen is now split top and bottom!)*

2. **Connect the Client:**
   In the new bottom terminal pane, type:
   ```bash
   cd bin
   ./client 127.0.0.1
   ```
   *(The bottom pane will instantly render the exact same game UI. You are now connected as Player 2!)*

---

## ⚔️ Game Mechanics

### 🎯 The Objective
Work together to defeat **10 Enemies** before all the players' HP drops to zero. 

### ⌨️ Turn Actions (Controls)
When it is your turn, use the number keys to choose an action:
- **`1` - Strike:** Basic physical attack. Select an enemy to hit.
- **`2` - Exhaust:** Attack the enemy's Stamina bar to delay their turn.
- **`3` - UseWpn:** Attack using a weapon from your active Inventory.
- **`4` - SwapIn:** Move a weapon from Long Term Storage (LTS) into active Inventory.
- **`5` - Heal:** Recover 10% of maximum HP.
- **`6` - Skip:** Pass your turn, recovering 50% stamina instantly.
- **`7` - Lock Artifact:** Grab/lock a global artifact (0: Solar Core, 1: Lunar Blade, 2: Eclipse Relic).
- **`8` - Unlock Artifact:** Release an artifact you hold.
- **`Q` - Quit:** End the session.

### 🎒 Weapons & Drops
- Killing an enemy has a **40% chance** to drop a weapon.
- You can choose to pick it up (`y` or `n`).
- **Warning:** If you decline, a living enemy might grab it to use against you!

### 🔮 Artifacts & Ultimate Ability
- **Solar Core & Lunar Blade:** Attacking with these stuns the enemy for 3 seconds.
- **Ultimate Ability:** Holding BOTH the Solar Core and Lunar Blade and attacking with one freezes time, suspending all enemies for **10 seconds**!
- **Eclipse Relic:** Dynamic artifact that might spawn after 3 team kills.

### 🔒 Resource Locking (Deadlock Mechanics)
Artifacts are shared global resources. If players attempt to lock artifacts in a circular fashion (Player 1 has A wants B, Player 2 has B wants A), it creates a **Deadlock**! The background Arbiter thread constantly scans for these locks and aggressively forces a drop to resolve the freeze. Play smart!

---

## ⌨️ Tmux Cheat Sheet

Every command starts with the "Prefix" (**`Ctrl+b`**):
- **Switch screens (Top/Bottom):** `Ctrl+b`, let go, then **Up** or **Down** arrow.
- **Split side-by-side (Vertical):** `Ctrl+b`, let go, then type **`%`**
- **Fullscreen (Zoom):** `Ctrl+b`, let go, then press **`z`**.
- **Close a split screen:** Type `exit` and press Enter.

*Tip: Ensure your cursor is in the correct pane when taking your turn!*
