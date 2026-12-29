// Minesweeper | C11 + raylib 5.5 | Build for Windows x64 with build.bat
#include "raylib/raylib.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// ---- Board and game rules ----
enum { MIN_SIDE = 3, MAX_ROWS = 24, MAX_COLS = 32, MAX_CELLS = MAX_ROWS * MAX_COLS };
typedef enum { EASY, MEDIUM, HARD, CUSTOM, DIFFICULTIES } Difficulty;
typedef enum { NOT_STARTED, PLAYING, WON, LOST } GameState;
typedef struct { int rows, cols, percent; } CustomBoard;
enum { ROWS, COLS, PERCENT, FIELD_COUNT };
static const int field_min[] = {MIN_SIDE,MIN_SIDE,1}, field_max[] = {MAX_ROWS,MAX_COLS,99};

typedef struct {
    bool is_mine, is_revealed, is_flagged;
    int adjacent_mines;
} Cell;

typedef struct {
    Cell cells[MAX_ROWS][MAX_COLS];
    int rows, cols, mines, flags, safe_revealed;
    int hit_row, hit_col;
    Difficulty difficulty;
    GameState state;
    uint32_t seed;
} Game;
typedef struct { int row, col; } Position;

static void start(Game *g, Difficulty difficulty, int rows, int cols, int mines, uint32_t seed) {
    *g = (Game){
        .difficulty = difficulty, .state = NOT_STARTED,
        .rows = rows, .cols = cols, .mines = mines, .hit_row = -1, .hit_col = -1,
        .seed = seed ? seed : 1
    };
}

static void game_reset(Game *g, Difficulty difficulty, uint32_t seed) {
    static const int presets[CUSTOM][3] = {
        {9, 9, 10}, {16, 16, 40}, {16, 30, 99}
    };
    if ((unsigned)difficulty >= CUSTOM) difficulty = EASY;
    const int *p = presets[difficulty];
    start(g,difficulty,p[0],p[1],p[2],seed);
}

static bool valid_field(int field, int value) {
    return value >= field_min[field] && value <= field_max[field];
}

static int custom_mines(CustomBoard b) {
    if (!valid_field(ROWS,b.rows) || !valid_field(COLS,b.cols) || !valid_field(PERCENT,b.percent)) return 0;
    int tiles = b.rows*b.cols;
    int mines = (tiles*b.percent+50)/100;
    if (mines < 1) return 1;
    return mines >= tiles ? tiles-1 : mines;
}

static bool game_custom(Game *g, CustomBoard b, uint32_t seed) {
    int mines = custom_mines(b);
    if (!mines) return false;
    start(g,CUSTOM,b.rows,b.cols,mines,seed);
    return true;
}

static bool inside(const Game *g, int r, int c) {
    return r >= 0 && r < g->rows && c >= 0 && c < g->cols;
}

static int neighbors(const Game *g, int row, int col, Position out[8]) {
    int n = 0;
    for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
            int r = row + dr, c = col + dc;
            if ((dr || dc) && inside(g, r, c)) out[n++] = (Position){r, c};
        }
    }
    return n;
}

// Local xorshift32 keeps boards reproducible, independent of UI effects.
static uint32_t random_index(Game *g, uint32_t range) {
    uint32_t x = g->seed;
    do {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
    } while (x > UINT32_MAX - UINT32_MAX % range);
    g->seed = x;
    return (x - 1) % range;
}

static void plant_mines(Game *g, int row, int col) {
    Position pool[MAX_CELLS];
    int count = 0;
    // On dense boards protect just the click. Otherwise keep its neighbors safe too.
    int radius = g->rows*g->cols - g->mines > 9 ? 1 : 0;
    for (int r = 0; r < g->rows; ++r) {
        for (int c = 0; c < g->cols; ++c) {
            if (abs(r - row) > radius || abs(c - col) > radius)
                pool[count++] = (Position){r, c};
        }
    }
    // Partial Fisher-Yates shuffle. Remove each choice from the unused pool.
    for (int i = 0; i < g->mines; ++i) {
        int pick = (int)random_index(g, (uint32_t)count);
        Position mine = pool[pick];
        pool[pick] = pool[--count];
        g->cells[mine.row][mine.col].is_mine = true;

        Position around[8];
        int n = neighbors(g, mine.row, mine.col, around);
        for (int j = 0; j < n; ++j)
            ++g->cells[around[j].row][around[j].col].adjacent_mines;
    }
    g->state = PLAYING;
}

static bool active(const Game *g) {
    return g->state == NOT_STARTED || g->state == PLAYING;
}

static bool game_flag(Game *g, int row, int col) {
    if (!inside(g, row, col) || !active(g)) return false;
    Cell *cell = &g->cells[row][col];
    if (cell->is_revealed) return false;
    cell->is_flagged = !cell->is_flagged;
    g->flags += cell->is_flagged ? 1 : -1;
    return true;
}

static void uncover(Game *g, int row, int col) {
    Cell *first = &g->cells[row][col];
    if (first->is_revealed || first->is_flagged) return;
    if (first->is_mine) {
        g->state = LOST;
        g->hit_row = row;
        g->hit_col = col;
        for (int r = 0; r < g->rows; ++r)
            for (int c = 0; c < g->cols; ++c)
                if (g->cells[r][c].is_mine) g->cells[r][c].is_revealed = true;
        return;
    }

    // Breadth-first flood fill. Mark on enqueue so no cell enters twice.
    Position queue[MAX_CELLS];
    int head = 0, tail = 1;
    queue[0] = (Position){row, col};
    first->is_revealed = true;
    while (head < tail) {
        Position p = queue[head++];
        ++g->safe_revealed;
        if (g->cells[p.row][p.col].adjacent_mines) continue;
        Position around[8];
        int n = neighbors(g, p.row, p.col, around);
        for (int i = 0; i < n; ++i) {
            Cell *next = &g->cells[around[i].row][around[i].col];
            if (next->is_flagged || next->is_revealed) continue;
            next->is_revealed = true;
            queue[tail++] = around[i];
        }
    }
    if (g->safe_revealed == g->rows * g->cols - g->mines) g->state = WON;
}

static bool game_reveal(Game *g, int row, int col) {
    if (!inside(g, row, col) || !active(g)) return false;
    Cell *cell = &g->cells[row][col];
    if (cell->is_flagged) return false;
    if (g->state == NOT_STARTED) plant_mines(g, row, col);
    int before = g->safe_revealed;
    if (!cell->is_revealed) {
        uncover(g, row, col);
    } else if (cell->adjacent_mines) {
        Position around[8];
        int n = neighbors(g, row, col, around);
        int flags = 0;
        for (int i = 0; i < n; ++i)
            flags += g->cells[around[i].row][around[i].col].is_flagged;
        if (flags == cell->adjacent_mines) {
            for (int i = 0; i < n && g->state == PLAYING; ++i)
                uncover(g, around[i].row, around[i].col);
        }
    }
    return g->state == LOST || before != g->safe_revealed;
}

// ---- Palette and pixel art ----
#define RGB(value) GetColor(((unsigned int)0x##value << 8) | 255u)
#define INK RGB(071e20)
#define CREAM RGB(eafbf1)
#define MINT RGB(4ADE80)

// Five bits per row. The same small alphabet drives the logo, counters and labels.
static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-?./!%+";
static const unsigned char glyphs[][7] = {
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{15,16,16,16,16,16,15},
    {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
    {15,16,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
    {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,25,25,21,19,19,17},{14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4},{17,17,17,21,21,27,17},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14},{0,4,4,0,4,4,0},{0,0,0,31,0,0,0},
    {14,17,1,2,4,0,4},{0,0,0,0,0,6,6},{1,1,2,4,8,16,16},{4,4,4,4,4,0,4},
    {25,26,2,4,8,11,19},{0,4,4,31,4,4,0}
};

static int advance(char ch) {
    return ch == ' ' || ch == ':' ? 4 : 6;
}

static int lettering_width(const char *s, int scale) {
    int w = 0;
    for (; *s; ++s) w += advance(*s);
    return w ? (w-1)*scale : 0;
}

static void lettering(const char *s, int x, int y, int scale, Color color) {
    x -= lettering_width(s,scale)/2;
    for (; *s; ++s) {
        const char *p = strchr(alphabet, *s);
        int left = x - (*s == ':' ? scale : 0);
        x += advance(*s)*scale;
        if (!p) continue;
        for (int r = 0; r < 7; ++r)
            for (int c = 0; c < 5; ++c)
                if (glyphs[p-alphabet][r] & (16 >> c))
                    DrawRectangle(left+c*scale,y+r*scale,scale,scale,color);
    }
}

static void sprite(const char *const *rows, int size, int x, int y, int s, const Color *palette) {
    for (int r = 0; r < size; ++r)
        for (int c = 0; c < size; ++c)
            if (rows[r][c] != '.')
                DrawRectangle(x+(c-size/2)*s,y+(r-size/2)*s,s,s,palette[rows[r][c]-'0']);
}

static void flag_icon(int x, int y, int s) {
    static const char *const rows[] = {
        "........11..","......2331..","....233331..","..23333331..",
        ".233333331..","...4443331..","......4441..","........11..",
        "........11..","......11111.","....00000000","....11111111"
    };
    Color colors[] = {RGB(568d80),CREAM,RGB(ffb7a1),RGB(ff5262),RGB(c73454)};
    sprite(rows,12,x-s,y,s,colors);
}

static void mine_sprite(int x, int y, int s, Color body, Color light) {
    static const char *const rows[] = {
        ".....00.....",".0...00...0.","..00000000..","..01221100..",
        "..12211000..","001110000000","001100000000","..00000000..",
        "..00000000..","..00000000..",".0...00...0.",".....00....."
    };
    Color colors[] = {body,light,CREAM};
    sprite(rows,12,x,y,s,colors);
}

static void logo(int center) {
    mine_sprite(center-246,61,3,MINT,RGB(9ff3be));
    lettering("MINESWEEPER",center-49,46,5,INK);
    lettering("MINESWEEPER",center-49,43,5,CREAM);
}

static void clock_icon(int x, int y) {
    static const char *const rows[] = {
        "....0000....","..00111100..",".0111011110.",".0111011110.",
        "011110111110","011110111110","011110000110","011111111110",
        ".0111111110.",".0111111110.","..00111100..","....0000...."
    };
    Color colors[] = {MINT, INK};
    sprite(rows,12,x,y,3,colors);
}

static void face_icon(int x, int y, GameState state) {
    static const char *const rows[] = {
        "....00000000....","..001111111100..",".01222222222210.",
        ".01233333333310.","0123333333333310","0133333333333310",
        "0133333333333310","0133333333333310","0133333333333310",
        "0133333333333310","0133333333333410","0133333333334410",
        ".01333333334410.",".01444444444410.","..001111111100..",
        "....00000000...."
    };
    Color colors[] = {INK,RGB(e89430),RGB(fff397),RGB(ffda65),RGB(fab343)};
    sprite(rows,16,x,y,3,colors);
    for (int side = -1; side <= 1; side += 2) {
        int eye = x + side*8;
        if (state == LOST) {
            for (int i=-1; i<=1; ++i) {
                DrawRectangle(eye+i*3-1,y-6+i*3,3,3,INK);
                DrawRectangle(eye+i*3-1,y-6-i*3,3,3,INK);
            }
        } else if (state == WON) {
            DrawRectangle(eye-7,y-8,14,9,INK);
            DrawRectangle(eye-4,y-7,3,3,WHITE);
        } else DrawRectangle(eye-2,y-9,5,9,INK);
        DrawRectangle(x+side*13-3,y+2,6,3,RGB(ff9354));
    }
    if (state == WON) DrawRectangle(x-18,y-10,36,4,INK);
    int flip = state == LOST ? -1 : 1;
    DrawRectangle(x-6,y+6+flip*2,12,3,INK);
    for (int i=0; i<2; ++i) {
        DrawRectangle(x-9-i*3,y+6-flip*(1+3*i),3,3,INK);
        DrawRectangle(x+6+i*3,y+6-flip*(1+3*i),3,3,INK);
    }
}

static void mouse_icon(int x, int y, bool right) {
    DrawRectangle(x-8,y-8,16,16,CREAM);
    DrawRectangle(x-6,y-11,12,22,CREAM);
    DrawRectangle(x-6,y-8,12,16,INK);
    DrawRectangle(x-5,y-9,10,18,INK);
    DrawRectangle(x+(right?1:-6),y-8,5,8,MINT);
    DrawRectangle(x-7,y,14,2,CREAM);
    DrawRectangle(x-1,y-9,2,10,CREAM);
}

static void sound_icon(int x, int y, bool muted) {
    DrawRectangle(x-13,y-5,8,10,CREAM);
    for (int i=0;i<4;++i) DrawRectangle(x-8+i*2,y-5-i*2,3,10+i*4,CREAM);
    if (muted) {
        for (int i=-2;i<=2;++i) {
            DrawRectangle(x+7+i*2,y-1+i*2,3,3,RGB(ff788c));
            DrawRectangle(x+7+i*2,y-1-i*2,3,3,RGB(ff788c));
        }
    } else {
        DrawRectangle(x+4,y-4,3,8,MINT);
        DrawRectangle(x+10,y-6,3,12,MINT);
        DrawRectangle(x+8,y-9,3,3,MINT);
        DrawRectangle(x+8,y+6,3,3,MINT);
    }
}

// ---- Landscape ----
// Paint into a small canvas once, then enlarge with nearest-neighbor sampling.
enum { W = 480, H = 280, WATER = 169, SUN = 353 };
static uint32_t rng;
static int dice(int n) {
    rng = 1664525u * rng + 1013904223u;
    return (int)((rng >> 8) % (unsigned)n);
}

static Color blend(Color a, Color b, float k) {
    if (k < 0) k = 0;
    if (k > 1) k = 1;
    return (Color){a.r+(b.r-a.r)*k, a.g+(b.g-a.g)*k, a.b+(b.b-a.b)*k, 255};
}

static void bar(Image *im, int x, int y, int w, int h, Color c) {
    if (w > 0 && h > 0) ImageDrawRectangle(im, x, y, w, h, c);
}

static void cloud(Image *im, int x, int y, int size) {
    Color shade = blend(RGB(408c89), RGB(8ed9a3), y/125.0f);
    Color edge = blend(RGB(82dbaa), RGB(d3f9bc), y/125.0f);
    for (int i = 0; i < 18; ++i) {
        int dx = dice(size) - size/2;
        int radius = 3 + dice(4) + (size/2 - abs(dx))/5;
        int dy = dice(4);
        for (int j = 0; j <= radius; ++j) {
            int w = (int)sqrtf(radius*radius-j*j)*3/2;
            bar(im, x+dx-w, y-dy-j, 2*w, 1, blend(shade, edge, j/(float)radius));
        }
    }
    bar(im,x-size/2-6,y-3,size+13,4,shade);
    for (int i = 0; i < 9; ++i)
        bar(im,x-size*3/4+dice(size),y+dice(6),3+dice(size/2),1,shade);
}

static void pine(Image *im, int x, int y, int height, Color dark, Color light) {
    int top = y-height;
    bar(im, x-height/36, top, 1+height/18, height, dark);
    for (int i = 0; i < height*9/10; ++i) {
        int b = 1 + i/7 + (i%(height/7+1))/2;
        int left = b + dice(b/3+1), right = b + dice(b/3+1);
        bar(im,x-left,top+i,left+right+1,1,dark);
        if (dice(3) && height > 18) {
            int w = dice(b/2+1)+1;
            bar(im,x < W/2 ? x+right-w+1 : x-left,top+i,w,1,light);
        }
    }
}

static float ridge(int x, int layer) {
    float t = x + layer*135.0f;
    return sinf(t*.032f)*8 + sinf(t*.073f)*4 + sinf(t*.169f)*1.6f +
           sinf(t*.45f)*.6f + fabsf(sinf(t*.052f))*9;
}

static Texture2D landscape(void) {
    rng = 1234;
    Image im = GenImageColor(W, H, INK);
    const Color sunset[] = {RGB(0e343f),RGB(20625f),RGB(43ad80),RGB(86dba3),RGB(cdf1b8)};
    for (int y = 0; y < WATER; ++y) {
        float t = y/43.0f;
        Color base = blend(sunset[(int)t], sunset[(int)t+1], t-(int)t);
        for (int x = 0; x < W; ++x) {
            float d = hypotf(x-SUN, y-109);
            Color c = blend(base, RGB(b1f79a), .84f-d/98);
            if (d < 30 && !(y > 113 && (y%6 == 0 || (y>121 && y%6==1))))
                c = blend(RGB(faffdd), RGB(cef5a6), (y-96)/44.0f);
            ImageDrawPixel(&im,x,y,c);
        }
    }
    for (int i = 0; i < 165; ++i) {
        int x = dice(W), y = dice(81);
        Color star = blend(RGB(65b8a2),CREAM,dice(10)*.1f);
        if (abs(x-W/2)>94) ImageDrawPixel(&im,x,y,star);
    }
    const int clouds[][3] = {{31,47,64},{132,67,48},{414,54,52},{70,105,95},
                             {301,103,36},{432,121,92},{151,125,64}};
    for (size_t i=0; i<sizeof clouds/sizeof clouds[0]; ++i)
        cloud(&im,clouds[i][0],clouds[i][1],clouds[i][2]);

    for (int y = WATER; y < H; ++y) {
        Color water = blend(RGB(72d19d), RGB(155264), (y-WATER)/65.f);
        bar(&im,0,y,W,1,water);
        for (int i = 0; i < 28; ++i) {
            int x = dice(W);
            bar(&im,x,y,2+dice(16),1,blend(water,dice(2)?RGB(a7f2b7):RGB(277b76),.45f));
        }
        for (int i = 0; i < 4; ++i)
            bar(&im,SUN-23+dice(32),y,3+dice(18),1,
                blend(RGB(dbffbd),water,(y-WATER+dice(18))/52.f));
    }
    const Color hills[] = {RGB(5eaf88), RGB(418b75), RGB(286c63), RGB(184e4e)};
    for (int layer = 0; layer < 4; ++layer) {
        for (int x = 0; x < W; ++x) {
            float side = abs(x-W/2)/(W/2.f);
            int y = (int)(140 + layer*13 + ridge(x,layer) - side*side*48);
            int coast = WATER + layer*3;
            if (y >= coast) continue;
            bar(&im,x,y,1,coast-y,hills[layer]);
            if (layer < 2 && ridge(x+2,layer) > ridge(x,layer))
                bar(&im,x,y,1,dice(4)+3,blend(hills[layer],RGB(99e5ad),.3f));
            if (layer > 1 && dice(3) == 0)
                pine(&im,x,y+2,3+dice(7),hills[layer],hills[layer]);
            bar(&im,x,coast,1,dice(5)+1,blend(hills[layer],RGB(83dcae),.5f));
        }
    }
    for (int i = 0; i < 2; ++i) {
        Color dark = i ? RGB(0c3231) : RGB(123f40);
        Color lit = i ? RGB(185548) : RGB(24675a);
        for (int x = 0; x < W; ++x) {
            int side = x < W/2 ? x : W-1-x;
            int y = 137 + side*3/5 + i*24 + (int)ridge(x,6+i);
            bar(&im,x,y,1,H-y,dark);
            if (dice(5+i*5)==0 && side<170)
                pine(&im,x,y+6,11+dice(16)+(170-side)*(2+i)/8,dark,lit);
        }
    }
    for (int i = 0; i < 2; ++i) {
        pine(&im,i ? 412 : 66,232,141,INK,RGB(103e38));
        pine(&im,i ? 387 : 90,247,103,INK,RGB(103e38));
    }
    for (int x = 0; x < W; ++x) {
        int y = 258 - abs(x-W/2)/8 + (int)ridge(x,3)/2;
        bar(&im,x,y-dice(6),1,H-y+6,INK);
        if (dice(3)==0) {
            int h = 3+dice(8);
            bar(&im,x,y-h,1,h,RGB(267458));
            if (dice(3)==0) {
                bar(&im,x-1,y-h,3,2,RGB(83efad));
                bar(&im,x,y-h-1,1,2,MINT);
            }
        }
    }
    Texture2D t = LoadTextureFromImage(im);
    UnloadImage(im);
    return t;
}

static void draw_sky(Texture2D scene, float width, double time) {
    float scale = fmaxf(3, width/W);
    float dx = (width-W*scale)/2, dy = (840-H*scale)/2;
    DrawTextureEx(scene, (Vector2){dx,dy}, 0, scale, WHITE);
    for (int i = 0; i < 12; ++i) {
        float x = dx + (i*137%W)*scale;
        float y = dy + (i*37%76+3)*scale;
        if (fabsf(x-width/2)<280) continue;
        float pulse = .56f + .43f*sinf((float)time*2+i*9);
        DrawRectangle(x-1,y-1,2,2,Fade(CREAM,pulse));
    }
    for (int i = 0; i < 14; ++i) {
        float x = dx + (i*167%W)*scale + sinf(time*.4+i)*11;
        float y = dy + (198+i*23%77)*scale + sinf(time*.65+i*3)*8;
        if (fabsf(x-width/2)<245 && y>790) continue;
        Color c = Fade(MINT,.5f+.48f*sinf(time*1.5+i*2));
        DrawRectangle(x,y,4,4,c);
    }
}

// ---- Window layout and controls ----
enum { HEIGHT = 840, GRID_Y = 264, PANEL_Y = 178 };
enum { OPEN_SOUND, FLAG_SOUND, WIN_SOUND, LOSS_SOUND, SOUND_COUNT };

typedef struct {
    int values[FIELD_COUNT], focus;
    bool open, replace;
} Editor;

typedef struct {
    Game game;
    CustomBoard custom;
    Editor editor;
    bool help, muted, audio;
    double elapsed, previous, finish;
    Sound sounds[SOUND_COUNT];
    Texture2D sky;
} App;

typedef struct {
    int w, center, tile, grid_x, grid_y, grid_w, grid_h;
    float zoom;
    Rectangle tabs[DIFFICULTIES], reset, sound, info, close;
    Rectangle fields[FIELD_COUNT], minus[FIELD_COUNT], plus[FIELD_COUNT], start, cancel;
} Layout;

static Layout layout(const Game *g) {
    float zoom = fminf(GetScreenHeight()/(float)HEIGHT, GetScreenWidth()/1024.f);
    int w = (int)roundf(GetScreenWidth()/zoom);
    int center = w/2;
    int tile = (int)fmin(80,fmin(512/g->rows,960/g->cols));
    int y = GRID_Y + (512-g->rows*tile)/2;
    Layout l = {
        .zoom = zoom, .w = w, .center = center, .tile = tile,
        .grid_x = center-g->cols*tile/2, .grid_y = y,
        .grid_w = g->cols*tile, .grid_h = g->rows*tile,
        .reset = {center-34,y-77,68,66}, .sound = {center+164,38,46,46},
        .info = {center+222,38,46,46}, .close = {center-110,546,220,50},
        .start = {center+5,564,225,50}, .cancel = {center-230,564,215,50}
    };
    for (int i = 0; i < DIFFICULTIES; ++i)
        l.tabs[i] = (Rectangle){center-268+134*i,110,134,50};
    for (int i=0; i<FIELD_COUNT; ++i) {
        int top = 280+70*i;
        l.minus[i] = (Rectangle){center+10,top,44,44};
        l.fields[i] = (Rectangle){center+64,top,112,44};
        l.plus[i] = (Rectangle){center+186,top,44,44};
    }
    return l;
}

static void reset(App *a, Difficulty difficulty) {
    uint32_t seed = (uint32_t)GetRandomValue(1, 0x7ffffffe);
    if (difficulty == CUSTOM) {
        if (!game_custom(&a->game,a->custom,seed)) return;
    } else game_reset(&a->game,difficulty,seed);
    a->editor.open = false;
    a->elapsed = 0;
    a->help = false;
}

// Short synthesized notes keep the game self-contained.
static Sound make_sound(int id) {
    static const float notes[][4] = {
        {600,830}, {880,660}, {523,659,784,1047}, {300,220,165,90}
    };
    int duration = id < WIN_SOUND ? 950 : 2900;
    int count = (id < WIN_SOUND ? 2 : 4)*duration;
    short samples[11600];
    for (int i = 0; i < count; ++i) {
        float t = (i%duration)/(float)duration;
        float phase = (i%duration)*2*PI*notes[id][i/duration]/22050;
        samples[i] = (short)(3500 * (sinf(phase)+.2f*sinf(phase*3)) *
                             fminf(1,t*20)*(1-t));
    }
    return LoadSoundFromWave((Wave){(unsigned)count,22050,16,1,samples});
}

static void play(App *a, int id) {
    if (a->audio && !a->muted && IsSoundValid(a->sounds[id])) PlaySound(a->sounds[id]);
}

static void edit_board(App *a) {
    CustomBoard b = a->custom;
    a->editor = (Editor){.values={b.rows,b.cols,b.percent},.replace=true,.open=true};
}

static CustomBoard draft(const Editor *e) {
    return (CustomBoard){e->values[ROWS],e->values[COLS],e->values[PERCENT]};
}

static void adjust(Editor *e, int field, int step) {
    int lower = field_min[field], upper = field_max[field];
    int n = e->values[field]+step;
    e->values[field] = n<lower ? lower : n>upper ? upper : n;
    e->focus = field;
    e->replace = true;
}

static void edit_input(App *a, Layout l, Vector2 m, bool click) {
    Editor *e = &a->editor;
    bool on_start = CheckCollisionPointRec(m,l.start), on_cancel = CheckCollisionPointRec(m,l.cancel);
    bool start = click && on_start, cancel = click && on_cancel;
    bool hand = on_start || on_cancel, text = false;
    for (int i=0; i<FIELD_COUNT; ++i) {
        bool less = CheckCollisionPointRec(m,l.minus[i]), more = CheckCollisionPointRec(m,l.plus[i]);
        hand |= less || more;
        if (click && (less || more)) adjust(e,i,more ? 1 : -1);
        if (CheckCollisionPointRec(m,l.fields[i])) {
            text = true;
            if (click) { e->focus = i; e->replace = true; }
        }
    }
    SetMouseCursor(hand ? MOUSE_CURSOR_POINTING_HAND : text ? MOUSE_CURSOR_IBEAM : MOUSE_CURSOR_DEFAULT);
    // Process events in order so a fast sequence like 7, Tab, 7 is preserved.
    for (int k=GetKeyPressed(); k; k=GetKeyPressed()) {
        int *value = &e->values[e->focus];
        if (k==KEY_ESCAPE) cancel = true;
        else if (k==KEY_ENTER || k==KEY_KP_ENTER) start = true;
        else if (k==KEY_TAB) {
            int step = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) ? -1 : 1;
            e->focus = (e->focus+step+FIELD_COUNT)%FIELD_COUNT;
            e->replace = true;
        } else if (k==KEY_UP || k==KEY_DOWN) adjust(e,e->focus,k==KEY_UP ? 1 : -1);
        else if (k==KEY_BACKSPACE || k==KEY_DELETE) {
            *value = e->replace || k==KEY_DELETE ? 0 : *value/10;
            e->replace = false;
        } else {
            if (k>=KEY_KP_0 && k<=KEY_KP_9) k = k-KEY_KP_0+KEY_ZERO;
            if (k<KEY_ZERO || k>KEY_NINE) continue;
            if (e->replace) *value = 0;
            e->replace = false;
            if (*value < 100) *value = *value*10 + k-KEY_ZERO;
        }
    }
    if (cancel) e->open = false;
    else if (start && custom_mines(draft(e))) {
        a->custom = draft(e);
        reset(a,CUSTOM);
    }
}

static void input(App *a, Layout l, Vector2 m, double now) {
    Game *g = &a->game;
    if (!a->help && !a->editor.open && g->state == PLAYING) a->elapsed += now - a->previous;
    a->previous = now;
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (a->editor.open) {
        edit_input(a,l,m,click);
        return;
    }
    // Read the queue so short key taps between frames still register.
    bool keys[KEY_KP_EQUAL+1] = {false};
    for (int k=GetKeyPressed(); k; k=GetKeyPressed())
        if (k > 0 && k <= KEY_KP_EQUAL) keys[k] = true;
    if (a->help) {
        bool dismiss = CheckCollisionPointRec(m,l.close) || CheckCollisionPointRec(m,l.info);
        if (keys[KEY_ESCAPE] || keys[KEY_H] || keys[KEY_ENTER] || (click && dismiss)) a->help = false;
        SetMouseCursor(dismiss ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);
        return;
    }

    bool on_grid = active(g) && CheckCollisionPointRec(m,(Rectangle){l.grid_x,l.grid_y,l.grid_w,l.grid_h});
    bool info = CheckCollisionPointRec(m,l.info), restart = CheckCollisionPointRec(m,l.reset);
    bool sound = a->audio && CheckCollisionPointRec(m,l.sound);
    bool hand = on_grid || info || sound || restart;
    for (int i=0; i<DIFFICULTIES; ++i) hand |= CheckCollisionPointRec(m,l.tabs[i]);
    SetMouseCursor(hand ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);

    if (keys[KEY_H] || (click && info)) {
        a->help = true;
        return;
    }
    if (a->audio && (keys[KEY_M] || (click && sound))) {
        a->muted = !a->muted;
        play(a, OPEN_SOUND);
    }
    if (keys[KEY_R] || (click && restart)) {
        reset(a,g->difficulty);
        return;
    }
    for (int i=0; i<DIFFICULTIES; ++i) {
        if (keys[KEY_ONE+i] || (click && CheckCollisionPointRec(m,l.tabs[i]))) {
            if (i==CUSTOM) edit_board(a);
            else if (g->difficulty != (Difficulty)i) reset(a,(Difficulty)i);
            return;
        }
    }
    if (!on_grid) return;
    int row = ((int)m.y-l.grid_y)/l.tile, col = ((int)m.x-l.grid_x)/l.tile;
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        if (game_flag(g,row,col)) play(a,FLAG_SOUND);
    } else if (click && game_reveal(g,row,col)) {
        if (g->state == WON || g->state == LOST) a->finish = now;
        play(a,g->state==WON ? WIN_SOUND : g->state==LOST ? LOSS_SOUND : OPEN_SOUND);
    }
}

// ---- Board and menus ----
static void box(int x, int y, int w, int h, int cut, Color c) {
    DrawRectangle(x+cut,y,w-2*cut,h,c);
    DrawRectangle(x,y+cut,cut,h-2*cut,c);
    DrawRectangle(x+w-cut,y+cut,cut,h-2*cut,c);
}

static void panel(int x, int y, int w, int h) {
    box(x-2,y-2,w+4,h+8,6,INK);
    box(x,y,w,h,5,RGB(11332f));
}

static void button(Rectangle b, bool hot, bool selected) {
    int x=b.x, y=b.y, w=b.width, h=b.height;
    box(x,y,w,h+3,4,selected ? RGB(188453) : INK);
    box(x,y,w,h,4,selected ? (hot ? RGB(82efa9) : MINT) : hot ? RGB(306758) : RGB(1c4a40));
}

static void tabs(Layout l, Difficulty d, Vector2 m) {
    const char *labels[] = {"EASY","MEDIUM","HARD","CUSTOM"};
    box(l.tabs[0].x,l.tabs[0].y,536,50,4,INK);
    for (int i=0; i<DIFFICULTIES; ++i) {
        Rectangle b = l.tabs[i];
        bool selected = (Difficulty)i == d;
        bool hot = CheckCollisionPointRec(m,b);
        if (hot || selected) box(b.x+4,b.y+4,b.width-8,b.height-8,3,selected ? MINT : RGB(235146));
        lettering(labels[i],b.x+b.width/2,b.y+15,3,selected ? INK : CREAM);
    }
}

static void dashboard(const App *a, Layout l, Vector2 m) {
    const Game *g = &a->game;
    int half = (int)fmax(240,(l.grid_w+1)/2);
    int offset = l.grid_y-GRID_Y;
    int x = l.center;
    bool narrow = l.grid_w < 420;
    if (narrow) panel(l.grid_x-12,l.grid_y-12,l.grid_w+24,l.grid_h+24);
    panel(x-half-16,PANEL_Y+offset,half*2+32,narrow ? 76 : l.grid_h+102);
    flag_icon(x-half+22,220+offset,3);
    clock_icon(x+half-141,220+offset);
    int left = g->state == WON ? 0 : g->mines - g->flags;
    lettering(TextFormat("%03d",left),x-half+94,207+offset,4,CREAM);
    int elapsed = (int)fmin(5999,a->elapsed);
    lettering(TextFormat("%02d:%02d",elapsed/60,elapsed%60),x+half-56,207+offset,4,CREAM);
    if (CheckCollisionPointRec(m,l.reset)) box(x-31,190+offset,62,60,5,RGB(225346));
    face_icon(x,220+offset,g->state);
    if (half >= 380) {
        lettering(g->difficulty==HARD ? "HARD" : "CUSTOM",x-120,212+offset,2,RGB(96cbb4));
        lettering(TextFormat("%d X %d",g->cols,g->rows),x+120,212+offset,2,RGB(96cbb4));
    }
}

static void board(const Game *g, Layout l, Vector2 m) {
    const Color numbers[] = {WHITE,RGB(76ccff),MINT,RGB(ff8e93),RGB(c8a3ff),
        RGB(ffb374),RGB(5cf5ef),RGB(ffe56a),CREAM};
    int t = l.tile, edge = t>=48 ? 3 : t>=28 ? 2 : 1;
    DrawRectangle(l.grid_x-4,l.grid_y-4,l.grid_w+8,l.grid_h+8,INK);
    for (int r=0; r<g->rows; ++r) {
        for (int c=0; c<g->cols; ++c) {
            int x=l.grid_x+c*t, y=l.grid_y+r*t, cx=x+t/2, cy=y+t/2;
            const Cell *cell = &g->cells[r][c];
            bool hover = active(g) && CheckCollisionPointRec(m,(Rectangle){x,y,t,t});
            if (!cell->is_revealed) {
                bool wrong = g->state==LOST && cell->is_flagged;
                Color base = hover ? RGB(80deac) : RGB(479879);
                Color top = hover ? RGB(b3ffcc) : RGB(61af8e);
                Color bottom = hover ? RGB(429576) : RGB(2a6d58);
                if (wrong) base = RGB(a35274);
                int bevel = edge+1;
                DrawRectangle(x+1,y+1,t-2,t-2,bottom);
                DrawRectangle(x+1,y+1,t-2,t-2-bevel,top);
                DrawRectangle(x+1+edge,y+1+edge,t-2-edge,t-2-bevel-edge,base);
                DrawRectangle(x+t-edge-1,y+edge+1,edge,t-edge-bevel-2,Fade(INK,.13f));
                if (cell->is_flagged || g->state==WON) {
                    flag_icon(cx,cy-1,edge);
                    if (wrong) {
                        DrawLineEx((Vector2){x+5,y+5},(Vector2){x+t-5,y+t-5},4,INK);
                        DrawLineEx((Vector2){x+5,y+t-5},(Vector2){x+t-5,y+5},4,INK);
                    }
                }
            } else {
                bool hit = g->hit_row==r && g->hit_col==c;
                Color tile = hover && cell->adjacent_mines ? RGB(1b443c) : RGB(102d2d);
                if (cell->is_mine) tile = hit ? RGB(ff596e) :
                        cell->is_flagged ? RGB(56b8a2) : RGB(779b90);
                DrawRectangle(x+1,y+1,t-2,t-2,tile);
                if (cell->is_mine) mine_sprite(cx,cy,edge,RGB(051c21),RGB(417366));
                else if (cell->adjacent_mines) {
                    char value[2] = {(char)('0'+cell->adjacent_mines),0};
                    int s = t>=64 ? 5 : t>=48 ? 4 : t>=28 ? 3 : 2;
                    lettering(value,cx,cy-7*s/2+2,s,INK);
                    lettering(value,cx,cy-7*s/2,s,numbers[cell->adjacent_mines]);
                }
            }
        }
    }
}

static void footer(const App *a, Layout l, double now) {
    int x = l.center;
    if (!active(&a->game)) {
        bool won = a->game.state==WON;
        lettering(won ? "YOU WIN!" : "MINE HIT!",x-110,810,3,won ? MINT : RGB(ff8995));
        lettering("PRESS R TO REPLAY",x+93,814,2,CREAM);
        if (won) {
            for (int i=0; i<84; ++i) {
                float y = (float)(now-a->finish)*(130+i%15*11)-i*5;
                if (y>=0 && y<HEIGHT) {
                    float xx = (i*157)%l.w + sinf(y*.05f+i)*14;
                    DrawRectangle(xx,y,7,9,i%3==0 ? MINT : i%3==1 ? CREAM : RGB(ff879e));
                }
            }
        }
    } else {
        mouse_icon(x-205,820,false);
        lettering("REVEAL",x-151,813,2,CREAM);
        mouse_icon(x-42,820,true);
        lettering("FLAG",x,813,2,CREAM);
        box(x+100,808,24,23,3,CREAM);
        lettering("R",x+112,813,2,INK);
        lettering("RESTART",x+178,813,2,CREAM);
    }
}

static void custom_panel(const Editor *e, Layout l, Vector2 m) {
    int x = l.center;
    DrawRectangle(-l.w,-HEIGHT,l.w*3,HEIGHT*3,Fade(INK,.72f));
    panel(x-272,190,544,466);
    lettering("CUSTOM BOARD",x,218,4,MINT);
    const char *labels[] = {"ROWS","COLUMNS","MINES %"};

    for (int i=0; i<FIELD_COUNT; ++i) {
        Rectangle b = l.fields[i];
        int y = b.y;
        int v = e->values[i];
        bool ok = valid_field(i,v);
        Color accent = ok ? MINT : RGB(ff938c);
        lettering(labels[i],x-230+lettering_width(labels[i],3)/2,y+1,3,CREAM);
        const char *limit = TextFormat("%d-%d%s",field_min[i],field_max[i],i==PERCENT ? "%" : "");
        lettering(limit,x-230+lettering_width(limit,2)/2,y+28,2,RGB(9ed3bb));
        button(l.minus[i],CheckCollisionPointRec(m,l.minus[i]),false);
        button(l.plus[i],CheckCollisionPointRec(m,l.plus[i]),false);
        lettering("-",l.minus[i].x+22,y+11,3,CREAM);
        lettering("+",l.plus[i].x+22,y+11,3,CREAM);
        box(b.x-2,y-2,b.width+4,b.height+4,4,e->focus==i || !ok ? accent : RGB(326657));
        box(b.x,y,b.width,b.height,3,INK);
        if (e->focus==i && e->replace) box(b.x+7,y+4,b.width-14,b.height-8,2,RGB(214e43));
        lettering(TextFormat(i==PERCENT ? "%d%%" : "%d",v),b.x+b.width/2,y+11,3,ok ? CREAM : accent);
    }
    CustomBoard b = draft(e);
    int mines = custom_mines(b);
    if (mines) {
        lettering(TextFormat("%d %s / %d TILES",mines,mines==1?"MINE":"MINES",b.rows*b.cols),x,497,3,MINT);
    } else lettering("CHECK THE VALUES IN RED",x,499,2,RGB(ff938c));
    lettering("TYPE TO EDIT    TAB TO MOVE",x,531,2,RGB(9ed3bb));
    button(l.cancel,CheckCollisionPointRec(m,l.cancel),false);
    lettering("CANCEL",x-123,578,3,CREAM);
    button(l.start,mines && CheckCollisionPointRec(m,l.start),mines!=0);
    lettering("PLAY",x+118,578,3,mines ? INK : RGB(86a399));
}

static void instructions(Layout l, Vector2 m) {
    int x = l.center;
    DrawRectangle(-l.w,-HEIGHT,l.w*3,HEIGHT*3,Fade(INK,.75f));
    panel(x-277,208,554,414);
    lettering("HOW TO PLAY",x,239,4,MINT);
    lettering("REVEAL EVERY SAFE TILE TO WIN.",x,299,2,CREAM);
    lettering("LEFT CLICK TO REVEAL. RIGHT CLICK TO FLAG.",x,338,2,CREAM);
    lettering("YOUR FIRST REVEAL IS ALWAYS SAFE.",x,366,2,CREAM);
    lettering("A NUMBER COUNTS MINES IN THE 8 NEARBY",x,406,2,CREAM);
    lettering("TILES. CLICK IT WHEN THE FLAGS MATCH",x,434,2,CREAM);
    lettering("TO OPEN THE REST. CHECK YOUR FLAGS FIRST!",x,462,2,CREAM);
    lettering("R RESTART    M SOUND    1-4 DIFFICULTY",x,505,2,RGB(9ed3bb));
    button(l.close,CheckCollisionPointRec(m,l.close),true);
    lettering("GOT IT",x,560,3,INK);
}

static void render(const App *a, Layout l, Vector2 m, double now) {
    float offset = (GetScreenHeight()-HEIGHT*l.zoom)/2;
    BeginDrawing();
    ClearBackground(INK);
    BeginMode2D((Camera2D){.zoom=l.zoom,.offset={0,offset}});
    draw_sky(a->sky,l.w,now);
    logo(l.center);
    if (a->audio) {
        button(l.sound,CheckCollisionPointRec(m,l.sound),false);
        sound_icon(l.sound.x+23,l.sound.y+22,a->muted);
    }
    button(l.info,CheckCollisionPointRec(m,l.info),false);
    lettering("?",l.info.x+23,l.info.y+9,4,CREAM);
    tabs(l,a->game.difficulty,m);
    dashboard(a,l,m);
    board(&a->game,l,m);
    footer(a,l,now);
    if (a->help) instructions(l,m);
    if (a->editor.open) custom_panel(&a->editor,l,m);
    EndMode2D();
    EndDrawing();
}

// ---- Application loop ----
int main(void) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIDDEN);
    InitWindow(1120,HEIGHT,"Minesweeper");
    if (!IsWindowReady()) return 1;
    SetExitKey(KEY_NULL);
    SetWindowMinSize(800,600);
    App a = {.custom={7,7,20}};
    SetRandomSeed((unsigned)time(NULL));
    reset(&a,EASY);
    a.sky = landscape();
    InitAudioDevice();
    a.audio = IsAudioDeviceReady();
    if (a.audio)
        for (int i=0; i<SOUND_COUNT; ++i) a.sounds[i] = make_sound(i);
    int monitor = GetCurrentMonitor();
    int sw = GetMonitorWidth(monitor), sh = GetMonitorHeight(monitor);
    int h = (int)fmax(600, fmin(HEIGHT, fmin(sh-116,sw*.7)));
    SetWindowSize(h*4/3,h);
    Vector2 origin = GetMonitorPosition(monitor);
    SetWindowPosition(origin.x+(sw-h*4/3)/2,origin.y+(sh-h)/2-10);
    ClearWindowState(FLAG_WINDOW_HIDDEN);
    SetTargetFPS(60);
    while (!WindowShouldClose()) {
        if (IsWindowMinimized()) {
            WaitTime(.05);
            PollInputEvents();
            continue;
        }
        double now = GetTime();
        Layout l = layout(&a.game);
        Vector2 m = GetMousePosition();
        m.x /= l.zoom;
        m.y = (m.y-GetScreenHeight()/2.f)/l.zoom+HEIGHT/2;
        input(&a,l,m,now);
        if (l.grid_w != a.game.cols*l.tile || l.grid_h != a.game.rows*l.tile)
            l = layout(&a.game);
        render(&a,l,m,now);
    }
    if (a.audio) {
        for (int i=0; i<SOUND_COUNT; ++i)
            if (IsSoundValid(a.sounds[i])) UnloadSound(a.sounds[i]);
        CloseAudioDevice();
    }
    UnloadTexture(a.sky);
    CloseWindow();
    return 0;
}
