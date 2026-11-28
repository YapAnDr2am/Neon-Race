#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>
#include <cmath>
#include <vector>
#include <cstdio>
#include <cstring>

static const float PI_F = 3.14159265f;
static inline float clampf(float v, float lo, float hi){ return v < lo ? lo : (v > hi ? hi : v); }

struct Car {
    Vector3 pos{0,0,0};
    float yaw=0, vx=0, vy=0, r=0, steer=0;
    float m=1200, Iz=1600, a=1.25f, b=1.35f;
    float Cf=55000, Cr=65000;
    float maxSteer=0.55f, steerRate=4.0f;
    float engineForce=14000, enginePower=200000, brakeForce=16000;
    float dragC=0.5f, rollC=10.0f, mu=1.4f;
};

void UpdateCar(Car& c, float throttle, float brake, float steerIn, float handbrake, float dt){
    float target = steerIn * c.maxSteer;
    float maxDs  = c.steerRate * c.maxSteer * dt;
    c.steer += clampf(target - c.steer, -maxDs, maxDs);
    float d = c.steer;

    float vxs    = fmaxf(fabsf(c.vx), 1.5f);
    float alphaF = d - atan2f(c.vy + c.a*c.r, vxs);
    float alphaR =   - atan2f(c.vy - c.b*c.r, vxs);

    float Fyf = c.Cf*alphaF, Fyr = c.Cr*alphaR;
    const float g = 9.81f;
    float L = c.a+c.b;
    float loadF = c.m*g*c.b/L, loadR = c.m*g*c.a/L;
    Fyf = clampf(Fyf, -c.mu*loadF, c.mu*loadF);
    Fyr = clampf(Fyr, -c.mu*loadR, c.mu*loadR);
    if (handbrake > 0.5f) Fyr *= 0.30f;

    float vAbs   = fmaxf(fabsf(c.vx), 0.1f);
    float Fdrive = throttle * fminf(c.engineForce, c.enginePower / vAbs);
    float Fdrag  = -c.dragC * c.vx * fabsf(c.vx);
    float Froll  = -c.rollC * c.vx;
    float sign   = (c.vx >= 0) ? 1.0f : -1.0f;
    float Fbrake = brake * c.brakeForce * sign;
    float FxTotal = Fdrive - Fbrake + Fdrag + Froll;

    float ax   = FxTotal/c.m + c.vy*c.r;
    float ay   = (Fyf*cosf(d) + Fyr)/c.m - c.vx*c.r;
    float angA = (c.a*Fyf*cosf(d) - c.b*Fyr)/c.Iz;
    c.vx += ax*dt; c.vy += ay*dt; c.r += angA*dt;

    if (fabsf(c.vx) < 0.4f && throttle < 0.01f && brake < 0.01f){
        c.vx *= 0.85f; c.vy *= 0.85f; c.r *= 0.85f;
    }

    c.yaw += c.r*dt;
    float cy = cosf(c.yaw), sy = sinf(c.yaw);
    c.pos.x += (cy*c.vx - sy*c.vy)*dt;
    c.pos.z += (sy*c.vx + cy*c.vy)*dt;
}

void DrawCarProcedural(const Car& c){
    rlPushMatrix();
    rlTranslatef(c.pos.x, 0, c.pos.z);
    rlRotatef(-c.yaw*RAD2DEG, 0, 1, 0);
    DrawCube({0, 0.55f, 0}, 1.8f, 0.55f, 4.0f, RED);
    DrawCubeWires({0, 0.55f, 0}, 1.8f, 0.55f, 4.0f, MAROON);
    DrawCube({0, 1.05f, -0.2f}, 1.45f, 0.5f, 1.9f, DARKRED);
    DrawCube({-0.6f, 0.6f, 2.01f}, 0.35f, 0.18f, 0.05f, YELLOW);
    DrawCube({ 0.6f, 0.6f, 2.01f}, 0.35f, 0.18f, 0.05f, YELLOW);
    for (float sx : {-1.0f, 1.0f}){
        rlPushMatrix();
        rlTranslatef(sx*0.85f, 0.35f, 1.30f);
        rlRotatef(-c.steer*RAD2DEG, 0, 1, 0);
        DrawCube({0,0,0}, 0.30f, 0.65f, 0.65f, BLACK);
        rlPopMatrix();
    }
    for (float sx : {-1.0f, 1.0f})
        DrawCube({sx*0.85f, 0.35f, -1.30f}, 0.30f, 0.65f, 0.65f, BLACK);
    rlPopMatrix();
}

Wave GenEngineWave(int sampleRate, int harmonics, float baseFreq){
    const int frames = sampleRate;
    Wave w{};
    w.frameCount = frames; w.sampleRate = sampleRate;
    w.sampleSize = 16; w.channels = 1;
    short* data = (short*)MemAlloc(frames * sizeof(short));
    for (int i = 0; i < frames; i++){
        float t = (float)i/sampleRate, v = 0;
        for (int h = 1; h <= harmonics; h++)
            v += sinf(2*PI_F*baseFreq*h*t)/(float)h;
        v *= 0.18f;
        data[i] = (short)(clampf(v, -1, 1)*32767.0f);
    }
    w.data = data;
    return w;
}

struct Track {
    std::vector<Vector3> pts;
    std::vector<int>     checkpoints;
    float width = 16.0f;
    int   N = 0;
};

Track BuildTrack(){
    Track t;
    t.N = 64;
    t.pts.reserve(t.N);
    for (int i = 0; i < t.N; i++){
        float a = (float)i/t.N * 2*PI_F;
        float radius = 70 + 25*sinf(a*3) + 10*cosf(a*5);
        t.pts.push_back({cosf(a)*radius, 0, sinf(a)*radius});
    }
    for (int i = 0; i < 8; i++) t.checkpoints.push_back(i * (t.N/8));
    return t;
}

void DrawTrack(const Track& t){
    DrawPlane({0, -0.02f, 0}, {400, 400}, DARKGREEN);
    for (int i = 0; i < t.N; i++){
        Vector3 a = t.pts[i], b = t.pts[(i+1)%t.N];
        Vector3 dir  = Vector3Normalize(Vector3Subtract(b, a));
        Vector3 perp = { -dir.z, 0, dir.x };
        Vector3 aL = Vector3Add(a, Vector3Scale(perp,  t.width*0.5f));
        Vector3 aR = Vector3Add(a, Vector3Scale(perp, -t.width*0.5f));
        Vector3 bL = Vector3Add(b, Vector3Scale(perp,  t.width*0.5f));
        Vector3 bR = Vector3Add(b, Vector3Scale(perp, -t.width*0.5f));
        aL.y = aR.y = bL.y = bR.y = 0.02f;
        DrawTriangle3D(aL, bL, bR, DARKGRAY);
        DrawTriangle3D(aL, bR, aR, DARKGRAY);
        DrawLine3D(aL, bL, WHITE);
        DrawLine3D(aR, bR, WHITE);
    }
    for (size_t k = 0; k < t.checkpoints.size(); k++){
        Vector3 p = t.pts[t.checkpoints[k]];
        Color col = (k == 0) ? GOLD : Fade(SKYBLUE, 0.6f);
        DrawCube({p.x, 2, p.z}, 1, 4, 1, col);
    }
}

void DrawBtn(Rectangle r, const char* txt, Color c, bool pressed){
    Color fill = pressed ? Fade(c, 0.85f) : Fade(c, 0.35f);
    DrawRectangleRec(r, fill);
    DrawRectangleLinesEx(r, 3, Fade(WHITE, 0.7f));
    int fs = 28;
    int tw = MeasureText(txt, fs);
    DrawText(txt, r.x + (r.width - tw)/2, r.y + (r.height - fs)/2, fs, WHITE);
}

int main(){
    // MSAA + VSYNC должны быть выставлены ДО InitWindow
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 720, "Gonochki — Physics Racer");
    SetTargetFPS(60);
    InitAudioDevice();

    // ← Исправление бага #1: реальные размеры экрана ПОСЛЕ InitWindow
    const int SW = GetScreenWidth();
    const int SH = GetScreenHeight();

    Car   car;
    Track track = BuildTrack();

    // ← Исправление бага #3: несколько путей + проверка meshCount
    Model carModel{};
    bool hasModel = false;
    const char* modelPaths[] = { "assets/car.glb", "car.glb" };
    for (auto p : modelPaths) {
        if (FileExists(p)) {
            carModel = LoadModel(p);
            if (carModel.meshCount > 0) {
                hasModel = true;
                TraceLog(LOG_INFO, "Loaded car model: %s", p);
                break;
            }
        }
    }
    if (!hasModel) TraceLog(LOG_WARNING, "No car.glb found, procedural fallback");

    Wave  wav    = GenEngineWave(44100, 6, 55.0f);
    Sound engine = LoadSoundFromWave(wav);
    UnloadWave(wav);
    SetSoundVolume(engine, 0.3f);

    Camera3D cam{};
    cam.up = {0,1,0}; cam.fovy = 62; cam.projection = CAMERA_PERSPECTIVE;

    int   nextCp  = 1;
    int   numCps  = (int)track.checkpoints.size();
    int   lap     = 0;
    float lapTime = 0, bestLap = -1;
    bool  cockpit = false;

    car.pos = track.pts[0];
    Vector3 dir0 = Vector3Normalize(Vector3Subtract(track.pts[1], track.pts[0]));
    car.yaw = atan2f(dir0.z, dir0.x);
    cam.position = car.pos + Vector3{0, 4, 0};

    bool camWasTouching = false;

    while (!WindowShouldClose()){
        float dt = fminf(GetFrameTime(), 0.05f);

        // кнопки пересчитываем каждый кадр — на случай смены ориентации
        float M = 24, BS = 130;
        Rectangle btnSteerL = { M, SH - BS - M, BS, BS };
        Rectangle btnSteerR = { M + BS + 16, SH - BS - M, BS, BS };
        Rectangle btnGas    = { SW - BS - M, SH - BS - M, BS, BS };
        Rectangle btnBrake  = { SW - BS - M, SH - BS*2 - M - 12, BS, BS };
        Rectangle btnHand   = { SW - BS*2 - M - 12, SH - BS - M, BS*0.72f, BS };
        Rectangle btnCam    = { SW - 150, 88, 120, 60 };

        float steer = 0, throttle = 0, brake = 0, handbrake = 0;
        bool camPressed = IsKeyPressed(KEY_C);

        if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))    throttle = 1;
        if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))  brake = 1;
        if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  steer += 1;
        if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) steer -= 1;
        if (IsKeyDown(KEY_SPACE)) handbrake = 1;

        int tc = GetTouchPointCount();
        bool touchingCam = false;
        for (int i = 0; i < tc; i++){
            Vector2 tp = GetTouchPosition(i);
            if (CheckCollisionPointRec(tp, btnSteerL)) steer += 1;
            if (CheckCollisionPointRec(tp, btnSteerR)) steer -= 1;
            if (CheckCollisionPointRec(tp, btnGas))    throttle = 1;
            if (CheckCollisionPointRec(tp, btnBrake))  brake = 1;
            if (CheckCollisionPointRec(tp, btnHand))   handbrake = 1;
            if (CheckCollisionPointRec(tp, btnCam))    touchingCam = true;
        }
        if (touchingCam && !camWasTouching) camPressed = true;
        camWasTouching = touchingCam;

        if (IsMouseButtonDown(MOUSE_LEFT_BUTTON)){
            Vector2 mp = GetMousePosition();
            if (CheckCollisionPointRec(mp, btnSteerL)) steer += 1;
            if (CheckCollisionPointRec(mp, btnSteerR)) steer -= 1;
            if (CheckCollisionPointRec(mp, btnGas))    throttle = 1;
            if (CheckCollisionPointRec(mp, btnBrake))  brake = 1;
            if (CheckCollisionPointRec(mp, btnHand))   handbrake = 1;
        }
        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) &&
            CheckCollisionPointRec(GetMousePosition(), btnCam)) camPressed = true;

        steer = clampf(steer, -1, 1);
        throttle = clampf(throttle, 0, 1);
        brake = clampf(brake, 0, 1);
        handbrake = clampf(handbrake, 0, 1);

        if (camPressed) cockpit = !cockpit;

        if (IsKeyPressed(KEY_R)){
            car.pos = track.pts[0];
            car.yaw = atan2f(dir0.z, dir0.x);
            car.vx = car.vy = car.r = car.steer = 0;
            lap = 0; lapTime = 0; nextCp = 1;
        }

        UpdateCar(car, throttle, brake, steer, handbrake, dt);

        lapTime += dt;
        Vector3 cpTgt = track.pts[track.checkpoints[nextCp]];
        float dx = car.pos.x - cpTgt.x, dz = car.pos.z - cpTgt.z;
        if (dx*dx + dz*dz < 18*18){
            if (nextCp == 0){
                lap++;
                if (bestLap < 0 || lapTime < bestLap) bestLap = lapTime;
                lapTime = 0;
            }
            nextCp = (nextCp + 1) % numCps;
        }

        float speedFrac = clampf(fabsf(car.vx)/55.0f, 0, 1);
        SetSoundPitch(engine, 0.6f + speedFrac*1.8f);
        SetSoundVolume(engine, 0.12f + throttle*0.35f);
        if (!IsSoundPlaying(engine)) PlaySound(engine);

        Vector3 fwd = { cosf(car.yaw), 0, sinf(car.yaw) };
        if (!cockpit){
            Vector3 tgt = {
                car.pos.x - fwd.x*(8 + speedFrac*2),
                car.pos.y + 3.6f,
                car.pos.z - fwd.z*(8 + speedFrac*2)
            };
            float k = fminf(1, dt*6);
            cam.position.x += (tgt.x - cam.position.x)*k;
            cam.position.y += (tgt.y - cam.position.y)*k;
            cam.position.z += (tgt.z - cam.position.z)*k;
            cam.target = { car.pos.x + fwd.x*4, car.pos.y + 1.2f, car.pos.z + fwd.z*4 };
            cam.fovy = 62 + speedFrac*12;
        } else {
            cam.position = { car.pos.x + fwd.x*0.5f, 1.4f, car.pos.z + fwd.z*0.5f };
            cam.target   = { car.pos.x + fwd.x*20, 1.2f, car.pos.z + fwd.z*20 };
            cam.fovy     = 70 + speedFrac*15;
        }

        BeginDrawing();
        ClearBackground(SKYBLUE);

        BeginMode3D(cam);
            DrawTrack(track);
            if (hasModel){
                rlPushMatrix();
                rlTranslatef(car.pos.x, 0, car.pos.z);
                rlRotatef(-car.yaw*RAD2DEG, 0, 1, 0);
                DrawModel(carModel, {0,0,0}, 1, WHITE);
                rlPopMatrix();
            } else {
                DrawCarProcedural(car);
            }
        EndMode3D();

        float kmh = fabsf(car.vx)*3.6f;
        DrawRectangle(0, 0, SW, 70, Fade(BLACK, 0.5f));
        DrawText(TextFormat("%.0f km/h", kmh), 20, 16, 40, WHITE);
        DrawText(TextFormat("Lap: %d", lap+1), 280, 24, 24, LIGHTGRAY);
        DrawText(TextFormat("Time: %.2f", lapTime), 420, 24, 24, LIGHTGRAY);

        char bestBuf[32];
        if (bestLap > 0) snprintf(bestBuf, sizeof(bestBuf), "%.2f", bestLap);
        else             strcpy(bestBuf, "--");
        DrawText(TextFormat("Best: %s", bestBuf), 620, 24, 24, GOLD);
        DrawText(TextFormat("CP: %d/%d", nextCp, numCps), 880, 24, 24, LIGHTGRAY);

        DrawBtn(btnSteerL, "<", SKYBLUE,  false);
        DrawBtn(btnSteerR, ">", SKYBLUE,  false);
        DrawBtn(btnGas,    "GAS", GREEN,  throttle > 0.5f);
        DrawBtn(btnBrake,  "BRK", RED,    brake > 0.5f);
        DrawBtn(btnHand,   "HB",  ORANGE, handbrake > 0.5f);
        DrawBtn(btnCam,    "CAM", PURPLE, false);

        int tc2 = GetTouchPointCount();
        for (int i = 0; i < tc2; i++){
            Vector2 tp = GetTouchPosition(i);
            if (CheckCollisionPointRec(tp, btnSteerL)) DrawBtn(btnSteerL, "<",  SKYBLUE, true);
            if (CheckCollisionPointRec(tp, btnSteerR)) DrawBtn(btnSteerR, ">",  SKYBLUE, true);
            if (CheckCollisionPointRec(tp, btnGas))    DrawBtn(btnGas,    "GAS", GREEN, true);
            if (CheckCollisionPointRec(tp, btnBrake))  DrawBtn(btnBrake,  "BRK", RED,   true);
            if (CheckCollisionPointRec(tp, btnHand))   DrawBtn(btnHand,   "HB",  ORANGE, true);
        }

        EndDrawing();
    }

    if (hasModel) UnloadModel(carModel);
    UnloadSound(engine);
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
