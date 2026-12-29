# Minesweeper

<p align="center">
  A desktop puzzle game written in C11 with raylib 5.5 for Windows x64.<br>
  Find all 39 safe tiles on the board below. Can you spot two mines before you play?
</p>

<p align="center">
  <a href="https://github.com/Rohan-S-Mathad/DSA-PBL-MINESWEEPER-/raw/refs/heads/main/Minesweeper.exe"><strong>Download for Windows</strong></a>
  &nbsp; · &nbsp; <a href="#solve-the-board">Try the puzzle</a>
  &nbsp; · &nbsp; <a href="#controls">Controls</a>
  &nbsp; · &nbsp; <a href="#inside-the-code">Explore the code</a>
  &nbsp; · &nbsp; <a href="#build-from-source">Build from source</a>
</p>

## Project files

<pre>DSA-PBL-MINESWEEPER-/
├── <a href="./raylib/">raylib/</a>           Library, header and raylib license
├── <a href="./LICENSE">LICENSE</a>           Project license
├── <a href="./Minesweeper.exe">Minesweeper.exe</a>   Windows game
├── <a href="./build.bat">build.bat</a>         Windows build script
├── <a href="./minesweeper.c">minesweeper.c</a>     Game logic, graphics and sound
├── <a href="./README.md">README.md</a>         Project guide
└── <a href="./gameplay.png">gameplay.png</a>      Screenshot for the puzzle below</pre>

![A 7 × 7 Minesweeper board with 10 mines, a smiley restart button and a pixel-art mountain lake](gameplay.png)

## Solve the board

Each number counts the mines touching that square, including diagonals. Green tiles are covered. Dark tiles are open. A blank dark tile touches zero mines.

Use the screenshot above. Count rows from the top and columns from the left, starting at **1**.

<details>
<summary><strong>Hint 1</strong> — Where should you look first?</summary>

Find the blue **1** in the top row. Because it sits on the edge, it has only five neighbours. How many are still covered?

</details>

<details>
<summary><strong>Answer 1</strong> — Which tile should you flag?</summary>

**Row 1, column 5.** The green tile immediately left of the blue **1** is its only covered neighbour. The mine has to be there.

</details>

<details>
<summary><strong>Challenge 2</strong> — Can you find another mine and two safe tiles?</summary>

Look at the rightmost **1** in row 3. Its only covered neighbour is diagonally above and to the left. Flag **row 2, column 4**.

Now look at the **1** in row 3, column 3. The mine you just found accounts for its entire clue. That makes **row 2, columns 2 and 3** safe to open.

</details>

## Play a round

Download [Minesweeper.exe](./Minesweeper.exe) and run it on Windows x64. The game generates its own scenery, icons and sound effects. No separate asset pack is required.

Open every safe tile to win. Opening a mine ends the round. Your first reveal is always safe. A new round can have a different layout even with the same settings.

| Key | Board | Rows × columns | Mines |
|:---:|---|---:|---:|
| <kbd>1</kbd> | Easy | 9 × 9 | 10 |
| <kbd>2</kbd> | Medium | 16 × 16 | 40 |
| <kbd>3</kbd> | Hard | 16 × 30 | 99 |
| <kbd>4</kbd> | Custom | 3–24 × 3–32 | 1–99% |

<details>
<summary><strong>Try the 7 × 7 demo</strong></summary>

1. Press <kbd>4</kbd> to open Custom.
2. Enter **7** rows, **7** columns and **20** percent mines. Use <kbd>Tab</kbd> to move between fields.
3. Press <kbd>Enter</kbd> and click the centre tile.

The game rounds 49 × 20% to 10 mines, leaving **39 safe tiles**. On this board the first click protects the centre and all eight neighbours. With nine or fewer safe tiles available, only the clicked tile is guaranteed safe.

</details>

## Controls

| Action | Control |
|---|---|
| Reveal a tile | Left click |
| Place or remove a flag | Right click |
| Open neighbours around a number | Left click the number when the adjacent flag count matches it |
| Restart the current difficulty | Click the smiley or press <kbd>R</kbd> |
| Toggle sound | <kbd>M</kbd> |
| Open or close help | <kbd>H</kbd> |

**Watch your flags.** The counter shows total mines minus flags placed. A flag marks your guess. If you click a number with the right count of flags in the wrong places, you can still hit a mine.

## Inside the code

Open a question to follow a move through [minesweeper.c](./minesweeper.c).

<details>
<summary><strong>How does the board remember each tile?</strong></summary>

A [two-dimensional array of Cell records](./minesweeper.c#L17-L30) stores mine, reveal and flag status alongside each clue. The game reserves space for 24 × 32 tiles. Reading a tile by row and column takes constant time.

</details>

<details>
<summary><strong>How does the game place mines without duplicates?</strong></summary>

The [first valid reveal](./minesweeper.c#L168-L173) triggers [mine placement](./minesweeper.c#L95-L119). The game collects eligible positions in a pool. [Xorshift32](./minesweeper.c#L84-L93) picks an index. A partial Fisher–Yates shuffle removes that position from future draws.

```c
Position mine = pool[pick];
pool[pick] = pool[--count];
```

For example, picking C from **A B C D E** leaves **A B E D**. E fills the gap, so C cannot appear again.

</details>

<details>
<summary><strong>Why can one click open a whole region?</strong></summary>

The board forms an implicit graph. [neighbors()](./minesweeper.c#L72-L82) finds up to eight touching tiles. [uncover()](./minesweeper.c#L134-L166) uses breadth-first search and a first-in, first-out queue.

An empty tile adds its covered, unflagged neighbours. A numbered tile ends expansion in that direction. Marking each tile when it joins the queue prevents duplicate visits. In the worst case, the search visits every tile once.

</details>

<details>
<summary><strong>Where do the graphics and sounds come from?</strong></summary>

The game draws [pixel icons](./minesweeper.c#L240-L315) from character patterns and builds the [mountain landscape](./minesweeper.c#L398-L481) as a texture. [make_sound()](./minesweeper.c#L563-L578) generates four short effects for revealing, flagging, winning and losing.

</details>

## Build from source

Use Git and either Zig or a Windows x64 MinGW-w64 GCC toolchain on your PATH. The repository includes the raylib header and static library.

```powershell
git clone https://github.com/Rohan-S-Mathad/DSA-PBL-MINESWEEPER-.git Minesweeper
cd Minesweeper
.\build.bat
.\Minesweeper.exe
```

Close the game before rebuilding. The [build script](./build.bat) writes the executable to the repository root.

## Project

Data Structures and Algorithms project at **RV College of Engineering, Bengaluru**, Department of Computer Science & Engineering (AIML).

[MIT license](./LICENSE) · [raylib license](./raylib/LICENSE) · [Back to top](#minesweeper)
