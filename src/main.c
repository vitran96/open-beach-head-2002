#include <raylib.h>
int main(void) {
    InitWindow(800, 600, "Open Beach Head 2002");
    SetTargetFPS(60);
    while (!WindowShouldClose()) { BeginDrawing(); ClearBackground(BLACK); EndDrawing(); }
    CloseWindow();
    return 0;
}
