#include <iostream>
#include <cstdlib>
#include <ctime>
#include <windows.h>
#include <mmsystem.h>   // Sound (link with winmm)
#include <vector>
#include <stdio.h>
#include <GL/glut.h>
#include <GL/glu.h>
#include <math.h>

#ifdef _MSC_VER
#pragma comment(lib, "winmm.lib")
#endif

using namespace std;

    // Train animation variables
    float trainPosition = -1.5f; // Starting position (off-screen left)
    float trainSpeed = 0.009f;   // Speed of train movement

    // Airplane animation variables
    float airplanePosition = -1.5f; // Starting position of the airplane
    float airplaneSpeed = 0.01f;    // Speed of airplane movement

    // Time, day / night and camera
    double simTime = 0.0;           // Time inside the city (milliseconds)
    float simSpeed = 1.0f;          // 2 = two times faster
    bool paused = false;

    float nightAmount = 0.0f;       // 0 = day, 1 = night, between = evening
    float nightTarget = 0.0f;       // nightAmount moves slowly to this value
    float cityHour = 6.2f;          // Time in the city: 0 to 24. Starts in the morning
    bool clockRuns = true;          // T key stops the clock
    bool isNight = false;           // true when nightAmount > 0.5
    float wetness = 0.0f;           // 0 = dry road, 1 = wet road

    float camX = 0.0f, camY = 0.0f, camZoom = 1.0f;

    int simClock() {
        return (int)simTime;
    }


    void myInit() {
        glClearColor(0.96f, 0.96f, 0.96f, 1.0f); // Light gray background

        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluOrtho2D(-1.0, 1.0, -1.0, 1.0); // x: (-1, 1), y: (-1, 1)

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        // Optional: Seed for random stars in night mode
        //srand(time(NULL));
    }

    // Function to draw a filled circle
    void drawFilledCircle(GLfloat x, GLfloat y, GLfloat radius) {
        int i;
        int triangleAmount = 20; //# of triangles used to draw circle

        GLfloat twicePi = 2.0f * 3.14159265f;

        glBegin(GL_TRIANGLE_FAN);
        glVertex2f(x, y); // center of circle
        for (i = 0; i <= triangleAmount; i++) {
            glVertex2f(
                x + (radius * cos(i * twicePi / triangleAmount)),
                y + (radius * sin(i * twicePi / triangleAmount))
            );
        }
        glEnd();
    }

    void drawRect(float x1, float y1, float x2, float y2) {
        glBegin(GL_QUADS);
        glVertex2f(x1, y1);
        glVertex2f(x2, y1);
        glVertex2f(x2, y2);
        glVertex2f(x1, y2);
        glEnd();
    }

    // =====================================================================
    //  SOUND  (all sounds are generated in code, no .wav files needed)
    //  Each sound has its own waveOut handle, so Windows mixes them together.
    // =====================================================================
    const int SAMPLE_RATE = 22050;
    const float PI = 3.14159265f;

    struct Sound {
        HWAVEOUT device;
        WAVEHDR header;
        vector<short> samples;
        bool ready;
    };

    Sound citySound, rainSound, trainSound, thunderSound, hornSound, bellSound, sirenSound, whistleSound;
    bool soundOn = true;

    // Random number between -1 and 1 (white noise)
    float noise() {
        return 2.0f * rand() / (float)RAND_MAX - 1.0f;
    }

    // Blend the extra tail into the beginning so the loop has no "click"
    void makeSeamless(vector<float>& wave, int length) {
        int extra = (int)wave.size() - length;
        for (int i = 0; i < extra; i++) {
            float k = (float)i / extra;
            wave[i] = wave[i] * k + wave[length + i] * (1.0f - k);
        }
        wave.resize(length);
    }

    // Scale the wave to the wanted volume and open a sound device for it
    void loadSound(Sound& s, const vector<float>& wave, float volume, bool loop) {
        float peak = 0.0001f;
        for (size_t i = 0; i < wave.size(); i++) {
            if (fabs(wave[i]) > peak) peak = fabs(wave[i]);
        }
        s.samples.resize(wave.size());
        for (size_t i = 0; i < wave.size(); i++) {
            s.samples[i] = (short)(wave[i] / peak * volume * 32000.0f);
        }

        WAVEFORMATEX format;
        ZeroMemory(&format, sizeof(format));
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = SAMPLE_RATE;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 2;
        format.nAvgBytesPerSec = SAMPLE_RATE * 2;

        s.ready = false;
        if (waveOutOpen(&s.device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            return; // No speaker: the animation still runs without sound
        }

        ZeroMemory(&s.header, sizeof(s.header));
        s.header.lpData = (LPSTR)&s.samples[0];
        s.header.dwBufferLength = (DWORD)(s.samples.size() * sizeof(short));
        waveOutPrepareHeader(s.device, &s.header, sizeof(WAVEHDR));
        if (loop) {
            s.header.dwFlags |= WHDR_BEGINLOOP | WHDR_ENDLOOP;
            s.header.dwLoops = 0xFFFFFFFF; // Repeat forever
        }
        s.ready = true;
    }

    void stopSound(Sound& s) {
        if (s.ready) waveOutReset(s.device);
    }

    void playSound(Sound& s) {
        if (!s.ready || !soundOn) return;
        waveOutReset(s.device); // Restart if it is already playing
        waveOutWrite(s.device, &s.header, sizeof(WAVEHDR));
    }

    void initSounds() {
        const int fade = SAMPLE_RATE / 2;

        // City: low traffic hum + soft footsteps (8 seconds, loop)
        int length = SAMPLE_RATE * 8;
        vector<float> city(length + fade);
        float low = 0.0f, low2 = 0.0f;
        for (size_t i = 0; i < city.size(); i++) {
            low += 0.03f * (noise() - low);
            low2 += 0.03f * (low - low2);
            city[i] = low2 * 6.0f;
        }
        makeSeamless(city, length);
        for (int step = 0; step < 20; step++) {        // 20 steps in 8 seconds
            int start = step * length / 20;
            float tap = 0.0f;
            for (int i = 0; i < 1300; i++) {
                tap += 0.25f * (noise() - tap);
                city[start + i] += tap * 0.7f * exp(-i / 250.0f);
            }
        }
        loadSound(citySound, city, 0.35f, true);

        // Rain: soft hiss + small random drops (6 seconds, loop)
        length = SAMPLE_RATE * 6;
        vector<float> rainWave(length + fade);
        float drop = 0.0f;
        low = 0.0f;
        for (size_t i = 0; i < rainWave.size(); i++) {
            float n = noise();
            low += 0.35f * (n - low);
            if (rand() % 180 == 0) drop = 0.8f;
            drop *= 0.985f;
            rainWave[i] = low * 0.6f + n * drop * 0.5f;
        }
        makeSeamless(rainWave, length);
        loadSound(rainSound, rainWave, 0.40f, true);

        // Train: rumble + "clack-clack" of the wheels (6 seconds, plays once)
        length = SAMPLE_RATE * 6;
        vector<float> train(length);
        low = 0.0f;
        for (int i = 0; i < length; i++) {
            float t = (float)i / SAMPLE_RATE;
            low += 0.06f * (noise() - low);
            float beat = fmod(t, 0.6f);
            float clack = exp(-beat * 45.0f);
            if (beat > 0.14f) clack += exp(-(beat - 0.14f) * 45.0f);
            float hum = 0.10f * sin(2 * PI * 95.0f * t) + 0.05f * sin(2 * PI * 190.0f * t);
            float volume = sin(PI * i / length);       // comes near, goes away
            train[i] = (low * 1.2f + hum + clack * noise() * 0.35f) * volume;
        }
        loadSound(trainSound, train, 0.45f, false);

        // Thunder: deep rolling noise (4 seconds, plays once)
        length = SAMPLE_RATE * 4;
        vector<float> thunder(length);
        low = low2 = 0.0f;
        for (int i = 0; i < length; i++) {
            float t = (float)i / SAMPLE_RATE;
            low += 0.05f * (noise() - low);
            low2 += 0.05f * (low - low2);
            float roll = 0.7f + 0.3f * sin(2 * PI * 2.3f * t);
            float attack = t < 0.05f ? t / 0.05f : 1.0f;
            float end = t > 3.5f ? (4.0f - t) / 0.5f : 1.0f;
            thunder[i] = low2 * roll * attack * end * exp(-t * 1.1f);
        }
        loadSound(thunderSound, thunder, 0.85f, false);

        // Horn: two short beeps (0.6 seconds, plays once)
        length = SAMPLE_RATE * 6 / 10;
        vector<float> horn(length);
        for (int i = 0; i < length; i++) {
            float t = (float)i / SAMPLE_RATE;
            float beep = fmod(t, 0.3f);
            float volume = 0.0f;
            if (beep < 0.2f) {
                volume = 1.0f;
                if (beep < 0.01f) volume = beep / 0.01f;
                if (beep > 0.18f) volume = (0.2f - beep) / 0.02f;
            }
            float tone = sin(2 * PI * 420.0f * t) + sin(2 * PI * 530.0f * t)
                       + 0.4f * sin(2 * PI * 840.0f * t) + 0.4f * sin(2 * PI * 1060.0f * t);
            horn[i] = tone * volume;
        }
        loadSound(hornSound, horn, 0.30f, false);

        // Bell: "ding-dong" for the shop door and the train (1.2 seconds, plays once)
        length = SAMPLE_RATE * 12 / 10;
        vector<float> bell(length);
        for (int i = 0; i < length; i++) {
            float t = (float)i / SAMPLE_RATE;
            float t2 = t - 0.35f;
            bell[i] = sin(2 * PI * 880.0f * t) * exp(-t * 6.0f);
            if (t2 > 0) bell[i] += sin(2 * PI * 660.0f * t2) * exp(-t2 * 5.0f);
        }
        loadSound(bellSound, bell, 0.16f, false);

        // Ambulance siren: two notes, one second each (loop)
        length = SAMPLE_RATE * 2;
        vector<float> siren(length);
        for (int i = 0; i < length; i++) {
            float t = (float)i / SAMPLE_RATE;
            float note = t < 1.0f ? 900.0f : 680.0f;
            siren[i] = sin(2 * PI * note * t) + 0.35f * sin(4 * PI * note * t);
        }
        loadSound(sirenSound, siren, 0.20f, true);

        // Police whistle (0.6 seconds, plays once)
        length = SAMPLE_RATE * 6 / 10;
        vector<float> whistle(length);
        for (int i = 0; i < length; i++) {
            float t = (float)i / SAMPLE_RATE;
            float shake = 0.65f + 0.35f * sin(2 * PI * 32.0f * t);
            float edge = t < 0.02f ? t / 0.02f : (t > 0.52f ? (0.6f - t) / 0.08f : 1.0f);
            whistle[i] = (sin(2 * PI * 2700.0f * t) + 0.15f * noise()) * shake * edge;
        }
        loadSound(whistleSound, whistle, 0.14f, false);
    }

    // =====================================================================
    //  RAIN
    // =====================================================================
    const int DROP_COUNT = 320;
    const int SPLASH_COUNT = 40;

    struct RainDrop { float x, y, speed, length; };
    struct Splash { float x, y, age; };            // age goes from 0 to 1

    RainDrop drops[DROP_COUNT];
    Splash splashes[SPLASH_COUNT];

    bool isRaining = false;      // Starts as a normal day, R key turns rain on / off
    int thunderTimer = 250;      // Frames until the next lightning
    float lightning = 0.0f;      // Brightness of the lightning flash

    // Random number between a and b
    float randomBetween(float a, float b) {
        return a + (b - a) * rand() / (float)RAND_MAX;
    }

    void resetSplash(Splash& s, float age) {
        s.x = randomBetween(-1.0f, 1.0f);
        s.y = randomBetween(-0.92f, -0.12f);       // Only on the ground
        s.age = age;
    }

    void initRain() {
        for (int i = 0; i < DROP_COUNT; i++) {
            drops[i].x = randomBetween(-1.0f, 1.3f);
            drops[i].y = randomBetween(-1.0f, 1.1f);
            drops[i].speed = randomBetween(0.022f, 0.038f);
            drops[i].length = drops[i].speed * 1.3f; // Faster drop = longer line
        }
        for (int i = 0; i < SPLASH_COUNT; i++) {
            resetSplash(splashes[i], randomBetween(0.0f, 1.0f));
        }
    }

    void updateRain() {
        if (lightning > 0.0f) lightning -= 0.04f;
        if (!isRaining) return;

        for (int i = 0; i < DROP_COUNT; i++) {
            drops[i].y -= drops[i].speed;
            drops[i].x -= drops[i].speed * 0.18f;  // Wind
            if (drops[i].y < -1.0f) {
                drops[i].y = randomBetween(1.0f, 1.2f);
                drops[i].x = randomBetween(-1.0f, 1.3f);
            }
        }
        for (int i = 0; i < SPLASH_COUNT; i++) {
            splashes[i].age += 0.07f;
            if (splashes[i].age > 1.0f) resetSplash(splashes[i], 0.0f);
        }

        thunderTimer--;
        if (thunderTimer <= 0) {
            lightning = 0.6f;
            playSound(thunderSound);
            thunderTimer = 500 + rand() % 500;
        }
    }

    // Transparent colour over a part of the screen
    void drawOverlay(float bottom, float r, float g, float b, float alpha) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(r, g, b, alpha);
        glBegin(GL_QUADS);
        glVertex2f(-1.0f, bottom);
        glVertex2f( 1.0f, bottom);
        glVertex2f( 1.0f, 1.0f);
        glVertex2f(-1.0f, 1.0f);
        glEnd();
        glDisable(GL_BLEND);
    }

    void drawRain() {
        if (isRaining) {
            drawOverlay(-1.0f, 0.10f, 0.13f, 0.20f, 0.16f); // Darker, cloudy light

            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

            // Falling drops
            glLineWidth(1.0f);
            glColor4f(0.80f, 0.88f, 1.0f, 0.42f);
            glBegin(GL_LINES);
            for (int i = 0; i < DROP_COUNT; i++) {
                glVertex2f(drops[i].x, drops[i].y);
                glVertex2f(drops[i].x + drops[i].length * 0.18f, drops[i].y + drops[i].length);
            }
            glEnd();

            // Splash rings on the ground
            glLineWidth(1.0f);
            for (int i = 0; i < SPLASH_COUNT; i++) {
                float radius = 0.003f + 0.009f * splashes[i].age;
                glColor4f(0.85f, 0.92f, 1.0f, 0.7f * (1.0f - splashes[i].age));
                glBegin(GL_LINE_LOOP);
                for (int k = 0; k < 12; k++) {
                    float a = 2 * PI * k / 12;
                    glVertex2f(splashes[i].x + radius * cos(a), splashes[i].y + radius * 0.4f * sin(a));
                }
                glEnd();
            }
            glDisable(GL_BLEND);
        }

        if (lightning > 0.0f) {
            drawOverlay(-1.0f, 1.0f, 1.0f, 1.0f, lightning);
        }
    }

    // =====================================================================
    //  WALKING PEOPLE
    // =====================================================================
    struct Person {
        float x, y;            // Position of the feet
        float speed;           // + walks right, - walks left
        float scale;           // Size
        float phase;           // Position in the walking cycle
        float shirt[3];
        float pants[3];
        float umbrella[3];
        bool longHair;
    };

    const float LEG = 0.028f;          // Upper leg = lower leg
    const float LEG_SWING = 0.45f;     // Maximum leg angle (radian)
    const float X_FIX = 0.75f;         // Window is 1000x750, so make x narrower

    // People further back (higher y) come first, so nearer people cover them
    const int PEOPLE_COUNT = 8;
    Person people[PEOPLE_COUNT] = {
        { -0.90f, -0.125f,  0.0016f, 0.92f, 0.0f, {0.85f,0.25f,0.25f}, {0.15f,0.18f,0.30f}, {0.80f,0.15f,0.20f}, false },
        {  0.40f, -0.128f, -0.0014f, 0.88f, 1.0f, {0.95f,0.75f,0.20f}, {0.30f,0.20f,0.35f}, {0.20f,0.55f,0.80f}, true  },
        { -0.25f, -0.135f,  0.0019f, 0.96f, 2.0f, {0.20f,0.55f,0.35f}, {0.20f,0.20f,0.22f}, {0.15f,0.15f,0.18f}, false },
        {  0.95f, -0.142f, -0.0018f, 1.00f, 3.0f, {0.25f,0.40f,0.80f}, {0.35f,0.28f,0.20f}, {0.95f,0.70f,0.15f}, false },
        { -0.60f, -0.150f, -0.0015f, 0.98f, 4.0f, {0.85f,0.40f,0.65f}, {0.20f,0.25f,0.45f}, {0.75f,0.30f,0.60f}, true  },
        {  0.15f, -0.158f,  0.0017f, 1.02f, 5.0f, {0.95f,0.95f,0.95f}, {0.15f,0.15f,0.18f}, {0.15f,0.50f,0.35f}, false },
        { -1.05f, -0.165f,  0.0013f, 0.70f, 0.5f, {0.95f,0.50f,0.15f}, {0.20f,0.35f,0.60f}, {0.95f,0.40f,0.20f}, false }, // Child
        { -1.12f, -0.168f,  0.0013f, 1.04f, 2.5f, {0.45f,0.25f,0.60f}, {0.15f,0.15f,0.25f}, {0.35f,0.25f,0.65f}, true  }  // Mother
    };

    void updatePeople() {
        for (int i = 0; i < PEOPLE_COUNT; i++) {
            Person& p = people[i];
            p.x += p.speed;

            // Leg movement depends on the distance walked, so the feet do not slide
            float stepCycle = 4.0f * (2.0f * LEG) * sin(LEG_SWING) * p.scale * X_FIX;
            p.phase += 2 * PI * fabs(p.speed) / stepCycle;
            if (p.phase > 2 * PI) p.phase -= 2 * PI;

            bool child = p.scale < 0.8f;
            if (child && (cityHour < 6.0f || cityHour > 17.0f) && p.x > 1.15f) continue;  // Child stays home at night
            if (p.speed > 0 && p.x > 1.15f) p.x = -1.15f;
            if (p.speed < 0 && p.x < -1.15f) p.x = 1.15f;
        }
    }

    // One part of an arm or leg. Changes x, y to the end of the part.
    // angle 0 = straight down, positive = forward
    void drawLimb(float& x, float& y, float length, float angle, float width) {
        float endX = x + length * sin(angle);
        float endY = y - length * cos(angle);
        float sideX = cos(angle) * width / 2;
        float sideY = sin(angle) * width / 2;
        glBegin(GL_QUADS);
        glVertex2f(x - sideX, y - sideY);
        glVertex2f(x + sideX, y + sideY);
        glVertex2f(endX + sideX, endY + sideY);
        glVertex2f(endX - sideX, endY - sideY);
        glEnd();
        drawFilledCircle(endX, endY, width / 2); // Round joint
        x = endX;
        y = endY;
    }

    void drawLeg(float hipY, float phase, const float pants[3], float shade) {
        float x = 0.0f, y = hipY;
        float thigh = LEG_SWING * sin(phase);
        float knee = cos(phase) > 0 ? 0.8f * cos(phase) : 0.0f; // Bends while moving forward

        glColor3f(pants[0] * shade, pants[1] * shade, pants[2] * shade);
        drawLimb(x, y, LEG, thigh, 0.012f);
        drawLimb(x, y, LEG, thigh - knee, 0.010f);

        // Shoe
        glColor3f(0.08f, 0.08f, 0.08f);
        glBegin(GL_QUADS);
        glVertex2f(x - 0.006f, y - 0.005f);
        glVertex2f(x + 0.013f, y - 0.005f);
        glVertex2f(x + 0.008f, y + 0.003f);
        glVertex2f(x - 0.006f, y + 0.004f);
        glEnd();
    }

    void drawArm(float shoulderY, float upper, float lower, const float shirt[3], float shade) {
        float x = 0.0f, y = shoulderY;
        glColor3f(shirt[0] * shade, shirt[1] * shade, shirt[2] * shade);
        drawLimb(x, y, 0.020f, upper, 0.009f);
        glColor3f(0.80f * shade, 0.58f * shade, 0.42f * shade); // Skin
        drawLimb(x, y, 0.018f, lower, 0.007f);
    }

    void drawPerson(const Person& p) {
        glPushMatrix();
        glTranslatef(p.x, p.y, 0.0f);
        float direction = p.speed > 0 ? 1.0f : -1.0f;  // Mirror when walking left
        glScalef(p.scale * X_FIX * direction, p.scale, 1.0f);

        // Body goes a little up and down with every step
        float hipY = 2.0f * LEG * cos(LEG_SWING * sin(p.phase)) + 0.005f;
        float shoulderY = hipY + 0.040f;
        float headY = hipY + 0.060f;
        float armSwing = 0.5f * sin(p.phase);

        // Far arm and far leg (darker)
        drawArm(shoulderY, armSwing, armSwing + 0.35f, p.shirt, 0.75f);
        drawLeg(hipY, p.phase + PI, p.pants, 0.75f);
        drawLeg(hipY, p.phase, p.pants, 1.0f);

        // Long hair behind the neck
        glColor3f(0.12f, 0.08f, 0.06f);
        if (p.longHair) {
            glBegin(GL_QUADS);
            glVertex2f(-0.015f, headY - 0.024f);
            glVertex2f(-0.004f, headY - 0.024f);
            glVertex2f( 0.000f, headY + 0.004f);
            glVertex2f(-0.013f, headY + 0.004f);
            glEnd();
        }

        // Body
        glColor3f(p.shirt[0], p.shirt[1], p.shirt[2]);
        glBegin(GL_QUADS);
        glVertex2f(-0.010f, hipY - 0.004f);
        glVertex2f( 0.010f, hipY - 0.004f);
        glVertex2f( 0.011f, shoulderY + 0.004f);
        glVertex2f(-0.011f, shoulderY + 0.004f);
        glEnd();

        // Neck, hair and head
        glColor3f(0.80f, 0.58f, 0.42f);
        glBegin(GL_QUADS);
        glVertex2f(-0.004f, shoulderY + 0.003f);
        glVertex2f( 0.004f, shoulderY + 0.003f);
        glVertex2f( 0.004f, headY);
        glVertex2f(-0.004f, headY);
        glEnd();
        glColor3f(0.12f, 0.08f, 0.06f);
        drawFilledCircle(-0.002f, headY + 0.003f, 0.0135f);
        glColor3f(0.80f, 0.58f, 0.42f);
        drawFilledCircle(0.002f, headY - 0.001f, 0.0115f);

        if (isRaining) {
            // Hand holds an umbrella
            float top = headY + 0.036f;
            glColor3f(0.25f, 0.25f, 0.25f);
            glBegin(GL_QUADS);
            glVertex2f(0.0165f, shoulderY - 0.012f);
            glVertex2f(0.0190f, shoulderY - 0.012f);
            glVertex2f(0.0190f, top);
            glVertex2f(0.0165f, top);
            glEnd();
            drawArm(shoulderY, 0.35f, 1.9f, p.shirt, 0.9f);

            glColor3f(p.umbrella[0], p.umbrella[1], p.umbrella[2]);
            glBegin(GL_TRIANGLE_FAN);
            glVertex2f(0.010f, headY + 0.016f);
            for (int k = 0; k <= 16; k++) {
                float a = PI * k / 16;
                glVertex2f(0.010f + 0.042f * cos(a), headY + 0.016f + 0.026f * sin(a));
            }
            glEnd();
        } else {
            drawArm(shoulderY, -armSwing, -armSwing + 0.35f, p.shirt, 0.9f);
        }

        glPopMatrix();
    }

    void drawPeople() {
        for (int i = 0; i < PEOPLE_COUNT; i++) {
            if (people[i].scale < 0.8f && isNight) continue;     // No child outside at night
            drawPerson(people[i]);
        }
    }

    // Start or stop the looping sounds to match soundOn and isRaining
    void refreshLoopSounds() {
        if (soundOn) playSound(citySound); else stopSound(citySound);
        if (soundOn && isRaining) playSound(rainSound); else stopSound(rainSound);
    }

    void setRain(bool on) {
        if (on == isRaining) return;
        isRaining = on;
        if (isRaining) {
            playSound(rainSound);
        } else {
            lightning = 0.0f;
            stopSound(rainSound);
            stopSound(thunderSound);
        }
    }

    // =====================================================================
    //  TRAFFIC LIGHT
    // =====================================================================
    // 0 = green, 1 = yellow, 2 = red
    int trafficState = 0;
    int trafficStart = 0;            // Time (ms) when the present colour started
    bool trafficAuto = true;         // false = controlled by the buttons
    const int TRAFFIC_TIME[3] = { 7000, 500, 7000 };  // Milliseconds. Yellow = 0.5 second

    void setTrafficState(int state) {
        trafficState = state;
        if (state == 1) playSound(whistleSound);   // Traffic police whistles
        trafficStart = simClock();
    }

    bool ambulanceComing();              // Written below, after the vehicles

    void updateTrafficLight() {
        if (ambulanceComing()) {         // Green for the ambulance
            if (trafficState != 0) setTrafficState(0);
            trafficStart = simClock();
            return;
        }
        int passed = simClock() - trafficStart;
        if (passed < TRAFFIC_TIME[trafficState]) return;
        if (trafficState == 1) setTrafficState(2);          // Yellow always becomes red
        else if (trafficAuto) setTrafficState((trafficState + 1) % 3);
    }

    // Buttons: 0 = red, 1 = yellow, 2 = green, 3 = auto
    void pressTrafficButton(int button) {
        if (button == 3) {
            trafficAuto = true;
            trafficStart = simClock();
            return;
        }
        trafficAuto = false;
        if (button == 2) setTrafficState(0);
        else if (trafficState == 0) setTrafficState(1);     // Yellow first, red after 0.5 second
        else if (button == 1 && trafficState == 2) setTrafficState(1);
    }

    // =====================================================================
    //  VEHICLES: one struct and one array for all of them
    // =====================================================================
    enum { SEDAN, SUV, HATCHBACK, SPORT, PICKUP, TAXI, BIKE, BUS, TRUCK, CNG, RICKSHAW, AMBULANCE, POLICE, SCHOOL_BUS };

    // Half of the length of every type, in the same order
    const float HALF_LENGTH[14] = { 0.072f, 0.076f, 0.058f, 0.078f, 0.080f, 0.072f, 0.046f,
                                    0.144f, 0.130f, 0.048f, 0.055f, 0.095f, 0.076f, 0.144f };

    // Lanes 0, 1 = upper road (going right).  Lanes 2, 3 = lower road (going left).
    const float LANE_Y[4] = { -0.325f, -0.465f, -0.745f, -0.885f };   // Bottom of the wheels
    const float MIDDLE_Y = -0.395f;                                   // Ambulance and police drive between the lanes

    struct Vehicle {
        int type;
        int lane;
        float x;
        float maxSpeed;
        float color[3];
        bool active;
        float y;           // Bottom of the wheels
        float speed;       // Present speed
        float wheel;       // Wheel angle in degrees
        int stopTimer;     // Bus: frames left at the bus stop
        bool served;       // Bus: already stopped in this round
        bool braking;
        bool overtaking;   // Passing the rickshaw in the next lane
    };

    // Numbers 0 to 4 are special, so new vehicles must be added at the END of the list
    const int RED_BUS_ID = 0, AMBULANCE_ID = 1, FAST_CAR_ID = 2, POLICE_ID = 3, SCHOOL_BUS_ID = 4;
    const int VEHICLE_COUNT = 19;

    Vehicle vehicles[VEHICLE_COUNT] = {
        { BUS,       0, -1.25f, 0.0045f, {0.80f,0.20f,0.22f}, true,  -0.325f, 0.0f, 0.0f, 0, false, false, false },
        { AMBULANCE, 0, -1.40f, 0.0105f, {0.97f,0.97f,0.97f}, false, -0.395f, 0.0f, 0.0f, 0, false, false, false },
        { SPORT,     0, -1.40f, 0.0100f, {0.95f,0.75f,0.10f}, false, -0.395f, 0.0f, 0.0f, 0, false, false, false },
        { POLICE,    0, -1.80f, 0.0106f, {0.12f,0.20f,0.45f}, false, -0.395f, 0.0f, 0.0f, 0, false, false, false },
        { SCHOOL_BUS, 3, 1.30f, 0.0044f, {0.98f,0.75f,0.08f}, false, -0.885f, 0.0f, 0.0f, 0, false, false, false },
        { TRUCK,     0,  0.10f, 0.0034f, {0.20f,0.35f,0.75f}, true,  -0.325f, 0.0f, 0.0f, 0, false, false, false },
        { PICKUP,    0,  0.55f, 0.0042f, {0.75f,0.75f,0.78f}, true,  -0.325f, 0.0f, 0.0f, 0, false, false, false },
        { SEDAN,     1, -0.45f, 0.0052f, {0.80f,0.20f,0.20f}, true,  -0.465f, 0.0f, 0.0f, 0, false, false, false },
        { CNG,       1,  0.15f, 0.0042f, {0.10f,0.55f,0.30f}, true,  -0.465f, 0.0f, 0.0f, 0, false, false, false },
        { SUV,       1,  0.85f, 0.0048f, {0.18f,0.20f,0.24f}, true,  -0.465f, 0.0f, 0.0f, 0, false, false, false },
        { BIKE,      1, -0.90f, 0.0058f, {0.20f,0.55f,0.80f}, true,  -0.465f, 0.0f, 0.0f, 0, false, false, false },
        { SEDAN,     2,  0.35f, 0.0050f, {0.20f,0.40f,0.80f}, true,  -0.745f, 0.0f, 0.0f, 0, false, false, false },
        { HATCHBACK, 2,  0.75f, 0.0046f, {0.95f,0.95f,0.96f}, true,  -0.745f, 0.0f, 0.0f, 0, false, false, false },
        { CNG,       2, -0.35f, 0.0040f, {0.10f,0.55f,0.30f}, true,  -0.745f, 0.0f, 0.0f, 0, false, false, false },
        { TAXI,      2,  1.10f, 0.0047f, {0.98f,0.80f,0.12f}, true,  -0.745f, 0.0f, 0.0f, 0, false, false, false },
        { SPORT,     2, -0.75f, 0.0054f, {0.85f,0.12f,0.15f}, true,  -0.745f, 0.0f, 0.0f, 0, false, false, false },
        { RICKSHAW,  3,  0.05f, 0.0029f, {0.80f,0.15f,0.35f}, true,  -0.885f, 0.0f, 0.0f, 0, false, false, false },
        { BUS,       3,  1.00f, 0.0042f, {0.12f,0.55f,0.62f}, true,  -0.885f, 0.0f, 0.0f, 0, false, false, false },
        { BIKE,      3, -0.55f, 0.0050f, {0.90f,0.15f,0.12f}, true,  -0.885f, 0.0f, 0.0f, 0, false, false, false }
    };

    // These drive in the middle of the upper road
    bool isSpecial(int id) {
        return id == AMBULANCE_ID || id == FAST_CAR_ID || id == POLICE_ID;
    }

    float directionOf(const Vehicle& v) {
        return v.lane < 2 ? 1.0f : -1.0f;
    }

    // Is a vehicle standing or moving on the zebra crossing?
    bool zebraIsFree() {
        for (int i = 0; i < VEHICLE_COUNT; i++) {
            const Vehicle& v = vehicles[i];
            float half = HALF_LENGTH[v.type];
            if (v.active && v.x + half > 0.59f && v.x - half < 0.81f) return false;
        }
        return true;
    }

    bool ambulanceComing() {
        const Vehicle& a = vehicles[AMBULANCE_ID];
        return a.active && a.x < 0.90f;
    }

    // =====================================================================
    //  PEOPLE CROSSING THE ROAD
    // =====================================================================
    enum { COMING, WAITING, CROSSING, LEAVING };

    struct Crosser {
        Person p;
        float slot;        // x position on the zebra crossing
        int side;          // 0 = upper walkway, 1 = lower walkway
        int state;
    };

    const float UPPER_Y = -0.165f;
    const float LOWER_Y = -0.968f;
    const int CROSSER_COUNT = 6;

    Crosser crossers[CROSSER_COUNT] = {
        { { 0.625f, UPPER_Y,  0.0022f, 0.98f, 0.0f, {0.90f,0.35f,0.20f}, {0.18f,0.20f,0.35f}, {0.90f,0.30f,0.20f}, false }, 0.625f, 0, WAITING },
        { { 0.725f, UPPER_Y,  0.0021f, 0.94f, 1.0f, {0.20f,0.60f,0.65f}, {0.25f,0.20f,0.30f}, {0.20f,0.65f,0.65f}, true  }, 0.725f, 0, WAITING },
        { { 0.650f, LOWER_Y,  0.0020f, 1.10f, 2.0f, {0.35f,0.45f,0.85f}, {0.20f,0.20f,0.22f}, {0.20f,0.30f,0.70f}, false }, 0.650f, 1, WAITING },
        { { 0.775f, LOWER_Y,  0.0021f, 1.08f, 3.0f, {0.85f,0.30f,0.50f}, {0.25f,0.25f,0.45f}, {0.85f,0.35f,0.55f}, true  }, 0.775f, 1, WAITING },
        { { 0.100f, LOWER_Y,  0.0024f, 1.10f, 4.0f, {0.95f,0.80f,0.30f}, {0.30f,0.22f,0.18f}, {0.95f,0.75f,0.20f}, false }, 0.675f, 1, COMING  },
        { { 1.100f, UPPER_Y, -0.0020f, 0.96f, 5.0f, {0.40f,0.65f,0.30f}, {0.15f,0.15f,0.20f}, {0.35f,0.60f,0.30f}, false }, 0.750f, 0, COMING  }
    };

    bool someoneCrossing() {
        for (int i = 0; i < CROSSER_COUNT; i++) {
            if (crossers[i].state == CROSSING) return true;
        }
        return false;
    }

    void updateCrossers() {
        // Start only when it is red, no vehicle is on the zebra and enough time is left
        int passed = simClock() - trafficStart;
        bool canStart = trafficState == 2 && zebraIsFree() && (!trafficAuto || passed < 2500);

        for (int i = 0; i < CROSSER_COUNT; i++) {
            Crosser& c = crossers[i];

            if (c.state == COMING || c.state == LEAVING) {
                c.p.x += c.p.speed;
                c.p.phase += 2 * PI * fabs(c.p.speed) / (8.0f * LEG * sin(LEG_SWING) * c.p.scale * X_FIX);
            }

            if (c.state == COMING) {
                bool arrived = c.p.speed > 0 ? c.p.x >= c.slot : c.p.x <= c.slot;
                if (arrived) {
                    c.p.x = c.slot;
                    c.state = WAITING;
                }
            } else if (c.state == WAITING) {
                if (canStart) {
                    c.state = CROSSING;
                    c.p.phase = 0.0f;
                }
            } else if (c.state == CROSSING) {
                float speed = trafficState == 2 ? 0.0036f : 0.0060f; // Hurry if light changed
                c.p.phase += speed * 45.0f;
                c.p.y += c.side == 0 ? -speed : speed;
                c.p.scale = 0.96f + 0.14f * (UPPER_Y - c.p.y) / (UPPER_Y - LOWER_Y); // Near = bigger

                bool arrived = c.side == 0 ? c.p.y <= LOWER_Y : c.p.y >= UPPER_Y;
                if (arrived) {
                    c.side = 1 - c.side;
                    c.p.y = c.side == 0 ? UPPER_Y : LOWER_Y;
                    c.state = LEAVING;
                    c.p.speed = fabs(c.p.speed) * (rand() % 3 == 0 ? -1.0f : 1.0f);
                }
            } else if (c.p.x > 1.12f || c.p.x < -1.12f) {
                c.p.speed = -c.p.speed;      // Out of the screen: turn and come back
                c.state = COMING;
            }

            if (c.p.phase > 2 * PI) c.p.phase -= 2 * PI;
        }
    }

    bool hideLeftArm = false;    // true when another function draws the left arm

    // Person seen from the front or from the back (waiting or crossing)
    void drawPersonFront(const Person& p, bool back, bool walking) {
        glPushMatrix();
        glTranslatef(p.x, p.y, 0.0f);
        glScalef(p.scale * X_FIX, p.scale, 1.0f);

        float swing = walking ? sin(p.phase) : 0.0f;
        float hipY = 2.0f * LEG + 0.004f;
        float shoulderY = hipY + 0.040f;
        float headY = hipY + 0.060f;

        // Legs: one foot is lifted while the other one is on the ground
        for (int side = -1; side <= 1; side += 2) {
            float lift = swing * side > 0 ? swing * side * 0.013f : 0.0f;
            float x = side * 0.0058f;
            glColor3f(p.pants[0], p.pants[1], p.pants[2]);
            glBegin(GL_QUADS);
            glVertex2f(x - 0.0050f, lift);
            glVertex2f(x + 0.0050f, lift);
            glVertex2f(x + 0.0055f, hipY);
            glVertex2f(x - 0.0055f, hipY);
            glEnd();
            glColor3f(0.08f, 0.08f, 0.08f);
            glBegin(GL_QUADS);
            glVertex2f(x - 0.0060f, lift - 0.005f);
            glVertex2f(x + 0.0060f, lift - 0.005f);
            glVertex2f(x + 0.0050f, lift + 0.003f);
            glVertex2f(x - 0.0050f, lift + 0.003f);
            glEnd();
        }

        // Arms
        for (int side = -1; side <= 1; side += 2) {
            if (side == -1 && hideLeftArm) continue;
            float x = side * 0.0135f, y = shoulderY;
            if (isRaining && side == 1) {            // This hand holds the umbrella
                glColor3f(p.shirt[0] * 0.85f, p.shirt[1] * 0.85f, p.shirt[2] * 0.85f);
                drawLimb(x, y, 0.016f, 0.4f, 0.008f);
                glColor3f(0.80f, 0.58f, 0.42f);
                drawLimb(x, y, 0.014f, 2.9f, 0.007f);
                continue;
            }
            float length = 0.018f - 0.004f * swing * side;
            glColor3f(p.shirt[0] * 0.85f, p.shirt[1] * 0.85f, p.shirt[2] * 0.85f);
            drawLimb(x, y, 0.019f, side * 0.15f, 0.008f);
            glColor3f(0.80f, 0.58f, 0.42f);
            drawLimb(x, y, length, 0.0f, 0.007f);
        }

        // Body
        glColor3f(p.shirt[0], p.shirt[1], p.shirt[2]);
        glBegin(GL_QUADS);
        glVertex2f(-0.0115f, hipY - 0.004f);
        glVertex2f( 0.0115f, hipY - 0.004f);
        glVertex2f( 0.0140f, shoulderY + 0.004f);
        glVertex2f(-0.0140f, shoulderY + 0.004f);
        glEnd();

        // Hair, neck and face
        glColor3f(0.12f, 0.08f, 0.06f);
        if (p.longHair) {
            glBegin(GL_QUADS);
            glVertex2f(-0.0130f, headY - 0.022f);
            glVertex2f( 0.0130f, headY - 0.022f);
            glVertex2f( 0.0130f, headY + 0.003f);
            glVertex2f(-0.0130f, headY + 0.003f);
            glEnd();
        }
        drawFilledCircle(0.0f, headY + 0.002f, 0.0135f);
        if (!back) {
            glColor3f(0.80f, 0.58f, 0.42f);
            glBegin(GL_QUADS);
            glVertex2f(-0.004f, shoulderY + 0.002f);
            glVertex2f( 0.004f, shoulderY + 0.002f);
            glVertex2f( 0.004f, headY);
            glVertex2f(-0.004f, headY);
            glEnd();
            drawFilledCircle(0.0f, headY - 0.002f, 0.0110f);
        }

        if (isRaining) {
            glColor3f(0.25f, 0.25f, 0.25f);
            glBegin(GL_QUADS);
            glVertex2f(0.0215f, shoulderY - 0.006f);
            glVertex2f(0.0240f, shoulderY - 0.006f);
            glVertex2f(0.0240f, headY + 0.036f);
            glVertex2f(0.0215f, headY + 0.036f);
            glEnd();
            glColor3f(p.umbrella[0], p.umbrella[1], p.umbrella[2]);
            glBegin(GL_TRIANGLE_FAN);
            glVertex2f(0.010f, headY + 0.016f);
            for (int k = 0; k <= 16; k++) {
                float a = PI * k / 16;
                glVertex2f(0.010f + 0.042f * cos(a), headY + 0.016f + 0.026f * sin(a));
            }
            glEnd();
        }
        glPopMatrix();
    }

    // Draw only the people whose feet are between bottom and top
    void drawCrossers(float bottom, float top) {
        for (int i = 0; i < CROSSER_COUNT; i++) {
            const Crosser& c = crossers[i];
            if (c.p.y <= bottom || c.p.y > top) continue;
            if (c.state == COMING || c.state == LEAVING) drawPerson(c.p);
            else drawPersonFront(c.p, c.side == 1, c.state == CROSSING);
        }
    }

    // =====================================================================
    //  TRAIN STOP AND METRO STATION
    // =====================================================================
    const float TRAIN_STOP = 0.71f;      // The second door is in the station
    float trainNow = 0.009f;             // Present speed of the train
    int trainWait = 0;                   // Frames left at the station
    bool trainServed = false;            // Already stopped in this trip?

    // Helpers for people who go somewhere
    void addSteps(Person& p, float distance) {
        p.phase += 2 * PI * distance / (8.0f * LEG * sin(LEG_SWING) * p.scale * X_FIX);
        if (p.phase > 2 * PI) p.phase -= 2 * PI;
    }

    // Walk towards targetX. Returns true when the person is there.
    bool walkTo(Person& p, float targetX) {
        float step = fabs(p.speed);
        p.speed = targetX > p.x ? step : -step;
        if (fabs(targetX - p.x) <= step) {
            p.x = targetX;
            return true;
        }
        p.x += p.speed;
        addSteps(p, step);
        return false;
    }

    enum { SIDE_VIEW, FRONT_VIEW, BACK_VIEW };

    // Under a roof nobody needs an umbrella
    void drawIndoorPerson(const Person& p, int view, bool walking) {
        bool rain = isRaining;
        isRaining = false;
        if (view == SIDE_VIEW) drawPerson(p);
        else drawPersonFront(p, view == BACK_VIEW, walking);
        isRaining = rain;
    }

    const float STREET_Y = -0.140f;

    // ----- Metro passengers: street -> stairs -> platform -> train -> back to the street -----
    enum { M_COMING, M_UP, M_HALL_UP, M_TO_SPOT, M_WAIT, M_BOARD, M_RIDING, M_ALIGHT, M_TO_EXIT, M_HALL_DOWN, M_DOWN, M_LEAVING };

    struct Rider {
        Person p;
        float size;        // Normal size
        float spot;        // Waiting place on the platform
        int state;
        int timer;
    };

    const float PLATFORM_Y = 0.569f;
    const float STATION_DOOR = 0.65f;    // Train door when the train is standing
    const float STAIRS_TOP = 0.015f;
    const int RIDER_COUNT = 6;

    Rider riders[RIDER_COUNT] = {
        { { 0.55f, PLATFORM_Y,  0.0024f, 0.92f, 0.0f, {0.85f,0.30f,0.25f}, {0.20f,0.22f,0.35f}, {0.80f,0.25f,0.25f}, false }, 0.98f, 0.55f, M_WAIT,   0 },
        { { 0.79f, PLATFORM_Y,  0.0022f, 0.90f, 1.0f, {0.25f,0.60f,0.45f}, {0.30f,0.22f,0.30f}, {0.20f,0.60f,0.45f}, true  }, 0.95f, 0.79f, M_WAIT,   0 },
        { { 0.65f, PLATFORM_Y,  0.0023f, 0.92f, 2.0f, {0.95f,0.70f,0.25f}, {0.18f,0.18f,0.22f}, {0.95f,0.65f,0.20f}, false }, 1.00f, 0.74f, M_RIDING, 0 },
        { { 0.65f, PLATFORM_Y,  0.0021f, 0.90f, 3.0f, {0.60f,0.40f,0.75f}, {0.22f,0.24f,0.40f}, {0.55f,0.35f,0.75f}, true  }, 0.96f, 0.60f, M_RIDING, 0 },
        { { 0.30f, STREET_Y,    0.0023f, 0.98f, 4.0f, {0.30f,0.50f,0.80f}, {0.25f,0.22f,0.20f}, {0.25f,0.45f,0.80f}, false }, 0.98f, 0.83f, M_COMING, 0 },
        { {-0.30f, STREET_Y,    0.0022f, 0.96f, 5.0f, {0.90f,0.90f,0.85f}, {0.20f,0.30f,0.35f}, {0.30f,0.65f,0.70f}, false }, 0.96f, 0.625f, M_COMING, 0 }
    };
    float trainDoor = 0.0f;              // 0 = closed, 1 = open

    // Someone is walking through the train door
    bool trainDoorBusy() {
        for (int i = 0; i < RIDER_COUNT; i++) {
            if (riders[i].state == M_BOARD || riders[i].state == M_ALIGHT) return true;
        }
        return false;
    }

    // Smaller when higher on the stairs (further away)
    void setStairSize(Rider& r) {
        float k = (r.p.y + 0.10f) / (STAIRS_TOP + 0.10f);
        if (k < 0.0f) k = 0.0f;
        r.p.scale = r.size * (1.0f - 0.38f * k);
    }

    void updateRiders() {
        for (int i = 0; i < RIDER_COUNT; i++) {
            Rider& r = riders[i];
            switch (r.state) {
            case M_COMING:
                if (walkTo(r.p, 0.682f)) r.state = M_UP;
                break;
            case M_UP:                                   // Climb the stairs
                r.p.y += 0.0012f;
                r.p.phase += 0.13f;
                setStairSize(r);
                if (r.p.y >= STAIRS_TOP) { r.state = M_HALL_UP; r.timer = 70; }
                break;
            case M_HALL_UP:                              // Inside, buying a ticket
                if (--r.timer <= 0) {
                    r.p.x = 0.88f;
                    r.p.y = PLATFORM_Y;
                    r.p.scale = r.size * 0.94f;
                    r.state = M_TO_SPOT;
                }
                break;
            case M_TO_SPOT:
                if (walkTo(r.p, r.spot)) r.state = M_WAIT;
                break;
            case M_WAIT:                                 // Let the others get off first
                if (trainWait > 40 && trainWait < 150) r.state = M_BOARD;
                break;
            case M_BOARD:
                if (walkTo(r.p, STATION_DOOR)) r.state = M_RIDING;
                break;
            case M_ALIGHT:
                if (--r.timer <= 0) {
                    r.p.x = STATION_DOOR;
                    r.p.y = PLATFORM_Y;
                    r.p.scale = r.size * 0.94f;
                    r.state = M_TO_EXIT;
                }
                break;
            case M_TO_EXIT:
                if (walkTo(r.p, 0.88f)) { r.state = M_HALL_DOWN; r.timer = 70; }
                break;
            case M_HALL_DOWN:
                if (--r.timer <= 0) {
                    r.p.x = 0.722f;
                    r.p.y = STAIRS_TOP;
                    r.state = M_DOWN;
                }
                break;
            case M_DOWN:
                r.p.y -= 0.0012f;
                r.p.phase += 0.13f;
                setStairSize(r);
                if (r.p.y <= STREET_Y) {
                    r.p.y = STREET_Y;
                    r.state = M_LEAVING;
                    r.timer = rand() % 2;                // Go left or right
                }
                break;
            case M_LEAVING:
                if (walkTo(r.p, r.timer ? 1.15f : -1.15f)) r.state = M_COMING;
                break;
            }
            if (r.p.phase > 2 * PI) r.p.phase -= 2 * PI;
        }
    }

    // On the platform, in front of the train
    void drawPlatformRiders() {
        for (int i = 0; i < RIDER_COUNT; i++) {
            const Rider& r = riders[i];
            if (r.state == M_WAIT) drawIndoorPerson(r.p, FRONT_VIEW, false);
            if (r.state == M_TO_SPOT || r.state == M_BOARD || r.state == M_TO_EXIT) drawIndoorPerson(r.p, SIDE_VIEW, true);
        }
    }

    // On the stairs and on the walkway
    void drawStreetRiders() {
        for (int i = 0; i < RIDER_COUNT; i++) {
            const Rider& r = riders[i];
            if (r.state == M_COMING || r.state == M_LEAVING) drawPerson(r.p);
            if (r.state == M_UP || r.state == M_DOWN) {
                int view = r.state == M_UP ? BACK_VIEW : FRONT_VIEW;
                if (r.p.y > -0.11f) drawIndoorPerson(r.p, view, true);
                else drawPersonFront(r.p, view == BACK_VIEW, true);
            }
        }
    }

    void updateTrain() {
        // Doors open slowly while the train is standing
        bool open = trainWait > 20 && trainWait < 225;
        trainDoor += open ? 0.05f : -0.05f;
        if (trainDoor > 1.0f) trainDoor = 1.0f;
        if (trainDoor < 0.0f) trainDoor = 0.0f;

        if (trainWait > 0) {             // Standing at the station
            if (trainWait == 30 && trainDoorBusy()) return; // Wait for the last person
            trainWait--;
            if (trainWait == 0) {
                trainServed = true;
                playSound(trainSound);
            }
            return;
        }

        if (!trainServed) {              // Slow down before the station
            float left = TRAIN_STOP - trainPosition;
            trainNow = left * 0.035f + 0.0004f;
            if (trainNow > trainSpeed) trainNow = trainSpeed;
            if (left < 0.001f) {
                trainNow = 0.0f;
                trainWait = 240;
                playSound(bellSound);
                int next = 0;
                for (int i = 0; i < RIDER_COUNT; i++) {
                    if (riders[i].state == M_RIDING) {   // These people get off here
                        riders[i].state = M_ALIGHT;
                        riders[i].timer = 35 + 22 * next++;
                    }
                }
                return;
            }
        } else if (trainNow < trainSpeed) {
            trainNow += 0.00012f;        // Speed up slowly
        }
        trainPosition += trainNow;

        if (trainPosition > 2.0f) {      // New trip
            trainPosition = -1.5f;
            trainServed = false;
            playSound(trainSound);
        }
    }

    // =====================================================================
    //  BUS STOP: people get on and off the red bus
    // =====================================================================
    enum { B_COMING, B_WAIT, B_BOARD, B_RIDING, B_ALIGHT, B_LEAVING };

    struct BusRider {
        Person p;
        float spot;
        int state;
        int timer;
    };

    const float BUS_STOP = -0.87f;       // Middle of the bus when it stands
    const float BUS_DOOR = -0.79f;
    const float BUS_PEOPLE_Y = -0.150f;
    const int BUS_RIDER_COUNT = 4;

    BusRider busRiders[BUS_RIDER_COUNT] = {
        { { -0.94f, BUS_PEOPLE_Y, 0.0024f, 0.96f, 0.0f, {0.30f,0.55f,0.75f}, {0.25f,0.22f,0.20f}, {0.30f,0.55f,0.80f}, false }, -0.94f, B_WAIT,   0 },
        { { -0.90f, BUS_PEOPLE_Y, 0.0022f, 0.93f, 1.0f, {0.90f,0.45f,0.40f}, {0.25f,0.25f,0.42f}, {0.90f,0.45f,0.40f}, true  }, -0.90f, B_WAIT,   0 },
        { { -0.79f, BUS_PEOPLE_Y, 0.0023f, 0.97f, 2.0f, {0.55f,0.70f,0.35f}, {0.18f,0.18f,0.20f}, {0.50f,0.70f,0.30f}, false }, -0.86f, B_RIDING, 0 },
        { { -0.79f, BUS_PEOPLE_Y, 0.0021f, 0.94f, 3.0f, {0.75f,0.55f,0.85f}, {0.30f,0.22f,0.35f}, {0.70f,0.50f,0.85f}, true  }, -0.83f, B_RIDING, 0 }
    };

    bool busDoorBusy() {
        for (int i = 0; i < BUS_RIDER_COUNT; i++) {
            if (busRiders[i].state == B_BOARD || busRiders[i].state == B_ALIGHT) return true;
        }
        return false;
    }

    void updateBusRiders() {
        const Vehicle& bus = vehicles[RED_BUS_ID];
        for (int i = 0; i < BUS_RIDER_COUNT; i++) {
            BusRider& r = busRiders[i];
            switch (r.state) {
            case B_COMING:
                if (walkTo(r.p, r.spot)) r.state = B_WAIT;
                break;
            case B_WAIT:
                if (bus.stopTimer > 30 && bus.stopTimer < 130) r.state = B_BOARD;
                break;
            case B_BOARD:                                // Walk to the door, then step behind the bus
                if (walkTo(r.p, BUS_DOOR)) {
                    r.p.y -= 0.004f;
                    addSteps(r.p, 0.002f);
                    if (r.p.y < -0.315f) r.state = B_RIDING;
                }
                break;
            case B_RIDING:
                if (bus.stopTimer == 199) {
                    r.state = B_ALIGHT;
                    r.timer = 10 + 14 * i;
                    r.p.x = BUS_DOOR;
                    r.p.y = -0.315f;
                }
                break;
            case B_ALIGHT:
                if (--r.timer > 0) break;
                r.p.y += 0.004f;
                addSteps(r.p, 0.002f);
                if (r.p.y >= BUS_PEOPLE_Y) {
                    r.p.y = BUS_PEOPLE_Y;
                    r.state = B_LEAVING;
                }
                break;
            case B_LEAVING:
                if (walkTo(r.p, 1.15f)) r.state = B_COMING;
                break;
            }
        }
    }

    void drawBusRiders() {
        for (int i = 0; i < BUS_RIDER_COUNT; i++) {
            const BusRider& r = busRiders[i];
            if (r.state == B_RIDING || (r.state == B_ALIGHT && r.timer > 0)) continue;
            if (r.state == B_WAIT) drawPersonFront(r.p, false, false);
            else drawPerson(r.p);
        }
    }

    // =====================================================================
    //  AMBULANCE, POLICE CAR AND TRAFFIC POLICE
    // =====================================================================
    // Police work: 0 = nothing, 1 = following a fast car, 2 = both cars stand,
    //              3 = officer walks to the car, 4 = writes a fine, 5 = walks back, 6 = both drive away
    int chasePhase = 0;
    int chaseTimer = 0;
    bool ambulanceWanted = false, chaseWanted = false;
    const float PULL_OVER_X = -0.10f;    // The fast car stops here
    const float OFFICER_Y = -0.408f;

    Person carOfficer = { 0.0f, OFFICER_Y, 0.0024f, 0.98f, 0.0f, {0.45f,0.62f,0.70f}, {0.10f,0.14f,0.28f}, {0.0f,0.0f,0.0f}, false };
    Person patrolOfficer = { -0.20f, -0.146f, 0.0014f, 1.04f, 0.0f, {0.45f,0.62f,0.70f}, {0.10f,0.14f,0.28f}, {0.10f,0.14f,0.28f}, false };
    float patrolTarget = 1.05f;

    void startVehicle(int id, float x) {
        Vehicle& v = vehicles[id];
        v.active = true;
        v.x = x;
        v.y = MIDDLE_Y;
        v.speed = v.maxSpeed;
    }

    // Only one of them uses the middle of the road at one time
    void updateEmergency() {
        bool roadIsFree = !vehicles[AMBULANCE_ID].active && chasePhase == 0;
        if (roadIsFree && ambulanceWanted) {
            ambulanceWanted = false;
            startVehicle(AMBULANCE_ID, -1.40f);
            playSound(sirenSound);
        } else if (roadIsFree && chaseWanted) {
            chaseWanted = false;
            chasePhase = 1;
            startVehicle(FAST_CAR_ID, -1.30f);
            startVehicle(POLICE_ID, -1.75f);
            playSound(whistleSound);
            playSound(sirenSound);
        }

        const Vehicle& fastCar = vehicles[FAST_CAR_ID];
        const Vehicle& police = vehicles[POLICE_ID];
        switch (chasePhase) {
        case 1:
            if (fastCar.speed < 0.0003f && police.speed < 0.0003f && fastCar.x > PULL_OVER_X - 0.02f) {
                chasePhase = 2;
                chaseTimer = 50;
                stopSound(sirenSound);
            }
            break;
        case 2:
            if (--chaseTimer <= 0) {
                chasePhase = 3;
                carOfficer.x = police.x + 0.03f;
            }
            break;
        case 3:
            if (walkTo(carOfficer, fastCar.x + 0.005f)) { chasePhase = 4; chaseTimer = 230; }
            break;
        case 4:
            if (--chaseTimer <= 0) chasePhase = 5;
            break;
        case 5:
            if (walkTo(carOfficer, police.x + 0.03f)) chasePhase = 6;
            break;
        case 6:
            if (!fastCar.active && !police.active) chasePhase = 0;
            break;
        }

        // Officer who walks on the footpath
        if (walkTo(patrolOfficer, patrolTarget)) patrolTarget = -patrolTarget;
    }

    // =====================================================================
    //  VEHICLE MOVEMENT
    // =====================================================================
    bool arrowKey[4] = { false, false, false, false };   // left, right, up, down (true = pressed)

    float minimum(float a, float b) { return a < b ? a : b; }

    // Slower when closer: speed limit for an obstacle at this distance
    float approachSpeed(float distance) {
        return distance <= 0.0f ? 0.0f : distance * 0.06f;
    }

    // Is an ambulance or a police car close to this vehicle?
    bool mustMakeWay(const Vehicle& v) {
        if (v.lane > 1) return false;
        for (int id = AMBULANCE_ID; id <= POLICE_ID; id++) {
            const Vehicle& a = vehicles[id];
            float behind = a.speed > 0.002f ? 0.90f : 0.35f;     // Look further when it is fast
            if (a.active && v.x - a.x > -0.30f && v.x - a.x < behind) return true;
        }
        return false;
    }

    bool laneIsFree(int lane, float x, float half, int except) {
        for (int i = 0; i < VEHICLE_COUNT; i++) {
            const Vehicle& o = vehicles[i];
            if (i == except || !o.active || isSpecial(i) || o.lane != lane) continue;
            if (fabs(o.x - x) < half + HALF_LENGTH[o.type] + 0.04f) return false;
        }
        return true;
    }

    // =====================================================================
    //  SCHOOL: children with school bags, only in the morning and afternoon
    // =====================================================================
    enum { K_HOME, K_TO_STOP, K_WAIT, K_BOARD, K_AT_SCHOOL, K_ALIGHT, K_GO_HOME };

    struct Kid {
        Person p;
        float bag[3];
        float spot;        // Waiting place (bus) or start place (walking)
        int state;
        int timer;
    };

    const float SCHOOL_STOP = 0.15f;                 // Middle of the school bus when it stands
    const float SCHOOL_DOOR = SCHOOL_STOP - 0.1025f; // The bus goes left, so the door is on the left
    const float KID_Y = -0.966f;
    const float BUS_FLOOR_Y = -0.868f;
    const int BUS_KID_COUNT = 5, WALK_KID_COUNT = 3;

    // Go and come back by school bus (lower walkway)
    Kid busKids[BUS_KID_COUNT] = {
        { { 1.15f, KID_Y, 0.0026f, 0.74f, 0.0f, {0.96f,0.96f,0.98f}, {0.12f,0.18f,0.42f}, {0.90f,0.30f,0.30f}, false }, {0.85f,0.20f,0.20f}, 0.090f, K_HOME, 0 },
        { { 1.15f, KID_Y, 0.0025f, 0.70f, 1.0f, {0.96f,0.96f,0.98f}, {0.12f,0.18f,0.42f}, {0.95f,0.55f,0.75f}, true  }, {0.95f,0.45f,0.70f}, 0.128f, K_HOME, 0 },
        { {-1.15f, KID_Y, 0.0027f, 0.76f, 2.0f, {0.96f,0.96f,0.98f}, {0.12f,0.18f,0.42f}, {0.25f,0.55f,0.85f}, false }, {0.15f,0.45f,0.85f}, 0.166f, K_HOME, 0 },
        { { 1.15f, KID_Y, 0.0024f, 0.68f, 3.0f, {0.96f,0.96f,0.98f}, {0.12f,0.18f,0.42f}, {0.95f,0.75f,0.20f}, true  }, {0.95f,0.70f,0.10f}, 0.204f, K_HOME, 0 },
        { { 1.15f, KID_Y, 0.0026f, 0.72f, 4.0f, {0.96f,0.96f,0.98f}, {0.12f,0.18f,0.42f}, {0.35f,0.70f,0.40f}, false }, {0.20f,0.60f,0.30f}, 0.242f, K_HOME, 0 }
    };

    // Walk to school (upper walkway)
    Kid walkKids[WALK_KID_COUNT] = {
        { { -1.15f, -0.152f, 0.0029f, 0.74f, 0.0f, {0.96f,0.96f,0.98f}, {0.12f,0.18f,0.42f}, {0.30f,0.60f,0.85f}, false }, {0.90f,0.45f,0.10f}, -1.15f, K_HOME, 0 },
        { { -1.22f, -0.157f, 0.0029f, 0.70f, 1.5f, {0.96f,0.96f,0.98f}, {0.12f,0.18f,0.42f}, {0.90f,0.45f,0.60f}, true  }, {0.60f,0.30f,0.75f}, -1.22f, K_HOME, 0 },
        { { -1.36f, -0.162f, 0.0030f, 0.77f, 3.0f, {0.96f,0.96f,0.98f}, {0.12f,0.18f,0.42f}, {0.35f,0.70f,0.40f}, false }, {0.10f,0.55f,0.55f}, -1.36f, K_HOME, 0 }
    };

    bool morningTripDone = false, afternoonTripDone = false;
    int quickChange = 0;                 // After a time key the light changes faster
    bool afternoonTrip = false;          // false = to school, true = back home

    bool isTime(float from, float to) {
        return cityHour >= from && cityHour < to;
    }

    // The bus does not leave before everybody is in (morning) or out (afternoon)
    bool schoolDoorBusy() {
        for (int i = 0; i < BUS_KID_COUNT; i++) {
            int s = busKids[i].state;
            if (afternoonTrip && s == K_ALIGHT) return true;
            if (!afternoonTrip && (s == K_TO_STOP || s == K_WAIT || s == K_BOARD)) return true;
        }
        return false;
    }

    // The keys 5, 6, 7, 8 change the time, so the children must be in the right place
    void setHour(float hour) {
        cityHour = hour;
        quickChange = 80;
        bool atSchool = hour >= 9.0f && hour < 17.0f;
        for (int i = 0; i < BUS_KID_COUNT + WALK_KID_COUNT; i++) {
            Kid& k = i < BUS_KID_COUNT ? busKids[i] : walkKids[i - BUS_KID_COUNT];
            k.state = atSchool ? K_AT_SCHOOL : K_HOME;
        }
        vehicles[SCHOOL_BUS_ID].active = false;
        morningTripDone = hour >= 9.0f;
        afternoonTripDone = hour >= 17.0f;
    }

    void updateSchoolBusStart() {
        Vehicle& bus = vehicles[SCHOOL_BUS_ID];
        float half = HALF_LENGTH[bus.type];
        bool morning = isTime(7.2f, 13.0f) && !morningTripDone;
        bool afternoon = isTime(14.0f, 17.0f) && !afternoonTripDone;
        if (bus.active || (!morning && !afternoon)) return;
        if (!laneIsFree(3, 1.09f + half, half, SCHOOL_BUS_ID)) return;

        afternoonTrip = afternoon;
        if (morning) morningTripDone = true;
        else afternoonTripDone = true;
        bus.active = true;
        bus.x = 1.09f + half;
        bus.y = LANE_Y[3];
        bus.speed = bus.maxSpeed;
        bus.stopTimer = 0;
        bus.served = false;
    }

    void updateBusKids() {
        const Vehicle& bus = vehicles[SCHOOL_BUS_ID];
        bool doorFree = true;                                    // One child at a time
        for (int i = 0; i < BUS_KID_COUNT; i++) {
            if (busKids[i].state == K_BOARD) doorFree = false;
        }

        for (int i = 0; i < BUS_KID_COUNT; i++) {
            Kid& k = busKids[i];
            switch (k.state) {
            case K_HOME:                                         // Leave home one after another
                if (isTime(6.3f + i * 0.08f, 7.4f)) {
                    k.p.x = i == 2 ? -1.15f : 1.15f;             // Number 2 lives on the left side
                    k.p.y = KID_Y;
                    k.state = K_TO_STOP;
                }
                break;
            case K_TO_STOP:
                if (walkTo(k.p, k.spot)) k.state = K_WAIT;
                break;
            case K_WAIT:
                if (isTime(14.0f, 24.0f)) k.state = K_GO_HOME;   // The bus did not come today
                if (!afternoonTrip && bus.active && bus.stopTimer > 0 && bus.stopTimer < 180 && doorFree) {
                    k.state = K_BOARD;
                    doorFree = false;
                }
                break;
            case K_BOARD:                                        // To the door, then up into the bus
                if (walkTo(k.p, SCHOOL_DOOR)) {
                    k.p.y += 0.0022f;
                    k.p.phase += 0.14f;
                    if (k.p.y >= BUS_FLOOR_Y) k.state = K_AT_SCHOOL;
                }
                break;
            case K_AT_SCHOOL:
                if (afternoonTrip && bus.active && bus.stopTimer == 199) {
                    k.state = K_ALIGHT;
                    k.timer = 25 + 45 * i;
                    k.p.x = SCHOOL_DOOR;
                    k.p.y = BUS_FLOOR_Y;
                }
                break;
            case K_ALIGHT:
                if (--k.timer > 0) break;
                k.p.y -= 0.0022f;
                k.p.phase += 0.14f;
                if (k.p.y <= KID_Y) {
                    k.p.y = KID_Y;
                    k.state = K_GO_HOME;
                }
                break;
            case K_GO_HOME:
                if (cityHour > 16.5f) walkTo(k.p, i == 2 ? -1.15f : 1.15f);  // It is late: hurry (two steps)
                if (walkTo(k.p, i == 2 ? -1.15f : 1.15f)) k.state = K_HOME;
                break;
            }
            if (k.p.phase > 2 * PI) k.p.phase -= 2 * PI;
        }
    }

    void updateWalkKids() {
        for (int i = 0; i < WALK_KID_COUNT; i++) {
            Kid& k = walkKids[i];
            if (k.state == K_HOME && isTime(6.6f, 8.0f)) {       // Morning: walk to the right
                k.p.x = k.spot;
                k.state = K_TO_STOP;
            } else if (k.state == K_TO_STOP) {
                if (walkTo(k.p, 1.15f)) k.state = K_AT_SCHOOL;
            } else if (k.state == K_AT_SCHOOL && isTime(15.0f, 16.5f)) {
                k.p.x = -k.spot;                                 // Afternoon: come back
                k.state = K_GO_HOME;
            } else if (k.state == K_GO_HOME) {
                if (walkTo(k.p, -1.15f)) k.state = K_HOME;
            }
        }
    }

    // Child with a school bag
    void drawKid(const Kid& k, int view, bool walking) {
        const Person& p = k.p;
        const float* b = k.bag;
        if (view == SIDE_VIEW) drawPerson(p);
        else drawPersonFront(p, view == BACK_VIEW, walking);

        glPushMatrix();
        glTranslatef(p.x, p.y, 0.0f);
        float direction = view == SIDE_VIEW && p.speed < 0 ? -1.0f : 1.0f;
        glScalef(p.scale * X_FIX * direction, p.scale, 1.0f);
        if (view == SIDE_VIEW) {                                 // Bag on the back
            float hipY = 2.0f * LEG * cos(LEG_SWING * sin(p.phase)) + 0.005f;
            glColor3f(b[0], b[1], b[2]);
            drawRect(-0.0260f, hipY + 0.004f, -0.0090f, hipY + 0.042f);
            glColor3f(b[0] * 0.65f, b[1] * 0.65f, b[2] * 0.65f);
            drawRect(-0.0290f, hipY + 0.007f, -0.0240f, hipY + 0.022f);
            drawRect(-0.0090f, hipY + 0.036f, 0.0040f, hipY + 0.040f);
        } else if (view == BACK_VIEW) {
            glColor3f(b[0], b[1], b[2]);
            drawRect(-0.0135f, 0.064f, 0.0135f, 0.104f);
            glColor3f(b[0] * 0.65f, b[1] * 0.65f, b[2] * 0.65f);
            drawRect(-0.0095f, 0.067f, 0.0095f, 0.082f);
        } else {                                                 // Only the two belts are visible
            glColor3f(b[0], b[1], b[2]);
            drawRect(-0.0100f, 0.068f, -0.0065f, 0.103f);
            drawRect(0.0065f, 0.068f, 0.0100f, 0.103f);
        }
        glPopMatrix();
    }

    void drawBusKids() {
        for (int i = 0; i < BUS_KID_COUNT; i++) {
            const Kid& k = busKids[i];
            if (k.state == K_TO_STOP || k.state == K_GO_HOME) drawKid(k, SIDE_VIEW, true);
            if (k.state == K_WAIT) drawKid(k, FRONT_VIEW, false);
            if (k.state == K_BOARD) drawKid(k, k.p.x == SCHOOL_DOOR ? BACK_VIEW : SIDE_VIEW, true);
            if (k.state == K_ALIGHT && k.timer <= 0) drawKid(k, FRONT_VIEW, true);
        }
    }

    void drawWalkKids() {
        for (int i = 0; i < WALK_KID_COUNT; i++) {
            if (walkKids[i].state == K_TO_STOP || walkKids[i].state == K_GO_HOME) drawKid(walkKids[i], SIDE_VIEW, true);
        }
    }

    // =====================================================================
    //  TEA SHOP: people stand, drink a 10 taka tea and go
    // =====================================================================
    enum { T_COMING, T_ORDER, T_TO_SPOT, T_DRINK, T_LEAVING };

    struct TeaPerson {
        Person p;
        float spot;
        int state;
        int timer;
    };

    const float TEA_COUNTER = -0.770f;
    const float TEA_Y = -0.972f;
    const int TEA_COUNT = 4;

    TeaPerson teaPeople[TEA_COUNT] = {
        { { -0.725f, TEA_Y, 0.0021f, 1.08f, 0.0f, {0.55f,0.70f,0.85f}, {0.25f,0.22f,0.20f}, {0.30f,0.45f,0.70f}, false }, -0.725f, T_DRINK,  300 },
        { { -0.680f, TEA_Y, 0.0020f, 1.10f, 1.0f, {0.85f,0.55f,0.30f}, {0.20f,0.22f,0.30f}, {0.80f,0.50f,0.25f}, false }, -0.680f, T_DRINK,  520 },
        { {  0.400f, TEA_Y, 0.0022f, 1.06f, 2.0f, {0.45f,0.60f,0.40f}, {0.18f,0.18f,0.22f}, {0.40f,0.60f,0.35f}, false }, -0.635f, T_COMING, 0   },
        { {  1.100f, TEA_Y, 0.0023f, 1.09f, 3.0f, {0.80f,0.80f,0.75f}, {0.30f,0.25f,0.20f}, {0.45f,0.45f,0.50f}, false }, -0.590f, T_COMING, 0   }
    };

    void updateTeaPeople() {
        for (int i = 0; i < TEA_COUNT; i++) {
            TeaPerson& t = teaPeople[i];
            switch (t.state) {
            case T_COMING:
                if (walkTo(t.p, TEA_COUNTER)) { t.state = T_ORDER; t.timer = 110; }
                break;
            case T_ORDER:
                if (--t.timer <= 0) t.state = T_TO_SPOT;
                break;
            case T_TO_SPOT:
                if (walkTo(t.p, t.spot)) { t.state = T_DRINK; t.timer = 550 + rand() % 400; }
                break;
            case T_DRINK:
                if (--t.timer <= 0) t.state = T_LEAVING;
                break;
            case T_LEAVING:
                if (walkTo(t.p, 1.15f)) t.state = T_COMING;
                break;
            }
        }
    }

    // Traffic jam behind the zebra crossing: wait before it, never stand on it
    bool zebraExitBlocked(int id) {
        const Vehicle& v = vehicles[id];
        float dir = directionOf(v);
        float exitX = dir > 0 ? 0.81f : 0.59f;
        for (int i = 0; i < VEHICLE_COUNT; i++) {
            const Vehicle& o = vehicles[i];
            if (i == id || !o.active || isSpecial(i) || o.lane != v.lane || o.speed > 0.001f) continue;
            if ((o.x - v.x) * dir <= 0.0f) continue;
            float space = (o.x - exitX) * dir - HALF_LENGTH[o.type];
            if (space < 2.0f * HALF_LENGTH[v.type] + 0.08f && (o.x - exitX) * dir < 0.5f) return true;
        }
        return false;
    }

    // Is there enough space beside the vehicle to change the lane?
    bool sideIsFree(int lane, const Vehicle& v, int id, float front, float back) {
        float dir = directionOf(v);
        for (int i = 0; i < VEHICLE_COUNT; i++) {
            const Vehicle& o = vehicles[i];
            if (i == id || !o.active || isSpecial(i) || o.lane != lane) continue;
            float ahead = (o.x - v.x) * dir;
            float space = fabs(ahead) - HALF_LENGTH[v.type] - HALF_LENGTH[o.type];
            if (space < (ahead >= 0.0f ? front : back)) return false;
        }
        return true;
    }

    // Rickshaw, or school bus standing at its stop
    bool isObstacle(int id) {
        return vehicles[id].type == RICKSHAW || (id == SCHOOL_BUS_ID && vehicles[id].stopTimer > 0);
    }

    // Lane 3: go to lane 2, pass the slow vehicle, come back to lane 3
    void overtake(int id) {
        Vehicle& v = vehicles[id];
        if (id == SCHOOL_BUS_ID) return;
        bool nearZebra = v.x > 0.45f && v.x < 1.12f;             // Not allowed near the zebra crossing

        if (v.lane == 3 && !nearZebra) {
            for (int i = 0; i < VEHICLE_COUNT; i++) {
                const Vehicle& o = vehicles[i];
                if (!o.active || o.lane != 3 || i == id || !isObstacle(i)) continue;
                if (v.type == RICKSHAW && i != SCHOOL_BUS_ID) continue;
                float gap = v.x - o.x - HALF_LENGTH[v.type] - HALF_LENGTH[o.type];
                if (gap > 0.0f && gap < 0.16f && sideIsFree(2, v, id, 0.05f, 0.06f)) {
                    v.lane = 2;
                    v.overtaking = true;
                    return;
                }
            }
        } else if (v.lane == 2 && v.overtaking && v.speed > 0.001f) {
            if (sideIsFree(3, v, id, 0.20f, 0.05f)) {
                v.lane = 3;
                v.overtaking = false;
            }
        }
    }

    void updateVehicle(int id) {
        overtake(id);
        Vehicle& v = vehicles[id];
        float dir = directionOf(v);
        float half = HALF_LENGTH[v.type];
        float limit = v.maxSpeed;
        bool special = isSpecial(id);

        // 1. Keep distance from the vehicle in front
        if (!special) {
            for (int i = 0; i < VEHICLE_COUNT; i++) {
                const Vehicle& o = vehicles[i];
                if (i == id || !o.active || isSpecial(i) || o.lane != v.lane) continue;
                float ahead = (o.x - v.x) * dir;
                if (ahead <= 0.0f) continue;
                float space = isObstacle(i) ? 0.075f : 0.025f;   // Room to turn out
                limit = minimum(limit, approachSpeed(ahead - half - HALF_LENGTH[o.type] - space));
            }
        }

        if (id == POLICE_ID && vehicles[FAST_CAR_ID].active) {   // Police stays behind the fast car
            const Vehicle& f = vehicles[FAST_CAR_ID];
            limit = minimum(limit, approachSpeed(f.x - v.x - half - HALF_LENGTH[f.type] - 0.05f));
        }
        if (id == FAST_CAR_ID && chasePhase == 1) limit = minimum(limit, approachSpeed(PULL_OVER_X - v.x));
        if (id != AMBULANCE_ID && special) {
            if (chasePhase >= 2 && chasePhase <= 5) limit = 0.0f; // Standing during the police work
            if (chasePhase == 6) limit = minimum(limit, 0.0050f); // Now it drives slowly
        }

        // 2. Traffic light and people on the zebra crossing
        float stopLine = dir > 0 ? 0.585f : 0.815f;
        float left = (stopLine - (v.x + dir * half)) * dir;      // Distance to the stop line
        bool mustStop = someoneCrossing();
        if (id != AMBULANCE_ID) {
            if (trafficState == 2 || (trafficState == 1 && left > 0.02f)) mustStop = true;
        }
        if (left > -0.005f && !special && zebraExitBlocked(id)) mustStop = true;
        if (mustStop && left > -0.005f) limit = minimum(limit, approachSpeed(left));

        // 3. Bus stop
        if (id == RED_BUS_ID) {
            if (v.stopTimer > 0) {
                if (v.stopTimer != 30 || !busDoorBusy()) v.stopTimer--;
                limit = 0.0f;
            } else if (!v.served && v.x <= BUS_STOP + 0.001f) {
                float distance = BUS_STOP - v.x;
                limit = minimum(limit, distance * 0.05f + 0.0002f);
                if (distance < 0.002f) {
                    v.served = true;
                    v.stopTimer = 200;
                }
            }
        }

        if (id == SCHOOL_BUS_ID) {
            if (v.stopTimer > 0) {
                if (v.stopTimer != 30 || !schoolDoorBusy()) v.stopTimer--;
                limit = 0.0f;
            } else if (!v.served && v.x >= SCHOOL_STOP - 0.001f) {
                float distance = v.x - SCHOOL_STOP;
                limit = minimum(limit, distance * 0.05f + 0.0002f);
                if (distance < 0.002f) {
                    v.x = SCHOOL_STOP;
                    v.served = true;
                    v.stopTimer = 200;
                }
            }
        }

        // 4. Make way for the ambulance
        float targetY = special ? MIDDLE_Y : LANE_Y[v.lane];
        if (!special && mustMakeWay(v)) {
            targetY += v.lane == 0 ? 0.022f : -0.022f;
            limit = minimum(limit, v.maxSpeed * 0.35f);
        }
        float turn = (targetY - v.y) * 0.08f;                    // Change the lane smoothly
        if (turn > 0.0028f) turn = 0.0028f;
        if (turn < -0.0028f) turn = -0.0028f;
        v.y += turn;

        // Move
        v.braking = limit < v.speed - 0.00001f || v.speed < 0.0002f;
        if (v.speed < limit) v.speed = minimum(limit, v.speed + 0.00008f);
        else v.speed = limit;
        v.x += v.speed * dir;
        v.wheel += v.speed * 2400.0f;
        if (v.wheel > 360.0f) v.wheel -= 360.0f;

        // Out of the screen: start again from the other side
        if (v.x * dir > 1.10f + half) {
            if (special) {
                v.active = false;
                if (id == AMBULANCE_ID) stopSound(sirenSound);
                return;
            }
            if (id == SCHOOL_BUS_ID) {
                v.active = false;
                return;
            }
            float entry = -dir * (1.10f + half);
            if (laneIsFree(v.lane, entry, half, id)) {
                v.x = entry;
                v.served = false;
            } else {
                v.x = dir * (1.101f + half);                     // Wait outside
            }
        }
    }

    void updateVehicles() {
        for (int i = 0; i < VEHICLE_COUNT; i++) {
            if (vehicles[i].active) updateVehicle(i);
        }
    }

    // Circle that looks round in the 1000x750 window
    void drawRoundLight(float x, float y, float radius) {
        glPushMatrix();
        glTranslatef(x, y, 0.0f);
        glScalef(X_FIX, 1.0f, 1.0f);
        drawFilledCircle(0.0f, 0.0f, radius);
        glPopMatrix();
    }

    // Stroke text with its middle at centerX
    void drawCenteredText(const char* text, float centerX, float y, float size) {
        float width = 0.0f;
        for (int i = 0; text[i] != '\0'; i++) width += glutStrokeWidth(GLUT_STROKE_ROMAN, text[i]);
        glPushMatrix();
        glTranslatef(centerX - width * size * X_FIX / 2, y, 0.0f);
        glScalef(size * X_FIX, size, 1.0f);
        for (int i = 0; text[i] != '\0'; i++) glutStrokeCharacter(GLUT_STROKE_ROMAN, text[i]);
        glPopMatrix();
    }

    // Behind the train: platform wall
    void drawStationBack() {
        if (!isNight) glColor3f(0.86f, 0.89f, 0.92f);
        else glColor3f(0.95f, 0.88f, 0.68f);         // Lit platform
        drawRect(0.50f, 0.55f, 0.90f, 0.80f);

        glColor3f(0.10f, 0.45f, 0.42f);              // Line colour on the wall
        drawRect(0.50f, 0.715f, 0.90f, 0.735f);
    }

    // In front of the train: columns, roof, sign board and entrance hall
    void drawStationFront() {
        // Columns
        glColor3f(0.55f, 0.60f, 0.64f);
        drawRect(0.495f, 0.55f, 0.515f, 0.80f);
        drawRect(0.695f, 0.55f, 0.710f, 0.80f);
        glColor3f(0.62f, 0.67f, 0.71f);
        drawRect(0.855f, 0.55f, 0.905f, 0.80f);

        // Curved roof
        glColor3f(0.10f, 0.45f, 0.42f);
        glBegin(GL_TRIANGLE_FAN);
        glVertex2f(0.70f, 0.79f);
        for (int k = 0; k <= 24; k++) {
            float a = PI * k / 24;
            glVertex2f(0.70f + 0.24f * cos(a), 0.79f + 0.09f * sin(a));
        }
        glEnd();
        glColor3f(0.90f, 0.93f, 0.95f);
        drawRect(0.46f, 0.78f, 0.94f, 0.797f);

        // Platform edge and big sign board
        glColor3f(0.75f, 0.78f, 0.80f);
        drawRect(0.48f, 0.545f, 0.92f, 0.565f);
        glColor3f(0.05f, 0.25f, 0.45f);
        drawRect(0.48f, 0.445f, 0.92f, 0.545f);
        glColor3f(1.0f, 1.0f, 1.0f);
        glLineWidth(2.5f);
        drawCenteredText("METRO STATION", 0.70f, 0.475f, 0.00046f);

        // Entrance hall
        glColor3f(0.82f, 0.85f, 0.88f);
        drawRect(0.50f, -0.10f, 0.90f, 0.445f);
        glColor3f(0.62f, 0.67f, 0.71f);
        drawRect(0.50f, -0.10f, 0.515f, 0.445f);
        drawRect(0.885f, -0.10f, 0.90f, 0.445f);

        // Glass wall
        if (!isNight) glColor3f(0.45f, 0.65f, 0.78f);
        else glColor3f(1.0f, 0.85f, 0.50f);
        for (int col = 0; col < 5; col++) {
            for (int row = 0; row < 3; row++) {
                float x = 0.528f + col * 0.070f;
                float y = 0.165f + row * 0.088f;
                drawRect(x, y, x + 0.064f, y + 0.080f);
            }
        }

        // Roof over the entrance
        glColor3f(0.10f, 0.45f, 0.42f);
        drawRect(0.55f, 0.095f, 0.85f, 0.125f);
        glColor3f(1.0f, 1.0f, 1.0f);
        glLineWidth(1.5f);
        drawCenteredText("ENTRANCE", 0.70f, 0.101f, 0.00018f);

        // Dark opening, stairs and glass doors
        if (!isNight) glColor3f(0.20f, 0.27f, 0.33f);
        else glColor3f(0.85f, 0.70f, 0.42f);
        drawRect(0.57f, -0.10f, 0.83f, 0.095f);
        for (int i = 0; i < 6; i++) {                // Stairs going up
            float k = 0.50f + i * 0.06f;
            glColor3f(k, k, k);
            drawRect(0.640f + i * 0.004f, -0.10f + i * 0.022f, 0.760f - i * 0.004f, -0.078f + i * 0.022f);
        }
        glColor3f(0.60f, 0.80f, 0.90f);
        drawRect(0.575f, -0.10f, 0.630f, 0.085f);
        drawRect(0.770f, -0.10f, 0.825f, 0.085f);
        glColor3f(0.35f, 0.40f, 0.45f);
        drawRect(0.601f, -0.10f, 0.604f, 0.085f);
        drawRect(0.796f, -0.10f, 0.799f, 0.085f);
        glLineWidth(1.0f);
    }

    // =====================================================================
    //  DOORS AND WINDOWS
    // =====================================================================
    // Only draw inside this rectangle until glDisable(GL_SCISSOR_TEST)
    void clipTo(float x1, float y1, float x2, float y2) {
        int v[4];
        glGetIntegerv(GL_VIEWPORT, v);
        glEnable(GL_SCISSOR_TEST);
        float left = ((x1 - camX) * camZoom + 1) / 2 * v[2];
        float right = ((x2 - camX) * camZoom + 1) / 2 * v[2];
        float bottom = ((y1 - camY) * camZoom + 1) / 2 * v[3];
        float top = ((y2 - camY) * camZoom + 1) / 2 * v[3];
        glScissor(v[0] + (int)floor(left), v[1] + (int)floor(bottom),
                  (int)(right - left) + 1, (int)(top - bottom) + 1);
    }

    void drawTransparentRect(float x1, float y1, float x2, float y2, float r, float g, float b, float alpha) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(r, g, b, alpha);
        drawRect(x1, y1, x2, y2);
        glDisable(GL_BLEND);
    }

    // Windows of a building: 3 columns, 6 rows, with frame, cross bar and sill
    void drawBuildingWindows(float startX, float stepX, float w, float stepY, float h,
                             float nightR, float nightG, float nightB) {
        for (int col = 0; col < 3; col++) {
            for (int row = 0; row < 6; row++) {
                float x = startX + col * stepX;
                float y = 0.10f + row * stepY;
                bool lightOn = (col * 5 + row * 3 + (int)(startX * 100 + 100)) % 4 != 0; // Some rooms are dark

                glColor3f(0.93f, 0.94f, 0.95f);                       // Frame
                drawRect(x - 0.003f, y - 0.004f, x + w + 0.003f, y + h + 0.004f);
                float n = nightAmount;
                bool lit = lightOn && n > 0.30f + 0.06f * ((col * 7 + row * 5) % 8);  // Lights go on one by one
                if (lit) glColor3f(nightR, nightG, nightB);
                else glColor3f(0.30f - 0.20f * n, 0.42f - 0.30f * n, 0.52f - 0.34f * n);
                drawRect(x, y, x + w, y + h);
                if (!lit) {                                           // Sky reflection
                    glColor3f(0.48f - 0.36f * n, 0.62f - 0.47f * n, 0.72f - 0.50f * n);
                    drawRect(x, y + h * 0.55f, x + w, y + h);
                }
                glColor3f(0.93f, 0.94f, 0.95f);                       // Cross bar
                drawRect(x + w / 2 - 0.001f, y, x + w / 2 + 0.001f, y + h);
                drawRect(x, y + h * 0.55f - 0.0013f, x + w, y + h * 0.55f + 0.0013f);
                glColor3f(0.55f, 0.55f, 0.57f);                       // Sill
                drawRect(x - 0.005f, y - 0.009f, x + w + 0.005f, y - 0.004f);
            }
        }
    }

    // Frame, bars and reflection of a shop window (the glass itself is transparent)
    void drawShopGlass(float x1, float y1, float x2, float y2, int parts) {
        drawTransparentRect(x1, y1, x2, y2, 0.75f, 0.90f, 1.0f, 0.10f);
        glEnable(GL_BLEND);
        glColor4f(1.0f, 1.0f, 1.0f, 0.13f);
        glBegin(GL_QUADS);
        glVertex2f(x1 + (x2 - x1) * 0.10f, y1);
        glVertex2f(x1 + (x2 - x1) * 0.20f, y1);
        glVertex2f(x1 + (x2 - x1) * 0.34f, y2);
        glVertex2f(x1 + (x2 - x1) * 0.24f, y2);
        glEnd();
        glDisable(GL_BLEND);

        glColor3f(0.20f, 0.17f, 0.15f);
        drawRect(x1 - 0.004f, y1 - 0.005f, x2 + 0.004f, y1);
        drawRect(x1 - 0.004f, y2, x2 + 0.004f, y2 + 0.005f);
        for (int i = 0; i <= parts; i++) {
            float x = x1 + (x2 - x1) * i / parts;
            drawRect(x - 0.002f, y1, x + 0.002f, y2);
        }
    }

    // Double glass door that slides open (open: 0 to 1)
    void drawGlassDoor(float x1, float y1, float x2, float y2, float open) {
        float half = (x2 - x1) / 2;
        float slide = half * 0.85f * open;
        for (int side = 0; side < 2; side++) {
            float a = side == 0 ? x1 : x1 + half + slide;
            float b = side == 0 ? x1 + half - slide : x2;
            drawTransparentRect(a, y1, b, y2, 0.65f, 0.85f, 0.95f, 0.45f);
            glColor3f(0.20f, 0.17f, 0.15f);
            drawRect(a, y1, a + 0.0025f, y2);
            drawRect(b - 0.0025f, y1, b, y2);
            drawRect(a, y1, b, y1 + 0.006f);
            glColor3f(0.90f, 0.85f, 0.60f);                           // Handle
            float handle = side == 0 ? b - 0.007f : a + 0.005f;
            drawRect(handle, y1 + 0.050f, handle + 0.002f, y1 + 0.080f);
        }
        glColor3f(0.20f, 0.17f, 0.15f);
        drawRect(x1 - 0.004f, y1, x1, y2 + 0.005f);
        drawRect(x2, y1, x2 + 0.004f, y2 + 0.005f);
        drawRect(x1 - 0.004f, y2, x2 + 0.004f, y2 + 0.005f);
    }

    // =====================================================================
    //  COFFEE SHOP: people come in, order, sit, drink and go out
    // =====================================================================
    enum { C_COMING, C_ENTER, C_TO_COUNTER, C_ORDER, C_TO_SEAT, C_SIT, C_TO_DOOR, C_EXIT, C_LEAVING };

    struct Customer {
        Person p;
        float size;        // Normal size
        float queue;       // Place at the counter
        float seat;        // Place at the table
        int state;
        int timer;
    };

    const float SHOP_DOOR = 0.100f;
    const float SHOP_FLOOR = -0.092f;
    const int CUSTOMER_COUNT = 4;

    Customer customers[CUSTOMER_COUNT] = {
        { {-0.045f, SHOP_FLOOR, 0.0015f, 0.80f, 0.0f, {0.80f,0.35f,0.30f}, {0.20f,0.22f,0.32f}, {0.80f,0.30f,0.30f}, true  }, 0.95f, -0.092f, -0.045f, C_SIT,    500 },
        { {-0.092f, SHOP_FLOOR, 0.0016f, 0.80f, 1.0f, {0.30f,0.45f,0.70f}, {0.25f,0.20f,0.18f}, {0.25f,0.40f,0.70f}, false }, 0.98f, -0.092f, -0.018f, C_ORDER,  120 },
        { {-0.350f, STREET_Y,   0.0019f, 0.97f, 2.0f, {0.35f,0.65f,0.60f}, {0.18f,0.18f,0.22f}, {0.30f,0.65f,0.55f}, false }, 0.97f, -0.075f,  0.010f, C_COMING, 0   },
        { { 0.500f, STREET_Y,  -0.0018f, 0.95f, 3.0f, {0.90f,0.60f,0.70f}, {0.30f,0.28f,0.45f}, {0.90f,0.50f,0.65f}, true  }, 0.95f, -0.060f,  0.034f, C_COMING, 0   }
    };

    Person barista = { -0.158f, SHOP_FLOOR, 0.001f, 0.82f, 0.0f, {0.10f,0.42f,0.30f}, {0.15f,0.15f,0.15f}, {0.0f,0.0f,0.0f}, false };
    float shopDoor = 0.0f;     // 0 = closed, 1 = open

    // Works for every shop: list = its people, doorX = place of the door, door = how open it is
    void updateShop(Customer* list, int count, float doorX, float& door) {
        bool open = false;
        for (int i = 0; i < count; i++) {
            Customer& c = list[i];
            float nearDoor = fabs(c.p.x - doorX);
            float k = (c.p.y - STREET_Y) / (SHOP_FLOOR - STREET_Y);   // 0 = street, 1 = inside

            switch (c.state) {
            case C_COMING:
                if (nearDoor < 0.05f) open = true;
                if (walkTo(c.p, doorX)) { c.state = C_ENTER; playSound(bellSound); }
                break;
            case C_ENTER:
                open = true;
                c.p.y += 0.0010f;
                c.p.phase += 0.13f;
                c.p.scale = c.size + (0.80f - c.size) * k;
                if (c.p.y >= SHOP_FLOOR) { c.p.y = SHOP_FLOOR; c.state = C_TO_COUNTER; }
                break;
            case C_TO_COUNTER:
                if (nearDoor < 0.03f) open = true;
                if (walkTo(c.p, c.queue)) { c.state = C_ORDER; c.timer = 180; }
                break;
            case C_ORDER:
                if (--c.timer <= 0) c.state = C_TO_SEAT;
                break;
            case C_TO_SEAT:
                if (walkTo(c.p, c.seat)) { c.state = C_SIT; c.timer = 500 + rand() % 400; }
                break;
            case C_SIT:
                if (--c.timer <= 0) c.state = C_TO_DOOR;
                break;
            case C_TO_DOOR:
                if (nearDoor < 0.04f) open = true;
                if (walkTo(c.p, doorX)) c.state = C_EXIT;
                break;
            case C_EXIT:
                open = true;
                c.p.y -= 0.0010f;
                c.p.phase += 0.13f;
                c.p.scale = c.size + (0.80f - c.size) * k;
                if (c.p.y <= STREET_Y) {
                    c.p.y = STREET_Y;
                    c.p.scale = c.size;
                    c.state = C_LEAVING;
                    c.timer = rand() % 2;
                }
                break;
            case C_LEAVING:
                if (walkTo(c.p, c.timer ? 1.15f : -1.15f)) c.state = C_COMING;
                break;
            }
            if (c.p.phase > 2 * PI) c.p.phase -= 2 * PI;
        }
        door += open ? 0.06f : -0.04f;
        if (door > 1.0f) door = 1.0f;
        if (door < 0.0f) door = 0.0f;
    }

    // Three thin lines moving up from a cup
    void drawSteam(float x, float y, float height) {
        float t = simClock() / 1000.0f;
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glLineWidth(1.0f);
        for (int line = -1; line <= 1; line++) {
            glBegin(GL_LINE_STRIP);
            for (int i = 0; i <= 8; i++) {
                float k = i / 8.0f;
                glColor4f(1.0f, 1.0f, 1.0f, 0.75f * (1.0f - k));
                glVertex2f(x + line * 0.003f + 0.002f * sin(k * 7.0f - t * 4.0f + line), y + k * height);
            }
            glEnd();
        }
        glDisable(GL_BLEND);
    }

    void drawCup(float x, float y) {
        glColor3f(1.0f, 1.0f, 1.0f);
        drawRect(x - 0.0035f, y, x + 0.0035f, y + 0.010f);
        glColor3f(0.10f, 0.42f, 0.30f);
        drawRect(x - 0.0035f, y + 0.003f, x + 0.0035f, y + 0.006f);
    }

    void drawCoffeeInside() {
        float t = simClock() / 1000.0f;
        clipTo(-0.185f, -0.10f, 0.135f, 0.040f);

        // Warm wall and floor
        glBegin(GL_QUADS);
        glColor3f(0.72f, 0.50f, 0.32f);
        glVertex2f(-0.185f, -0.10f);
        glVertex2f( 0.135f, -0.10f);
        glColor3f(0.98f, 0.82f, 0.58f);
        glVertex2f( 0.135f,  0.04f);
        glVertex2f(-0.185f,  0.04f);
        glEnd();

        // Menu board
        glColor3f(0.13f, 0.12f, 0.11f);
        drawRect(-0.110f, 0.006f, -0.045f, 0.036f);
        glColor3f(0.95f, 0.92f, 0.85f);
        for (int i = 0; i < 3; i++) {
            drawRect(-0.106f, 0.028f - i * 0.008f, -0.082f, 0.030f - i * 0.008f);
            drawRect(-0.060f, 0.028f - i * 0.008f, -0.049f, 0.030f - i * 0.008f);
        }

        // Shelf with bottles
        glColor3f(0.40f, 0.25f, 0.14f);
        drawRect(-0.183f, 0.008f, -0.125f, 0.011f);
        for (int i = 0; i < 6; i++) {
            glColor3f(0.35f + 0.09f * i, 0.55f - 0.05f * i, 0.30f);
            drawRect(-0.179f + i * 0.009f, 0.011f, -0.174f + i * 0.009f, 0.026f);
        }

        // Barista moves behind the counter
        Person b = barista;
        b.x += 0.012f * sin(t * 0.9f);
        b.phase = fmod(t * 5.0f, 2 * PI);
        drawIndoorPerson(b, FRONT_VIEW, true);
        glColor3f(0.95f, 0.95f, 0.92f);                               // Apron
        drawRect(b.x - 0.006f, -0.045f, b.x + 0.006f, -0.020f);

        // Counter with coffee machine
        glColor3f(0.38f, 0.23f, 0.13f);
        drawRect(-0.185f, -0.10f, -0.108f, -0.036f);
        glColor3f(0.60f, 0.40f, 0.24f);
        drawRect(-0.185f, -0.038f, -0.105f, -0.032f);
        glColor3f(0.75f, 0.77f, 0.80f);
        drawRect(-0.130f, -0.032f, -0.113f, -0.010f);
        glColor3f(0.20f, 0.20f, 0.22f);
        drawRect(-0.128f, -0.026f, -0.115f, -0.018f);
        drawSteam(-0.121f, -0.010f, 0.022f);

        // Customers inside
        for (int i = 0; i < CUSTOMER_COUNT; i++) {
            const Customer& c = customers[i];
            if (c.state == C_TO_COUNTER || c.state == C_TO_SEAT || c.state == C_TO_DOOR) drawIndoorPerson(c.p, SIDE_VIEW, true);
            if (c.state == C_ORDER) {
                Person p = c.p;
                p.phase = PI * 0.5f;                                   // Standing, facing the counter
                p.speed = -0.001f;
                drawIndoorPerson(p, BACK_VIEW, false);
            }
            if (c.state == C_SIT) {
                Person p = c.p;
                p.y -= 0.022f;                                         // Lower, because sitting
                drawIndoorPerson(p, FRONT_VIEW, false);
            }
        }

        // Long table with cups
        glColor3f(0.45f, 0.28f, 0.16f);
        drawRect(-0.060f, -0.055f, 0.044f, -0.049f);
        drawRect(-0.050f, -0.10f, -0.046f, -0.055f);
        drawRect(0.032f, -0.10f, 0.036f, -0.055f);
        for (int i = 0; i < CUSTOMER_COUNT; i++) {
            const Customer& c = customers[i];
            if (c.state != C_SIT) continue;
            // Every few seconds the cup goes up to the mouth
            float drink = sin(t * 1.3f + i * 2.0f);
            float up = drink > 0.75f ? 0.026f : 0.0f;
            drawCup(c.seat + (up > 0.0f ? 0.003f : 0.009f), -0.049f + up);
            if (up == 0.0f) drawSteam(c.seat + 0.009f, -0.038f, 0.016f);
        }

        // Hanging lamps
        for (int i = 0; i < 3; i++) {
            float x = -0.030f + i * 0.030f;
            glColor3f(0.15f, 0.15f, 0.15f);
            drawRect(x - 0.0007f, 0.022f, x + 0.0007f, 0.040f);
            glColor3f(1.0f, 0.93f, 0.60f);
            drawRoundLight(x, 0.020f, 0.006f);
        }
        glDisable(GL_SCISSOR_TEST);
    }

    // Simple advertisement text in several lines
    void drawTextLine(const char* text, float x, float y, float size, float r, float g, float b) {
        glColor3f(r, g, b);
        glLineWidth(1.5f);
        drawCenteredText(text, x, y, size);
        glLineWidth(1.0f);
    }

    void drawCoffeeShop() {
        float t = simClock() / 1000.0f;

        // Wall
        glColor3f(0.36f, 0.27f, 0.21f);
        drawRect(-0.20f, -0.10f, 0.30f, 0.05f);
        drawCoffeeInside();

        // Wall parts in front of the inside
        glColor3f(0.36f, 0.27f, 0.21f);
        drawRect(0.045f, -0.10f, 0.065f, 0.045f);
        drawRect(-0.20f, -0.10f, 0.045f, -0.078f);
        drawShopGlass(-0.185f, -0.073f, 0.043f, 0.038f, 3);
        drawGlassDoor(0.067f, -0.10f, 0.133f, 0.038f, shopDoor);

        // Neon OPEN sign
        glColor3f(0.10f, 0.10f, 0.12f);
        drawRect(-0.036f, -0.071f, 0.036f, -0.050f + 0.004f);
        if (fmod(t, 2.0f) < 1.7f) drawTextLine("OPEN", 0.0f, -0.067f, 0.00017f, 1.0f, 0.35f, 0.30f);

        // Poster on the wall
        glColor3f(0.95f, 0.90f, 0.78f);
        drawRect(0.150f, -0.085f, 0.290f, 0.036f);
        glColor3f(0.10f, 0.42f, 0.30f);
        drawRect(0.150f, -0.005f, 0.290f, 0.036f);
        drawTextLine("HOT LATTE", 0.220f, 0.001f, 0.00018f, 1.0f, 1.0f, 1.0f);
        drawTextLine("30% OFF", 0.243f, -0.034f, 0.00018f, 0.80f, 0.15f, 0.12f);
        drawTextLine("TODAY", 0.243f, -0.062f, 0.00018f, 0.30f, 0.20f, 0.14f);
        glColor3f(1.0f, 1.0f, 1.0f);                                   // Big cup
        glBegin(GL_QUADS);
        glVertex2f(0.164f, -0.074f);
        glVertex2f(0.184f, -0.074f);
        glVertex2f(0.190f, -0.028f);
        glVertex2f(0.158f, -0.028f);
        glEnd();
        glColor3f(0.45f, 0.27f, 0.15f);
        drawRect(0.160f, -0.056f, 0.188f, -0.040f);

        // Green and white awning
        for (int i = 0; i < 20; i++) {
            if (i % 2 == 0) glColor3f(0.05f, 0.45f, 0.30f);
            else glColor3f(0.96f, 0.96f, 0.93f);
            float x = -0.205f + i * 0.0255f;
            glBegin(GL_QUADS);
            glVertex2f(x, 0.040f);
            glVertex2f(x + 0.0255f, 0.040f);
            glVertex2f(x + 0.0255f, 0.074f);
            glVertex2f(x, 0.074f);
            glEnd();
            drawRoundLight(x + 0.01275f, 0.040f, 0.016f * 0.8f);
        }
    }

    // Tall flag banner outside the shop, moving in the wind
    void drawFlagBanner(float x, float bottom) {
        float t = simClock() / 1000.0f;
        glColor3f(0.30f, 0.30f, 0.32f);
        drawRect(x - 0.002f, bottom, x + 0.002f, bottom + 0.200f);
        drawRect(x - 0.014f, bottom - 0.003f, x + 0.014f, bottom + 0.004f);

        glColor3f(0.75f, 0.18f, 0.12f);
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= 10; i++) {
            float y = bottom + 0.035f + i * 0.0165f;
            glVertex2f(x + 0.002f, y);
            glVertex2f(x + 0.040f + 0.004f * sin(t * 3.0f + i * 0.6f), y);
        }
        glEnd();
        const char* word = "COFFEE";
        for (int i = 0; i < 6; i++) {
            char letter[2] = { word[i], '\0' };
            float y = bottom + 0.177f - i * 0.0265f;
            drawTextLine(letter, x + 0.020f + 0.002f * sin(t * 3.0f + (10 - i * 1.6f) * 0.6f), y, 0.00018f, 1.0f, 0.95f, 0.80f);
        }
    }

    // Small board standing on the walkway
    void drawStandingBoard(float x, float bottom) {
        glColor3f(0.40f, 0.25f, 0.14f);
        drawRect(x - 0.030f, bottom - 0.008f, x - 0.026f, bottom + 0.074f);
        drawRect(x + 0.026f, bottom - 0.008f, x + 0.030f, bottom + 0.074f);
        drawRect(x - 0.030f, bottom + 0.004f, x + 0.030f, bottom + 0.074f);
        glColor3f(0.12f, 0.16f, 0.14f);
        drawRect(x - 0.026f, bottom + 0.009f, x + 0.026f, bottom + 0.069f);
        drawTextLine("CAKE", x, bottom + 0.045f, 0.00016f, 1.0f, 0.90f, 0.55f);
        drawTextLine("TEA", x, bottom + 0.018f, 0.00016f, 1.0f, 1.0f, 1.0f);
    }

    // People outside who are going to or coming from the shop
    void drawStreetCustomers() {
        for (int i = 0; i < CUSTOMER_COUNT; i++) {
            const Customer& c = customers[i];
            if (c.state == C_COMING || c.state == C_LEAVING) drawPerson(c.p);
            if (c.state == C_ENTER) drawIndoorPerson(c.p, BACK_VIEW, true);
            if (c.state == C_EXIT) drawIndoorPerson(c.p, FRONT_VIEW, true);
            if (c.state == C_LEAVING && !isRaining) {                 // Take-away cup
                float direction = c.p.speed > 0 ? 1.0f : -1.0f;
                drawCup(c.p.x + direction * 0.017f, c.p.y + 0.058f);
            }
        }
    }

    // =====================================================================
    //  BURGER SHOP: uses the same updateShop() as the coffee shop
    // =====================================================================
    const float BURGER_DOOR = -0.490f;
    const int GUEST_COUNT = 5;

    Customer guests[GUEST_COUNT] = {
        { {-0.660f, SHOP_FLOOR, 0.0016f, 0.80f, 0.0f, {0.25f,0.50f,0.75f}, {0.20f,0.20f,0.28f}, {0.25f,0.50f,0.80f}, false }, 0.98f, -0.708f, -0.660f, C_SIT,    380 },
        { {-0.630f, SHOP_FLOOR, 0.0015f, 0.80f, 1.0f, {0.95f,0.60f,0.30f}, {0.30f,0.25f,0.40f}, {0.95f,0.60f,0.30f}, true  }, 0.95f, -0.708f, -0.630f, C_SIT,    460 },
        { {-0.708f, SHOP_FLOOR, 0.0017f, 0.80f, 2.0f, {0.50f,0.75f,0.45f}, {0.25f,0.20f,0.18f}, {0.45f,0.75f,0.40f}, false }, 0.97f, -0.708f, -0.596f, C_ORDER,  150 },
        { {-0.950f, STREET_Y,   0.0019f, 0.96f, 3.0f, {0.75f,0.35f,0.65f}, {0.20f,0.22f,0.35f}, {0.75f,0.35f,0.65f}, true  }, 0.96f, -0.692f, -0.566f, C_COMING, 0   },
        { { 0.700f, STREET_Y,  -0.0020f, 0.98f, 4.0f, {0.85f,0.85f,0.40f}, {0.18f,0.20f,0.25f}, {0.85f,0.80f,0.30f}, false }, 0.98f, -0.692f, -0.660f, C_COMING, 0   }
    };
    float burgerDoor = 0.0f;

    void drawBurger(float x, float y) {
        glColor3f(0.90f, 0.62f, 0.25f);
        drawRect(x - 0.0055f, y, x + 0.0055f, y + 0.003f);
        glColor3f(0.40f, 0.20f, 0.10f);
        drawRect(x - 0.0058f, y + 0.003f, x + 0.0058f, y + 0.005f);
        glColor3f(0.35f, 0.75f, 0.25f);
        drawRect(x - 0.0060f, y + 0.005f, x + 0.0060f, y + 0.0065f);
        glColor3f(0.90f, 0.62f, 0.25f);
        drawRect(x - 0.0050f, y + 0.0065f, x + 0.0050f, y + 0.0110f);
    }

    void drawBurgerInside() {
        float t = simClock() / 1000.0f;
        clipTo(-0.787f, -0.10f, -0.453f, 0.030f);

        glBegin(GL_QUADS);                                             // Wall and floor
        glColor3f(0.75f, 0.62f, 0.45f);
        glVertex2f(-0.787f, -0.10f);
        glVertex2f(-0.453f, -0.10f);
        glColor3f(1.0f, 0.90f, 0.68f);
        glVertex2f(-0.453f, 0.03f);
        glVertex2f(-0.787f, 0.03f);
        glEnd();

        for (int i = 0; i < 3; i++) {                                  // Menu screens
            float x = -0.781f + i * 0.030f;
            glColor3f(0.12f, 0.10f, 0.10f);
            drawRect(x, 0.004f, x + 0.026f, 0.026f);
            drawBurger(x + 0.008f, 0.010f);
            glColor3f(1.0f, 0.85f, 0.30f);
            drawRect(x + 0.016f, 0.018f, x + 0.023f, 0.020f);
            drawRect(x + 0.016f, 0.012f, x + 0.023f, 0.014f);
        }

        Person worker = { -0.757f + 0.009f * (float)sin(t * 1.1f), SHOP_FLOOR, 0.001f, 0.82f, (float)fmod(t * 5.0f, 2 * PI),
                          {0.75f,0.15f,0.12f}, {0.15f,0.15f,0.15f}, {0.0f,0.0f,0.0f}, false };
        drawIndoorPerson(worker, FRONT_VIEW, true);
        glColor3f(0.75f, 0.15f, 0.12f);                                // Worker's cap
        drawRect(worker.x - 0.008f, 0.012f, worker.x + 0.008f, 0.019f);

        glColor3f(0.72f, 0.16f, 0.12f);                                // Counter
        drawRect(-0.787f, -0.10f, -0.722f, -0.036f);
        glColor3f(0.95f, 0.78f, 0.25f);
        drawRect(-0.787f, -0.040f, -0.719f, -0.034f);
        glColor3f(0.18f, 0.18f, 0.20f);                                // Cash machine
        drawRect(-0.736f, -0.034f, -0.724f, -0.018f);

        for (int i = 0; i < 4; i++) {                                  // Red chairs
            float seat = -0.660f + i * 0.0315f;
            glColor3f(0.80f, 0.20f, 0.15f);
            drawRect(seat - 0.011f, -0.085f, seat + 0.011f, -0.030f);
        }

        for (int i = 0; i < GUEST_COUNT; i++) {
            Person p = guests[i].p;
            int state = guests[i].state;
            if (state == C_TO_COUNTER || state == C_TO_SEAT || state == C_TO_DOOR) drawIndoorPerson(p, SIDE_VIEW, true);
            if (state == C_ORDER) drawIndoorPerson(p, BACK_VIEW, false);
            if (state == C_SIT) {
                p.y -= 0.022f;                                         // Lower, because sitting
                drawIndoorPerson(p, FRONT_VIEW, false);
            }
        }

        for (int i = 0; i < 2; i++) {                                  // Two tables
            float x = -0.6445f + i * 0.063f;
            glColor3f(0.93f, 0.90f, 0.85f);
            drawRect(x - 0.029f, -0.055f, x + 0.029f, -0.049f);
            glColor3f(0.45f, 0.45f, 0.48f);
            drawRect(x - 0.002f, -0.10f, x + 0.002f, -0.055f);
        }
        for (int i = 0; i < GUEST_COUNT; i++) {                        // Burger goes up to the mouth
            if (guests[i].state != C_SIT) continue;
            float bite = sin(t * 1.5f + i * 1.7f) > 0.65f ? 0.024f : 0.0f;
            drawBurger(guests[i].seat + 0.002f, -0.049f + bite);
            glColor3f(0.90f, 0.20f, 0.15f);                            // Drink
            drawRect(guests[i].seat + 0.010f, -0.049f, guests[i].seat + 0.015f, -0.036f);
            glColor3f(1.0f, 1.0f, 1.0f);
            drawRect(guests[i].seat + 0.012f, -0.036f, guests[i].seat + 0.013f, -0.030f);
        }

        glColor3f(1.0f, 0.95f, 0.70f);                                 // Lamps
        for (int i = 0; i < 4; i++) drawRoundLight(-0.660f + i * 0.0315f, 0.022f, 0.006f);
        glDisable(GL_SCISSOR_TEST);
    }

    void drawBurgerShop() {
        drawBurgerInside();
        glColor3f(0.6f, 0.6f, 0.6f);                                   // Wall in front of the inside
        drawRect(-0.545f, -0.10f, -0.525f, 0.036f);
        drawRect(-0.800f, -0.10f, -0.545f, -0.078f);
        drawShopGlass(-0.785f, -0.073f, -0.545f, 0.030f, 3);
        drawGlassDoor(-0.525f, -0.10f, -0.455f, 0.030f, burgerDoor);

        glColor3f(1.0f, 0.93f, 0.75f);                                 // Poster
        drawRect(-0.440f, -0.085f, -0.312f, 0.036f);
        glColor3f(0.80f, 0.16f, 0.12f);
        drawRect(-0.440f, 0.004f, -0.312f, 0.036f);
        drawTextLine("COMBO", -0.376f, 0.011f, 0.00018f, 1.0f, 0.90f, 0.35f);
        drawTextLine("199 TK", -0.376f, -0.074f, 0.00020f, 0.75f, 0.12f, 0.10f);
        glPushMatrix();                                                // Same burger, 3 times bigger
        glTranslatef(-0.376f, -0.041f, 0.0f);
        glScalef(3.4f, 3.4f, 1.0f);
        drawBurger(0.0f, 0.0f);
        glPopMatrix();
    }

    // People outside who are going to or coming from the burger shop
    void drawStreetGuests() {
        for (int i = 0; i < GUEST_COUNT; i++) {
            const Customer& c = guests[i];
            if (c.state == C_COMING || c.state == C_LEAVING) drawPerson(c.p);
            if (c.state == C_ENTER) drawIndoorPerson(c.p, BACK_VIEW, true);
            if (c.state == C_EXIT) drawIndoorPerson(c.p, FRONT_VIEW, true);
            if (c.state == C_LEAVING && !isRaining) {                  // Paper bag
                float x = c.p.x + (c.p.speed > 0 ? 0.010f : -0.010f);
                glColor3f(0.78f, 0.58f, 0.36f);
                drawRect(x - 0.007f, c.p.y + 0.030f, x + 0.007f, c.p.y + 0.050f);
                glColor3f(0.80f, 0.16f, 0.12f);
                drawRect(x - 0.007f, c.p.y + 0.037f, x + 0.007f, c.p.y + 0.042f);
            }
        }
    }

    // =====================================================================
    //  ADVERTISEMENTS
    // =====================================================================
    // Digital billboard on the roof, a new picture every 4 seconds
    void drawBillboard() {
        int time = simClock();
        int ad = (time / 4000) % 3;
        float x1 = -0.392f, x2 = -0.208f, y1 = 0.755f, y2 = 0.872f;
        float middle = (x1 + x2) / 2;

        glColor3f(0.30f, 0.30f, 0.32f);
        drawRect(-0.36f, 0.72f, -0.352f, y1);
        drawRect(-0.248f, 0.72f, -0.24f, y1);
        glColor3f(0.08f, 0.08f, 0.10f);
        drawRect(x1 - 0.006f, y1 - 0.008f, x2 + 0.006f, y2 + 0.008f);

        if (ad == 0) {                       // Juice
            glColor3f(1.0f, 0.62f, 0.10f);
            drawRect(x1, y1, x2, y2);
            glColor3f(1.0f, 0.95f, 0.85f);
            drawRect(-0.378f, 0.768f, -0.348f, 0.825f);
            glColor3f(0.95f, 0.35f, 0.10f);
            drawRect(-0.375f, 0.771f, -0.351f, 0.812f);
            glColor3f(0.15f, 0.60f, 0.25f);
            drawRect(-0.361f, 0.812f, -0.357f, 0.850f);
            drawTextLine("FRESH", -0.275f, 0.827f, 0.00026f, 1.0f, 1.0f, 1.0f);
            drawTextLine("JUICE", -0.275f, 0.778f, 0.00026f, 0.45f, 0.10f, 0.05f);
        } else if (ad == 1) {                // Sale
            glColor3f(0.72f, 0.08f, 0.32f);
            drawRect(x1, y1, x2, y2);
            drawTextLine("BIG SALE", middle, 0.827f, 0.00026f, 1.0f, 1.0f, 1.0f);
            if ((time / 400) % 2 == 0) drawTextLine("50% OFF", middle, 0.775f, 0.00032f, 1.0f, 0.88f, 0.20f);
        } else {                             // Phone
            glColor3f(0.10f, 0.22f, 0.45f);
            drawRect(x1, y1, x2, y2);
            glColor3f(0.05f, 0.05f, 0.07f);
            drawRect(-0.380f, 0.765f, -0.346f, 0.862f);
            glColor3f(0.35f, 0.80f, 0.90f);
            drawRect(-0.376f, 0.775f, -0.350f, 0.854f);
            drawTextLine("NEW", -0.275f, 0.827f, 0.00026f, 0.40f, 0.90f, 1.0f);
            drawTextLine("PHONE", -0.275f, 0.778f, 0.00026f, 1.0f, 1.0f, 1.0f);
        }
    }

    // Long banner on the metro bridge
    void drawBridgeBanner() {
        glColor3f(0.10f, 0.45f, 0.42f);
        drawRect(-0.62f, 0.462f, -0.12f, 0.538f);
        glColor3f(1.0f, 0.85f, 0.25f);
        drawRect(-0.62f, 0.462f, -0.605f, 0.538f);
        drawRect(-0.135f, 0.462f, -0.12f, 0.538f);
        drawTextLine("RIDE METRO, SAVE TIME", -0.37f, 0.483f, 0.00034f, 1.0f, 1.0f, 1.0f);
    }

    // =====================================================================
    //  TRAFFIC BUTTONS ON THE SCREEN (click with the mouse)
    // =====================================================================
    const float BUTTON_X = -0.97f, BUTTON_Y = 0.900f;
    const float BUTTON_W = 0.135f, BUTTON_H = 0.070f, BUTTON_GAP = 0.012f;

    void drawButtons() {
        const char* label[4] = { "RED", "YELLOW", "GREEN", "AUTO" };
        const float color[4][3] = { {0.90f,0.15f,0.15f}, {0.95f,0.75f,0.10f}, {0.15f,0.70f,0.25f}, {0.25f,0.45f,0.80f} };

        glColor3f(0.12f, 0.13f, 0.16f);
        drawRect(BUTTON_X - 0.012f, BUTTON_Y - 0.016f,
                 BUTTON_X + 4 * BUTTON_W + 3 * BUTTON_GAP + 0.012f, BUTTON_Y + BUTTON_H + 0.016f);

        for (int i = 0; i < 4; i++) {
            float x = BUTTON_X + i * (BUTTON_W + BUTTON_GAP);
            bool active = (i == 3) ? trafficAuto : (i == 2 - trafficState);
            float k = active ? 1.0f : 0.45f;

            if (active) {                            // White border
                glColor3f(1.0f, 1.0f, 1.0f);
                drawRect(x - 0.004f, BUTTON_Y - 0.005f, x + BUTTON_W + 0.004f, BUTTON_Y + BUTTON_H + 0.005f);
            }
            glColor3f(color[i][0] * k, color[i][1] * k, color[i][2] * k);
            drawRect(x, BUTTON_Y, x + BUTTON_W, BUTTON_Y + BUTTON_H);

            if (active && i == 1) glColor3f(0.0f, 0.0f, 0.0f);
            else glColor3f(1.0f, 1.0f, 1.0f);
            int pixels = 0;
            for (int n = 0; label[i][n] != '\0'; n++) pixels += glutBitmapWidth(GLUT_BITMAP_HELVETICA_12, label[i][n]);
            float width = 2.0f * pixels / glutGet(GLUT_WINDOW_WIDTH);
            glRasterPos2f(x + (BUTTON_W - width) / 2, BUTTON_Y + 0.024f);
            for (int n = 0; label[i][n] != '\0'; n++) glutBitmapCharacter(GLUT_BITMAP_HELVETICA_12, label[i][n]);
        }
    }

    void mouse(int button, int state, int px, int py) {
        if (button != GLUT_LEFT_BUTTON || state != GLUT_DOWN) return;
        float x = 2.0f * px / glutGet(GLUT_WINDOW_WIDTH) - 1.0f;
        float y = 1.0f - 2.0f * py / glutGet(GLUT_WINDOW_HEIGHT);
        for (int i = 0; i < 4; i++) {
            float left = BUTTON_X + i * (BUTTON_W + BUTTON_GAP);
            if (x >= left && x <= left + BUTTON_W && y >= BUTTON_Y && y <= BUTTON_Y + BUTTON_H) {
                pressTrafficButton(i);
            }
        }
    }

    // Small traffic light, baseY = bottom of the pole
    void drawTrafficLight(float x, float baseY) {
        float boxY = baseY + 0.080f;
        const float w = 0.0135f, h = 0.080f;

        // Pole
        glColor3f(0.3f, 0.3f, 0.3f);
        glBegin(GL_QUADS);
        glVertex2f(x - 0.0035f, baseY);
        glVertex2f(x + 0.0035f, baseY);
        glVertex2f(x + 0.0035f, boxY);
        glVertex2f(x - 0.0035f, boxY);
        glEnd();

        // Box
        glColor3f(0.1f, 0.1f, 0.1f);
        glBegin(GL_QUADS);
        glVertex2f(x - w, boxY);
        glVertex2f(x + w, boxY);
        glVertex2f(x + w, boxY + h);
        glVertex2f(x - w, boxY + h);
        glEnd();

        // Only the active light is bright, the other two are dark
        const float color[3][3] = { {0.1f,1.0f,0.2f}, {1.0f,0.85f,0.1f}, {1.0f,0.1f,0.1f} };
        for (int i = 0; i < 3; i++) {
            float y = boxY + 0.015f + i * 0.025f;      // green at bottom, red at top
            float k = (i == trafficState) ? 1.0f : 0.25f;
            glColor3f(color[i][0] * k, color[i][1] * k, color[i][2] * k);
            drawRoundLight(x, y, 0.0095f);

            if (i == trafficState) {                   // Soft glow
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glColor4f(color[i][0], color[i][1], color[i][2], 0.18f);
                drawRoundLight(x, y, 0.018f);
                drawRoundLight(x, y, 0.028f);
                glDisable(GL_BLEND);
            }
        }
    }

    // =====================================================================
    //  DRAWING VEHICLES
    //  Every vehicle is drawn facing right with the wheels at y = 0.
    //  glScalef(-1, 1, 1) mirrors it when it goes left.
    // =====================================================================
    void windowColor() {
        if (!isNight) glColor3f(0.7f, 0.85f, 1.0f);
        else glColor3f(1.0f, 0.8f, 0.4f);
    }

    void drawQuad(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4) {
        glBegin(GL_QUADS);
        glVertex2f(x1, y1);
        glVertex2f(x2, y2);
        glVertex2f(x3, y3);
        glVertex2f(x4, y4);
        glEnd();
    }

    // Wheel that turns with glRotatef
    void drawWheel(float x, float radius, float angle, bool thin) {
        glPushMatrix();
        glTranslatef(x, radius, 0.0f);
        glScalef(X_FIX, 1.0f, 1.0f);
        glRotatef(-angle, 0.0f, 0.0f, 1.0f);
        glColor3f(0.1f, 0.1f, 0.1f);
        if (thin) {                                  // Rickshaw wheel
            glLineWidth(2.0f);
            glBegin(GL_LINE_LOOP);
            for (int i = 0; i < 20; i++) glVertex2f(radius * cos(2 * PI * i / 20), radius * sin(2 * PI * i / 20));
            glEnd();
            glColor3f(0.65f, 0.65f, 0.68f);
        } else {
            drawFilledCircle(0.0f, 0.0f, radius);
            glColor3f(0.72f, 0.72f, 0.74f);
            drawFilledCircle(0.0f, 0.0f, radius * 0.58f);
            glColor3f(0.25f, 0.25f, 0.27f);
        }
        glLineWidth(1.0f);
        float spoke = thin ? radius : radius * 0.55f;
        glBegin(GL_LINES);
        for (int i = 0; i < (thin ? 4 : 2); i++) {
            float a = PI * i / (thin ? 4 : 2);
            glVertex2f(-spoke * cos(a), -spoke * sin(a));
            glVertex2f(spoke * cos(a), spoke * sin(a));
        }
        glEnd();
        glPopMatrix();
    }

    // Headlight in front, red light at the back (brighter when braking)
    void drawLights(float front, float back, float y, bool braking) {
        glColor3f(1.0f, 1.0f, 0.8f);
        drawRoundLight(front - 0.004f, y, 0.007f);
        if (braking) glColor3f(1.0f, 0.15f, 0.10f);
        else glColor3f(0.50f, 0.05f, 0.05f);
        drawRect(back, y - 0.006f, back + 0.005f, y + 0.006f);
    }

    // Text must not be mirrored, so it is scaled with dir again
    void drawSideText(const char* text, float x, float y, float size, float dir) {
        glPushMatrix();
        glTranslatef(x, 0.0f, 0.0f);
        glScalef(dir, 1.0f, 1.0f);
        glLineWidth(1.5f);
        drawCenteredText(text, 0.0f, y, size);
        glLineWidth(1.0f);
        glPopMatrix();
    }

    void drawThickLine(float x1, float y1, float x2, float y2, float pixels) {
        glLineWidth(pixels);
        glBegin(GL_LINES);
        glVertex2f(x1, y1);
        glVertex2f(x2, y2);
        glEnd();
        glLineWidth(1.0f);
    }

    // Shape of a car: x and y of the cabin and the body
    struct CarShape {
        float length;                          // Half of the length
        float bodyTop, roofTop;
        float back, roofBack, roofFront, front; // Cabin, from back to front
        float wheelX, wheelSize;
        const char* name;                      // Our own car names
    };

    //                              length  body    roof    back     rBack    rFront  front   wheelX  size
    const CarShape SEDAN_SHAPE  = { 0.072f, 0.046f, 0.080f, -0.050f, -0.036f, 0.026f, 0.044f, 0.044f, 0.017f, "NOVA" };
    const CarShape SUV_SHAPE    = { 0.076f, 0.056f, 0.100f, -0.072f, -0.066f, 0.024f, 0.042f, 0.046f, 0.021f, "TERRA" };
    const CarShape HATCH_SHAPE  = { 0.058f, 0.048f, 0.086f, -0.054f, -0.044f, 0.016f, 0.036f, 0.035f, 0.016f, "MINO" };
    const CarShape SPORT_SHAPE  = { 0.078f, 0.040f, 0.064f, -0.044f, -0.016f, 0.012f, 0.040f, 0.048f, 0.018f, "VOLT X" };
    const CarShape PICKUP_SHAPE = { 0.080f, 0.050f, 0.092f, -0.004f,  0.000f, 0.034f, 0.050f, 0.050f, 0.020f, "RHINO" };

    const CarShape POLICE_SHAPE = { 0.076f, 0.056f, 0.100f, -0.072f, -0.066f, 0.024f, 0.042f, 0.046f, 0.021f, "" };

    void drawCarShape(const Vehicle& v, const CarShape& s, float dir) {
        const float* c = v.color;
        float L = s.length, B = s.bodyTop, R = s.roofTop;
        float middle = (s.roofBack + s.roofFront) / 2;

        // Body (front is a little lower) and cabin
        glColor3f(c[0], c[1], c[2]);
        drawQuad(-L, 0.013f, L, 0.013f, L, B - 0.007f, s.front, B);
        drawQuad(-L, 0.013f, s.front, B, s.front, B, -L, B);
        drawQuad(s.back, B, s.front, B, s.roofFront, R, s.roofBack, R);

        // Two windows and the driver
        windowColor();
        float slopeBack = (s.roofBack - s.back) * 0.8f, slopeFront = (s.front - s.roofFront) * 0.8f;
        drawQuad(s.back + 0.006f, B + 0.001f, middle - 0.002f, B + 0.001f,
                 middle - 0.002f, R - 0.006f, s.back + 0.006f + slopeBack, R - 0.006f);
        drawQuad(middle + 0.002f, B + 0.001f, s.front - 0.007f, B + 0.001f,
                 s.front - 0.007f - slopeFront, R - 0.006f, middle + 0.002f, R - 0.006f);
        glColor3f(0.20f, 0.20f, 0.24f);
        drawRect(middle + 0.006f, B + 0.001f, middle + 0.016f, B + 0.008f);
        drawRoundLight(middle + 0.011f, B + 0.014f, 0.0075f);

        // Lower line, door, handle, name
        glColor3f(c[0] * 0.55f, c[1] * 0.55f, c[2] * 0.55f);
        drawRect(-L, 0.013f, L, 0.019f);
        drawRect(middle - 0.0005f, 0.019f, middle + 0.0005f, B);
        drawRect(middle - 0.012f, B - 0.008f, middle - 0.004f, B - 0.006f);
        glColor3f(0.85f, 0.85f, 0.88f);
        drawSideText(s.name, middle + 0.013f, B - 0.017f, 0.00007f, dir);

        drawLights(L, -L, B - 0.013f, v.braking);
        drawWheel(-s.wheelX, s.wheelSize, v.wheel, false);
        drawWheel(s.wheelX, s.wheelSize, v.wheel, false);
    }

    void drawTaxi(const Vehicle& v, float dir) {
        drawCarShape(v, SEDAN_SHAPE, dir);
        glColor3f(0.10f, 0.10f, 0.10f);                                // Black and yellow squares
        for (int i = 0; i < 11; i++) drawRect(-0.060f + i * 0.011f, i % 2 ? 0.026f : 0.022f, -0.0545f + i * 0.011f, i % 2 ? 0.030f : 0.026f);
        glColor3f(1.0f, 1.0f, 0.85f);
        drawRect(-0.022f, 0.080f, 0.014f, 0.095f);
        glColor3f(0.1f, 0.1f, 0.1f);
        drawSideText("TAXI", -0.004f, 0.083f, 0.00010f, dir);
    }

    void drawPickup(const Vehicle& v, float dir) {
        glColor3f(0.85f, 0.60f, 0.30f);                                // Boxes in the back
        drawRect(-0.070f, 0.050f, -0.044f, 0.072f);
        glColor3f(0.35f, 0.65f, 0.35f);
        drawRect(-0.042f, 0.050f, -0.016f, 0.066f);
        drawCarShape(v, PICKUP_SHAPE, dir);
    }

    void drawFlashLight(float x, float y) {
        bool red = (simClock() / 150) % 2 == 0;
        glColor3f(red ? 1.0f : 0.3f, 0.1f, 0.1f);
        drawRect(x - 0.014f, y, x, y + 0.010f);
        glColor3f(0.1f, 0.2f, red ? 0.4f : 1.0f);
        drawRect(x, y, x + 0.014f, y + 0.010f);
    }

    void drawPoliceCar(const Vehicle& v, float dir) {
        drawCarShape(v, POLICE_SHAPE, dir);
        glColor3f(0.95f, 0.95f, 0.97f);
        drawRect(-0.076f, 0.024f, 0.076f, 0.047f);
        glColor3f(0.10f, 0.18f, 0.45f);
        drawSideText("POLICE", -0.004f, 0.028f, 0.00014f, dir);
        drawLights(0.076f, -0.076f, 0.043f, v.braking);
        drawWheel(-0.046f, 0.021f, v.wheel, false);
        drawWheel(0.046f, 0.021f, v.wheel, false);
        if (chasePhase >= 1 && chasePhase <= 5) drawFlashLight(-0.020f, 0.100f);
        else {
            glColor3f(0.25f, 0.25f, 0.35f);
            drawRect(-0.034f, 0.100f, -0.006f, 0.110f);
        }
    }

    // Motorbike with rider. Bright red colour = food delivery with a box.
    void drawBike(const Vehicle& v, float dir) {
        const float* c = v.color;
        bool delivery = c[0] > 0.8f;
        drawWheel(-0.030f, 0.020f, v.wheel, false);
        drawWheel(0.031f, 0.020f, v.wheel, false);
        glColor3f(0.30f, 0.30f, 0.33f);                                // Engine, pipe, fork
        drawRect(-0.012f, 0.016f, 0.010f, 0.034f);
        drawThickLine(-0.040f, 0.017f, 0.000f, 0.017f, 3.0f);
        drawThickLine(0.031f, 0.020f, 0.020f, 0.056f, 2.5f);
        drawThickLine(0.020f, 0.056f, 0.013f, 0.060f, 2.5f);
        glColor3f(c[0], c[1], c[2]);                                   // Tank and back part
        drawQuad(-0.006f, 0.034f, 0.018f, 0.036f, 0.018f, 0.050f, -0.004f, 0.047f);
        drawQuad(-0.038f, 0.044f, -0.006f, 0.032f, -0.004f, 0.044f, -0.040f, 0.050f);
        glColor3f(0.08f, 0.08f, 0.08f);
        drawRect(-0.034f, 0.046f, -0.004f, 0.052f);                    // Seat

        glColor3f(0.18f, 0.20f, 0.30f);                                // Rider: leg, body, arm
        drawThickLine(-0.014f, 0.055f, 0.006f, 0.048f, 5.0f);
        drawThickLine(0.006f, 0.048f, -0.001f, 0.024f, 4.5f);
        if (delivery) glColor3f(0.85f, 0.20f, 0.20f);
        else glColor3f(0.92f, 0.90f, 0.82f);
        drawQuad(-0.021f, 0.053f, -0.008f, 0.053f, 0.002f, 0.086f, -0.012f, 0.088f);
        drawThickLine(-0.003f, 0.081f, 0.013f, 0.061f, 3.5f);
        glColor3f(c[0] * 0.8f, c[1] * 0.8f, c[2] * 0.8f);              // Helmet
        drawRoundLight(-0.001f, 0.098f, 0.0135f);
        glColor3f(0.15f, 0.18f, 0.22f);
        drawRect(0.001f, 0.094f, 0.0092f, 0.101f);

        if (delivery) {
            glColor3f(0.95f, 0.75f, 0.15f);
            drawRect(-0.046f, 0.054f, -0.023f, 0.084f);
            glColor3f(0.20f, 0.12f, 0.08f);
            drawSideText("FOOD", -0.0345f, 0.065f, 0.00007f, dir);
        }
        glColor3f(1.0f, 1.0f, 0.8f);
        drawRoundLight(0.024f, 0.050f, 0.006f);
        if (v.braking) glColor3f(1.0f, 0.15f, 0.10f);
        else glColor3f(0.50f, 0.05f, 0.05f);
        drawRect(-0.042f, 0.044f, -0.038f, 0.050f);
    }

    void drawBus(const Vehicle& v, float dir) {
        const float* c = v.color;
        bool school = v.type == SCHOOL_BUS;
        glColor3f(c[0], c[1], c[2]);
        drawRect(-0.144f, 0.018f, 0.144f, 0.150f);
        glColor3f(c[0] * 0.7f, c[1] * 0.7f, c[2] * 0.7f);
        drawRect(-0.144f, 0.018f, 0.144f, 0.030f);
        drawRect(-0.144f, 0.146f, 0.144f, 0.156f);
        windowColor();
        for (int i = 0; i < 5; i++) drawRect(-0.132f + i * 0.044f, 0.092f, -0.094f + i * 0.044f, 0.136f);
        drawRect(0.122f, 0.070f, 0.144f, 0.136f);                 // Front glass
        drawRect(0.091f, 0.030f, 0.114f, 0.136f);                 // Door
        glColor3f(0.25f, 0.25f, 0.27f);
        if (school && v.stopTimer > 0) drawRect(0.093f, 0.030f, 0.112f, 0.134f);   // Open door
        else drawRect(0.102f, 0.030f, 0.1035f, 0.136f);
        if (school) {                                             // Black lines and warning lights
            glColor3f(0.10f, 0.10f, 0.10f);
            drawRect(-0.144f, 0.038f, 0.090f, 0.041f);
            drawRect(-0.144f, 0.085f, 0.090f, 0.088f);
            glColor3f(0.12f, 0.12f, 0.35f);
            drawSideText("SCHOOL BUS", -0.026f, 0.052f, 0.00024f, dir);
            bool on = v.stopTimer > 0 && (simClock() / 300) % 2 == 0;
            glColor3f(on ? 1.0f : 0.5f, on ? 0.35f : 0.2f, 0.05f);
            drawRect(-0.140f, 0.156f, -0.126f, 0.165f);
            drawRect(0.126f, 0.156f, 0.140f, 0.165f);
        } else {
        glColor3f(1.0f, 1.0f, 1.0f);
        drawRect(-0.108f, 0.044f, 0.078f, 0.082f);
        glColor3f(0.10f, 0.35f, 0.65f);
        drawSideText("CITY BOOK FAIR", -0.015f, 0.054f, 0.00019f, dir);
        }
        drawLights(0.144f, -0.144f, 0.048f, v.braking);
        drawWheel(-0.090f, 0.024f, v.wheel, false);
        drawWheel(0.070f, 0.024f, v.wheel, false);
    }

    void drawTruck(const Vehicle& v, float dir) {
        const float* c = v.color;
        glColor3f(0.25f, 0.25f, 0.27f);
        drawRect(-0.130f, 0.020f, 0.120f, 0.032f);
        glColor3f(c[0], c[1], c[2]);                              // Container
        drawRect(-0.130f, 0.032f, 0.052f, 0.145f);
        glColor3f(0.95f, 0.75f, 0.20f);
        drawRect(-0.130f, 0.045f, 0.052f, 0.051f);
        drawRect(-0.130f, 0.128f, 0.052f, 0.134f);
        glColor3f(1.0f, 1.0f, 1.0f);
        drawSideText("FAST CARGO", -0.039f, 0.080f, 0.00020f, dir);
        glColor3f(0.85f, 0.30f, 0.20f);                           // Cabin
        drawQuad(0.058f, 0.025f, 0.130f, 0.025f, 0.130f, 0.070f, 0.058f, 0.070f);
        drawQuad(0.058f, 0.070f, 0.130f, 0.070f, 0.112f, 0.115f, 0.058f, 0.115f);
        windowColor();
        drawQuad(0.070f, 0.071f, 0.122f, 0.071f, 0.108f, 0.106f, 0.070f, 0.106f);
        drawLights(0.130f, -0.130f, 0.046f, v.braking);
        drawWheel(-0.095f, 0.023f, v.wheel, false);
        drawWheel(-0.055f, 0.023f, v.wheel, false);
        drawWheel(0.095f, 0.023f, v.wheel, false);
    }

    void drawCng(const Vehicle& v) {
        const float* c = v.color;
        glColor3f(c[0], c[1], c[2]);
        drawQuad(-0.046f, 0.014f, 0.040f, 0.014f, 0.048f, 0.044f, -0.046f, 0.044f);
        drawRect(-0.046f, 0.044f, -0.036f, 0.084f);
        drawQuad(0.030f, 0.044f, 0.046f, 0.044f, 0.030f, 0.084f, 0.024f, 0.084f);
        glColor3f(0.10f, 0.30f, 0.18f);                           // Roof
        drawQuad(-0.048f, 0.082f, 0.034f, 0.082f, 0.024f, 0.096f, -0.040f, 0.096f);
        windowColor();
        drawQuad(-0.036f, 0.044f, 0.030f, 0.044f, 0.024f, 0.082f, -0.036f, 0.082f);
        glColor3f(0.35f, 0.38f, 0.36f);                           // Side grille
        for (int i = 0; i < 4; i++) drawRect(-0.036f + i * 0.010f, 0.044f, -0.0345f + i * 0.010f, 0.082f);
        drawRect(-0.036f, 0.062f, -0.005f, 0.064f);
        glColor3f(0.15f, 0.20f, 0.35f);                           // Driver
        drawRect(0.006f, 0.044f, 0.019f, 0.062f);
        glColor3f(0.80f, 0.58f, 0.42f);
        drawRoundLight(0.013f, 0.069f, 0.009f);
        drawLights(0.048f, -0.046f, 0.032f, v.braking);
        drawWheel(-0.028f, 0.015f, v.wheel, false);
        drawWheel(0.034f, 0.015f, v.wheel, false);
    }

    void drawRickshaw(const Vehicle& v) {
        const float* c = v.color;
        float pedal = v.wheel * PI / 180.0f * 0.5f;
        float footX = 0.024f + 0.006f * cos(pedal), footY = 0.024f - 0.008f * sin(pedal);
        float footX2 = 0.024f - 0.006f * cos(pedal), footY2 = 0.024f + 0.008f * sin(pedal);

        // Hood behind the passenger
        glColor3f(c[0], c[1], c[2]);
        glBegin(GL_TRIANGLE_FAN);
        glVertex2f(-0.030f, 0.060f);
        for (int i = 0; i <= 12; i++) {
            float a = PI * (0.35f + 0.80f * i / 12);
            glVertex2f(-0.030f + 0.030f * cos(a), 0.072f + 0.046f * sin(a));
        }
        glEnd();
        glColor3f(0.98f, 0.80f, 0.20f);
        drawThickLine(-0.030f, 0.066f, -0.030f, 0.116f, 1.5f);
        drawThickLine(-0.032f, 0.066f, -0.050f, 0.098f, 1.5f);

        // Passenger
        glColor3f(0.35f, 0.60f, 0.75f);
        drawRect(-0.030f, 0.054f, -0.016f, 0.080f);
        glColor3f(0.80f, 0.58f, 0.42f);
        drawRoundLight(-0.022f, 0.090f, 0.010f);
        glColor3f(0.12f, 0.08f, 0.06f);
        drawRoundLight(-0.0235f, 0.095f, 0.008f);
        glColor3f(0.20f, 0.22f, 0.35f);
        drawRect(-0.026f, 0.050f, -0.006f, 0.058f);
        drawRect(-0.010f, 0.034f, -0.005f, 0.056f);

        // Seat with painted panel
        glColor3f(0.15f, 0.45f, 0.65f);
        drawRect(-0.052f, 0.034f, -0.014f, 0.052f);
        glColor3f(0.98f, 0.80f, 0.20f);
        drawRoundLight(-0.033f, 0.043f, 0.006f);

        // Frame, wheels and far leg
        drawWheel(-0.034f, 0.024f, v.wheel, true);
        drawWheel(0.044f, 0.022f, v.wheel, true);
        glColor3f(0.15f, 0.15f, 0.17f);
        drawThickLine(-0.034f, 0.024f, 0.024f, 0.024f, 2.0f);
        drawThickLine(0.024f, 0.024f, 0.036f, 0.052f, 2.0f);
        drawThickLine(0.024f, 0.024f, 0.012f, 0.054f, 2.0f);
        drawThickLine(0.044f, 0.022f, 0.036f, 0.066f, 2.0f);
        drawThickLine(0.036f, 0.066f, 0.030f, 0.068f, 2.0f);
        glColor3f(0.35f, 0.28f, 0.22f);
        drawThickLine(0.012f, 0.057f, 0.026f, 0.046f + (footY2 - 0.024f), 3.0f);
        drawThickLine(0.026f, 0.046f + (footY2 - 0.024f), footX2, footY2, 3.0f);

        // Puller
        glColor3f(0.85f, 0.80f, 0.65f);
        drawQuad(0.006f, 0.056f, 0.018f, 0.056f, 0.026f, 0.086f, 0.014f, 0.088f);
        glColor3f(0.75f, 0.52f, 0.36f);
        drawThickLine(0.020f, 0.082f, 0.031f, 0.068f, 2.5f);
        drawRoundLight(0.023f, 0.096f, 0.010f);
        glColor3f(0.12f, 0.08f, 0.06f);
        drawRoundLight(0.0215f, 0.101f, 0.008f);
        glColor3f(0.45f, 0.36f, 0.28f);
        drawThickLine(0.012f, 0.057f, 0.027f, 0.046f + (footY - 0.024f), 3.5f);
        drawThickLine(0.027f, 0.046f + (footY - 0.024f), footX, footY, 3.5f);
    }

    void drawAmbulance(const Vehicle& v, float dir) {
        glColor3f(0.97f, 0.97f, 0.97f);
        drawRect(-0.095f, 0.016f, 0.060f, 0.108f);
        drawQuad(0.060f, 0.016f, 0.095f, 0.016f, 0.095f, 0.058f, 0.060f, 0.108f);
        glColor3f(0.85f, 0.12f, 0.12f);
        drawRect(-0.095f, 0.034f, 0.095f, 0.044f);
        windowColor();
        drawQuad(0.052f, 0.062f, 0.088f, 0.062f, 0.063f, 0.098f, 0.052f, 0.098f);
        glColor3f(0.85f, 0.12f, 0.12f);
        drawSideText("AMBULANCE", -0.026f, 0.064f, 0.00020f, dir);
        drawFlashLight(0.034f, 0.108f);
        drawLights(0.095f, -0.095f, 0.052f, false);
        drawWheel(-0.058f, 0.020f, v.wheel, false);
        drawWheel(0.058f, 0.020f, v.wheel, false);
    }

    // mirrored = true draws the reflection on the wet road
    void drawVehicle(int id, bool mirrored) {
        const Vehicle& v = vehicles[id];
        if (!v.active) return;
        float dir = directionOf(v);
        glPushMatrix();
        glTranslatef(v.x, v.y, 0.0f);                              // Translation
        glScalef(dir, mirrored ? -1.0f : 1.0f, 1.0f);              // Reflection
        switch (v.type) {
            case SEDAN:     drawCarShape(v, SEDAN_SHAPE, dir); break;
            case SUV:       drawCarShape(v, SUV_SHAPE, dir); break;
            case HATCHBACK: drawCarShape(v, HATCH_SHAPE, dir); break;
            case SPORT:     drawCarShape(v, SPORT_SHAPE, dir); break;
            case PICKUP:    drawPickup(v, dir); break;
            case TAXI:      drawTaxi(v, dir); break;
            case BIKE:      drawBike(v, dir); break;
            case POLICE:    drawPoliceCar(v, dir); break;
            case BUS:
            case SCHOOL_BUS: drawBus(v, dir); break;
            case TRUCK:     drawTruck(v, dir); break;
            case CNG:       drawCng(v); break;
            case RICKSHAW:  drawRickshaw(v); break;
            case AMBULANCE: drawAmbulance(v, dir); break;
        }
        glPopMatrix();

        // Water from the back wheel
        if (!mirrored && wetness > 0.4f && v.speed > 0.0022f) {
            float back = v.x - dir * HALF_LENGTH[v.type] * 0.65f;
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glColor4f(0.85f, 0.92f, 1.0f, 0.55f);
            glLineWidth(1.0f);
            glBegin(GL_LINES);
            for (int i = 0; i < 10; i++) {
                float distance = randomBetween(0.0f, 0.045f);
                float height = randomBetween(0.0f, 0.022f) * (1.0f - distance * 10.0f);
                glVertex2f(back - dir * distance, v.y + height);
                glVertex2f(back - dir * (distance + 0.006f), v.y + height + 0.004f);
            }
            glEnd();
            glDisable(GL_BLEND);
        }
    }

    void drawSpecialVehicles(bool mirrored) {
        for (int id = AMBULANCE_ID; id <= POLICE_ID; id++) drawVehicle(id, mirrored);
    }

    void drawLane(int lane, bool mirrored) {
        for (int i = 0; i < VEHICLE_COUNT; i++) {
            if (!isSpecial(i) && vehicles[i].lane == lane) drawVehicle(i, mirrored);
        }
    }

    // Train door: two parts slide to the sides when the train is standing
    void drawTrainDoor(float x1, float x2) {
        float half = (x2 - x1) / 2;
        float slide = half * 0.85f * trainDoor;
        glColor3f(0.98f, 0.90f, 0.70f);              // Light inside the train
        drawRect(x1, 0.55f, x2, 0.70f);
        glColor3f(0.80f, 0.70f, 0.52f);
        drawRect(x1, 0.55f, x2, 0.575f);
        glColor3f(0.7f, 0.85f, 1.0f);                // Door parts
        drawRect(x1, 0.55f, x1 + half - slide, 0.70f);
        drawRect(x2 - half + slide, 0.55f, x2, 0.70f);
        glColor3f(0.1f, 0.1f, 0.1f);
        drawRect(x1 + half - slide - 0.0015f, 0.55f, x1 + half - slide, 0.70f);
        drawRect(x2 - half + slide, 0.55f, x2 - half + slide + 0.0015f, 0.70f);
    }

    // Function to draw the animated train
    void drawTrain(GLfloat x) {
        glPushMatrix();
        glTranslatef(x, 0.0f, 0.0f); // Use the animated x position

        // Main train body
        glColor3f(0.2f, 0.5f, 0.8f); // Blue body
        glBegin(GL_QUADS);
        glVertex2f(-0.8f, 0.55f);
        glVertex2f(0.4f, 0.55f);
        glVertex2f(0.4f, 0.72f);
        glVertex2f(-0.8f, 0.72f);
        glEnd();

        // ===== FRONT PART (DRIVER CAB) - REALISTIC DESIGN =====
        glColor3f(0.15f, 0.4f, 0.7f); // Darker blue for front
        glBegin(GL_QUADS);
        glVertex2f(0.4f, 0.55f);   // Bottom right
        glVertex2f(0.45f, 0.55f);  // Bottom front
        glVertex2f(0.45f, 0.67f);  // Top front
        glVertex2f(0.4f, 0.72f);   // Top right
        glEnd();

        // Front windshield - large panoramic
        glColor3f(0.7f, 0.85f, 1.0f); // Light blue glass
        glBegin(GL_QUADS);
        glVertex2f(0.41f, 0.60f);
        glVertex2f(0.44f, 0.60f);
        glVertex2f(0.44f, 0.66f);
        glVertex2f(0.41f, 0.70f);
        glEnd();

        // Windshield frame
        glColor3f(0.1f, 0.1f, 0.1f);
        glLineWidth(2.0f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(0.41f, 0.60f);
        glVertex2f(0.44f, 0.60f);
        glVertex2f(0.44f, 0.66f);
        glVertex2f(0.41f, 0.70f);
        glEnd();

        // ===== TRAIN ROOF AND UPPER STRUCTURE =====
        glColor3f(1.0f, 1.0f, 1.0f); // White roof
        glBegin(GL_QUADS);
        glVertex2f(-0.7f, 0.72f);
        glVertex2f(0.4f, 0.72f);
        glVertex2f(0.4f, 0.74f);
        glVertex2f(-0.7f, 0.74f);
        glEnd();

        // Front roof extension
        glBegin(GL_QUADS);
        glVertex2f(0.4f, 0.72f);
        glVertex2f(0.42f, 0.70f);
        glVertex2f(0.42f, 0.72f);
        glVertex2f(0.4f, 0.74f);
        glEnd();

        // Lower white stripe
        glBegin(GL_QUADS);
        glVertex2f(-0.8f, 0.55f);
        glVertex2f(0.4f, 0.55f);
        glVertex2f(0.4f, 0.62f);
        glVertex2f(-0.8f, 0.62f);
        glEnd();

        // ===== WINDOWS AND DOORS =====
        glColor3f(0.7f, 0.85f, 1.0f); // Window color

        // Window 1
        glBegin(GL_QUADS);
        glVertex2f(-0.78f, 0.60f);
        glVertex2f(-0.5f, 0.60f);
        glVertex2f(-0.5f, 0.7f);
        glVertex2f(-0.78f, 0.7f);
        glEnd();

        // Door 1
        drawTrainDoor(-0.48f, -0.40f);
        glColor3f(0.7f, 0.85f, 1.0f);

        // Window 2
        glBegin(GL_QUADS);
        glVertex2f(-0.38f, 0.60f);
        glVertex2f(-0.12f, 0.60f);
        glVertex2f(-0.12f, 0.7f);
        glVertex2f(-0.38f, 0.7f);
        glEnd();

        // Door 2
        drawTrainDoor(-0.10f, -0.02f);
        glColor3f(0.7f, 0.85f, 1.0f);

        // Window 3
        glBegin(GL_QUADS);
        glVertex2f(0.0f, 0.60f);
        glVertex2f(0.25f, 0.60f);
        glVertex2f(0.25f, 0.7f);
        glVertex2f(0.0f, 0.7f);
        glEnd();

        // Window frames
        glColor3f(0.1f, 0.1f, 0.1f);
        glLineWidth(1.5f);

        // Frame for window 1
        glBegin(GL_LINE_LOOP);
        glVertex2f(-0.78f, 0.60f);
        glVertex2f(-0.5f, 0.60f);
        glVertex2f(-0.5f, 0.7f);
        glVertex2f(-0.78f, 0.7f);
        glEnd();

        // Frame for door 1
        glBegin(GL_LINE_LOOP);
        glVertex2f(-0.48f, 0.55f);
        glVertex2f(-0.4f, 0.55f);
        glVertex2f(-0.4f, 0.7f);
        glVertex2f(-0.48f, 0.7f);
        glEnd();

        // Frame for window 2
        glBegin(GL_LINE_LOOP);
        glVertex2f(-0.38f, 0.60f);
        glVertex2f(-0.12f, 0.60f);
        glVertex2f(-0.12f, 0.7f);
        glVertex2f(-0.38f, 0.7f);
        glEnd();

        // Frame for door 2
        glBegin(GL_LINE_LOOP);
        glVertex2f(-0.1f, 0.55f);
        glVertex2f(-0.02f, 0.55f);
        glVertex2f(-0.02f, 0.7f);
        glVertex2f(-0.1f, 0.7f);
        glEnd();

        // Frame for window 3
        glBegin(GL_LINE_LOOP);
        glVertex2f(0.0f, 0.60f);
        glVertex2f(0.25f, 0.60f);
        glVertex2f(0.25f, 0.7f);
        glVertex2f(0.0f, 0.7f);
        glEnd();

        // ===== ADDITIONAL DETAILS =====
        // Side mirrors
        glColor3f(0.3f, 0.3f, 0.3f);
        glBegin(GL_QUADS);
        glVertex2f(0.38f, 0.68f);
        glVertex2f(0.39f, 0.68f);
        glVertex2f(0.39f, 0.70f);
        glVertex2f(0.38f, 0.70f);
        glEnd();

        // Metro logo/text on side
        glColor3f(0.15f, 0.4f, 0.7f);
        glPushMatrix();
        glTranslatef(-0.3f, 0.57f, 0.0f);
        glScalef(0.0002f, 0.0002f, 0.0002f);
        const char* metroText = "METRO";
        for (int i = 0; metroText[i] != '\0'; i++) {
            glutStrokeCharacter(GLUT_STROKE_ROMAN, metroText[i]);
        }
        glPopMatrix();

        glPopMatrix();
    }

    // Function to draw a realistic airplane
    void drawAirplane(GLfloat x, GLfloat y, GLfloat scale) {
        glPushMatrix();
        glTranslatef(x, y, 0.0f);
        glScalef(scale, scale, 1.0f);

        // Main airplane body - fuselage
        glColor3f(0.95f, 0.95f, 0.95f); // White body
        glBegin(GL_QUADS);
        glVertex2f(-0.15f, -0.01f);
        glVertex2f(0.15f, -0.01f);
        glVertex2f(0.15f, 0.01f);
        glVertex2f(-0.15f, 0.01f);
        glEnd();

        // Nose cone - tapered front
        glBegin(GL_TRIANGLES);
        glVertex2f(0.15f, 0.0f);
        glVertex2f(0.20f, 0.0f);
        glVertex2f(0.15f, 0.015f);
        glEnd();

        // Main wings - large and realistic
        glColor3f(0.8f, 0.8f, 0.85f); // Light gray wings
        glBegin(GL_QUADS);
        // Left wing
        glVertex2f(-0.08f, 0.01f);
        glVertex2f(0.08f, 0.01f);
        glVertex2f(0.25f, -0.03f);
        glVertex2f(-0.25f, -0.03f);
        glEnd();

        // Vertical stabilizer (tail fin)
        glColor3f(0.7f, 0.7f, 0.75f);
        glBegin(GL_QUADS);
        glVertex2f(-0.12f, 0.01f);
        glVertex2f(-0.10f, 0.01f);
        glVertex2f(-0.10f, 0.06f);
        glVertex2f(-0.12f, 0.06f);
        glEnd();

        // Horizontal stabilizers (tail wings)
        glBegin(GL_QUADS);
        // Left horizontal stabilizer
        glVertex2f(-0.14f, 0.01f);
        glVertex2f(-0.08f, 0.01f);
        glVertex2f(-0.18f, 0.03f);
        glVertex2f(-0.20f, 0.03f);

        // Right horizontal stabilizer
        glVertex2f(-0.14f, 0.01f);
        glVertex2f(-0.08f, 0.01f);
        glVertex2f(-0.04f, 0.03f);
        glVertex2f(-0.02f, 0.03f);
        glEnd();

        // Engine nacelles
        glColor3f(0.3f, 0.3f, 0.35f); // Dark gray engines
        // Left engine
        glBegin(GL_QUADS);
        glVertex2f(0.02f, -0.03f);
        glVertex2f(0.08f, -0.03f);
        glVertex2f(0.08f, -0.01f);
        glVertex2f(0.02f, -0.01f);
        glEnd();

        // Right engine
        glBegin(GL_QUADS);
        glVertex2f(-0.02f, -0.03f);
        glVertex2f(-0.08f, -0.03f);
        glVertex2f(-0.08f, -0.01f);
        glVertex2f(-0.02f, -0.01f);
        glEnd();

        // Cockpit windows
        glColor3f(0.6f, 0.8f, 1.0f); // Blue tinted windows
        glBegin(GL_QUADS);
        glVertex2f(0.10f, 0.005f);
        glVertex2f(0.13f, 0.005f);
        glVertex2f(0.13f, 0.015f);
        glVertex2f(0.10f, 0.015f);
        glEnd();

        // Passenger windows (small series)
        for(int i = 0; i < 4; i++) {
            glBegin(GL_QUADS);
            glVertex2f(0.02f - i*0.03f, 0.005f);
            glVertex2f(0.04f - i*0.03f, 0.005f);
            glVertex2f(0.04f - i*0.03f, 0.015f);
            glVertex2f(0.02f - i*0.03f, 0.015f);
            glEnd();
        }

        // Wing details - flaps and ailerons
        glColor3f(0.5f, 0.5f, 0.55f);
        glLineWidth(1.5f);
        glBegin(GL_LINES);
        // Wing separation lines
        glVertex2f(-0.08f, -0.01f); glVertex2f(-0.20f, -0.02f);
        glVertex2f(0.08f, -0.01f); glVertex2f(0.20f, -0.02f);
        glEnd();

        glPopMatrix();
    }

    // Lower road: vehicles change the lane here, so draw them from far (high y) to near (low y)
    void drawLowerRoad(bool mirrored) {
        int order[VEHICLE_COUNT], count = 0;
        for (int i = 0; i < VEHICLE_COUNT; i++) {
            if (vehicles[i].lane < 2) continue;
            int k = count++;
            while (k > 0 && vehicles[order[k - 1]].y < vehicles[i].y) {   // Insertion sort
                order[k] = order[k - 1];
                k--;
            }
            order[k] = i;
        }
        for (int i = 0; i < count; i++) drawVehicle(order[i], mirrored);
    }

    // =====================================================================
    //  DRAWING THE POLICE OFFICERS
    // =====================================================================
    void drawPoliceCap(float headY) {
        glColor3f(0.08f, 0.11f, 0.24f);
        drawRect(-0.0140f, headY + 0.006f, 0.0140f, headY + 0.015f);
        drawQuad(-0.0110f, headY + 0.013f, 0.0110f, headY + 0.013f, 0.0140f, headY + 0.021f, -0.0140f, headY + 0.021f);
        glColor3f(0.95f, 0.80f, 0.25f);
        drawRect(-0.0020f, headY + 0.008f, 0.0025f, headY + 0.014f);
    }

    void drawWalkingOfficer(const Person& p) {
        drawIndoorPerson(p, SIDE_VIEW, true);
        glPushMatrix();
        glTranslatef(p.x, p.y, 0.0f);
        glScalef(p.scale * X_FIX * (p.speed > 0 ? 1.0f : -1.0f), p.scale, 1.0f);
        float headY = 2.0f * LEG * cos(LEG_SWING * sin(p.phase)) + 0.065f;
        drawPoliceCap(headY);
        glColor3f(0.08f, 0.11f, 0.24f);
        drawRect(0.010f, headY + 0.005f, 0.020f, headY + 0.008f);      // Front of the cap
        glPopMatrix();
    }

    // One arm in two parts. White glove at the end.
    void drawOfficerArm(float x, float y, float upper, float lower) {
        glColor3f(0.45f, 0.62f, 0.70f);
        drawLimb(x, y, 0.020f, upper, 0.0085f);
        drawLimb(x, y, 0.018f, lower, 0.0075f);
        glColor3f(1.0f, 1.0f, 1.0f);
        drawFilledCircle(x, y, 0.0060f);
    }

    // Traffic police shows the same signal as the traffic light
    void drawTrafficPolice(float x, float y) {
        float t = simClock() / 1000.0f;

        glColor3f(0.92f, 0.92f, 0.92f);                                // Round platform
        drawRect(x - 0.026f, y - 0.022f, x + 0.026f, y - 0.004f);
        glColor3f(0.85f, 0.15f, 0.12f);
        for (int i = 0; i < 3; i++) drawRect(x - 0.026f + i * 0.0208f, y - 0.022f, x - 0.0156f + i * 0.0208f, y - 0.004f);

        glPushMatrix();
        glTranslatef(x, y, 0.0f);
        glScalef(1.08f * X_FIX, 1.08f, 1.0f);
        float hipY = 0.060f, shoulderY = 0.100f, headY = 0.120f;

        for (int side = -1; side <= 1; side += 2) {                    // Legs and shoes
            glColor3f(0.10f, 0.14f, 0.28f);
            drawRect(side * 0.0062f - 0.0052f, 0.0f, side * 0.0062f + 0.0052f, hipY);
            glColor3f(0.05f, 0.05f, 0.05f);
            drawRect(side * 0.0065f - 0.0062f, -0.005f, side * 0.0065f + 0.0062f, 0.003f);
        }
        glColor3f(0.45f, 0.62f, 0.70f);                                // Shirt
        drawQuad(-0.0115f, hipY - 0.004f, 0.0115f, hipY - 0.004f, 0.0145f, shoulderY + 0.004f, -0.0145f, shoulderY + 0.004f);
        glColor3f(0.85f, 0.95f, 0.15f);                                // Safety vest
        drawQuad(-0.0105f, hipY + 0.002f, 0.0105f, hipY + 0.002f, 0.0115f, shoulderY + 0.003f, -0.0115f, shoulderY + 0.003f);
        glColor3f(0.95f, 0.95f, 0.95f);
        drawRect(-0.0110f, hipY + 0.012f, 0.0110f, hipY + 0.017f);
        glColor3f(0.80f, 0.58f, 0.42f);                                // Neck and face
        drawRect(-0.004f, shoulderY + 0.002f, 0.004f, headY);
        drawFilledCircle(0.0f, headY, 0.0120f);
        drawPoliceCap(headY);

        // Arm angle: 0 = down, PI/2 = to the right, PI = up
        float wave = 0.45f * sin(t * 6.0f);
        if (trafficState == 0) {                                       // Vehicles go: arm shows the way
            drawOfficerArm(0.0140f, shoulderY, 1.45f, 1.75f + wave);
            drawOfficerArm(-0.0140f, shoulderY, -1.45f, -1.75f + wave);
        } else if (trafficState == 1) {                                // Attention: both arms up
            drawOfficerArm(0.0140f, shoulderY, 2.70f, 3.00f);
            drawOfficerArm(-0.0140f, shoulderY, -2.70f, -3.00f);
        } else {                                                       // Vehicles stop, people walk
            drawOfficerArm(-0.0140f, shoulderY, -1.55f, -3.10f);
            drawOfficerArm(0.0140f, shoulderY, 0.45f, 1.30f + wave);
        }
        glPopMatrix();
    }

    // Officer beside the stopped car
    void drawPoliceWork() {
        if (chasePhase == 3 || chasePhase == 5) drawWalkingOfficer(carOfficer);
        if (chasePhase == 4) {
            Person p = carOfficer;
            p.phase = 0.0f;
            drawIndoorPerson(p, BACK_VIEW, false);
            glPushMatrix();
            glTranslatef(p.x, p.y, 0.0f);
            glScalef(p.scale * X_FIX, p.scale, 1.0f);
            drawPoliceCap(0.120f);
            glPopMatrix();
            // Message over the car
            glColor3f(1.0f, 1.0f, 1.0f);
            drawRect(-0.200f, -0.268f, 0.0f, -0.220f);
            glBegin(GL_TRIANGLES);
            glVertex2f(-0.100f, -0.268f);
            glVertex2f(-0.080f, -0.268f);
            glVertex2f(-0.092f, -0.284f);
            glEnd();
            drawTextLine("FINE 500 TK", -0.100f, -0.254f, 0.00022f, 0.80f, 0.10f, 0.10f);
        }
    }

    // =====================================================================
    //  LINE AND CIRCLE ALGORITHMS (used for the station clock)
    // =====================================================================
    const float PIXEL_X = 2.0f / 1000, PIXEL_Y = 2.0f / 750;    // One pixel in world units

    void plotPixel(float centerX, float centerY, int x, int y) {
        glVertex2f(centerX + x * PIXEL_X, centerY + y * PIXEL_Y);
    }

    // DDA: add a small equal step to x and y every time
    void lineDDA(float cx, float cy, int x1, int y1, int x2, int y2) {
        int dx = x2 - x1, dy = y2 - y1;
        int steps = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        if (steps == 0) steps = 1;
        float x = (float)x1, y = (float)y1;
        glBegin(GL_POINTS);
        for (int i = 0; i <= steps; i++) {
            plotPixel(cx, cy, (int)floor(x + 0.5f), (int)floor(y + 0.5f));
            x += (float)dx / steps;
            y += (float)dy / steps;
        }
        glEnd();
    }

    // Bresenham: only integers, the error decides when to step in y
    void lineBresenham(float cx, float cy, int x1, int y1, int x2, int y2) {
        int dx = abs(x2 - x1), dy = abs(y2 - y1);
        int stepX = x1 < x2 ? 1 : -1, stepY = y1 < y2 ? 1 : -1;
        int error = dx - dy;
        glBegin(GL_POINTS);
        while (true) {
            plotPixel(cx, cy, x1, y1);
            if (x1 == x2 && y1 == y2) break;
            int twice = 2 * error;
            if (twice > -dy) { error -= dy; x1 += stepX; }
            if (twice < dx)  { error += dx; y1 += stepY; }
        }
        glEnd();
    }

    // Midpoint circle: calculate 1/8 of the circle, copy it 8 times
    void circleMidpoint(float cx, float cy, int radius) {
        int x = 0, y = radius, p = 1 - radius;
        glBegin(GL_POINTS);
        while (x <= y) {
            plotPixel(cx, cy, x, y);   plotPixel(cx, cy, -x, y);
            plotPixel(cx, cy, x, -y);  plotPixel(cx, cy, -x, -y);
            plotPixel(cx, cy, y, x);   plotPixel(cx, cy, -y, x);
            plotPixel(cx, cy, y, -x);  plotPixel(cx, cy, -y, -x);
            x++;
            if (p < 0) p += 2 * x + 1;
            else { y--; p += 2 * (x - y) + 1; }
        }
        glEnd();
    }

    // Shows the time of the city
    void drawStationClock(float cx, float cy) {
        float hour = 2 * PI * fmod(cityHour, 12.0f) / 12.0f;
        float minute = 2 * PI * fmod(cityHour, 1.0f);

        glColor3f(1.0f, 1.0f, 0.95f);
        glPushMatrix();
        glTranslatef(cx, cy, 0.0f);
        glScalef(X_FIX, 1.0f, 1.0f);
        drawFilledCircle(0.0f, 0.0f, 13 * PIXEL_Y);
        glPopMatrix();

        float size = camZoom * glutGet(GLUT_WINDOW_WIDTH) / 1000.0f;
        glPointSize(size < 1.0f ? 1.0f : ceil(size));
        glColor3f(0.10f, 0.10f, 0.12f);
        circleMidpoint(cx, cy, 13);
        circleMidpoint(cx, cy, 14);
        for (int i = 0; i < 12; i++) {
            float a = 2 * PI * i / 12;
            int x = (int)floor(11 * sin(a) + 0.5f), y = (int)floor(11 * cos(a) + 0.5f);
            lineDDA(cx, cy, x, y, x, y);
        }
        lineBresenham(cx, cy, 0, 0, (int)floor(10 * sin(minute) + 0.5f), (int)floor(10 * cos(minute) + 0.5f));
        glColor3f(0.80f, 0.10f, 0.10f);
        lineDDA(cx, cy, 0, 0, (int)floor(6 * sin(hour) + 0.5f), (int)floor(6 * cos(hour) + 0.5f));
        glPointSize(1.0f);
    }

    // =====================================================================
    //  SKY, SUN, MOON AND BIRDS
    // =====================================================================
    float mix(float day, float night, float k) {
        return day + (night - day) * k;
    }

    // 0 in the day and at night, 1 in the middle (evening and morning)
    float duskAmount() {
        return 1.0f - fabs(2.0f * nightAmount - 1.0f);
    }

    void drawSky() {
        float n = nightAmount, k = duskAmount();
        glBegin(GL_QUADS);
        glColor3f(mix(mix(0.6f, 0.1f, n), 1.0f, k * 0.80f),        // Orange near the ground
                  mix(mix(0.8f, 0.1f, n), 0.52f, k * 0.80f),
                  mix(mix(1.0f, 0.2f, n), 0.28f, k * 0.80f));
        glVertex2f(-1.0f, -0.1f);
        glVertex2f(1.0f, -0.1f);
        glColor3f(mix(mix(0.3f, 0.0f, n), 0.42f, k * 0.55f),       // Purple at the top
                  mix(mix(0.5f, 0.0f, n), 0.28f, k * 0.55f),
                  mix(mix(0.9f, 0.1f, n), 0.50f, k * 0.55f));
        glVertex2f(1.0f, 1.0f);
        glVertex2f(-1.0f, 1.0f);
        glEnd();
    }

    void drawSkyDetails() {
        float t = simClock() / 1000.0f;
        float n = nightAmount;
        if (isRaining) return;
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        for (int i = 0; i < 70 && n > 0.5f; i++) {                 // Stars
            float x = -1.0f + ((i * 73) % 200) / 100.0f;
            float y = 0.60f + ((i * 37) % 80) / 200.0f;
            glColor4f(1.0f, 1.0f, 0.95f, (2 * n - 1) * (0.65f + 0.35f * sin(t * 2.0f + i)));
            drawRoundLight(x, y, 0.0022f + 0.0006f * (i % 3));
        }

        // Sun goes down behind the pink building, moon comes up on the other side
        float sunY = 0.800f - 0.32f * n;
        if (n < 0.95f) {
            glColor4f(1.0f, 0.85f, 0.35f, 0.22f);
            drawRoundLight(-0.70f, sunY, 0.075f);
            glColor4f(1.0f, mix(0.90f, 0.50f, n), mix(0.35f, 0.15f, n), 1.0f);
            drawRoundLight(-0.70f, sunY, 0.050f);
        }
        float moonY = 0.905f - 0.25f * (1.0f - n);
        if (n > 0.2f) {
            glColor4f(0.96f, 0.95f, 0.85f, n);
            drawRoundLight(0.20f, moonY, 0.050f);
            glColor4f(0.86f, 0.85f, 0.75f, n);
            drawRoundLight(0.190f, moonY + 0.013f, 0.010f);
            drawRoundLight(0.212f, moonY - 0.012f, 0.007f);
        }

        // Clouds
        for (int i = 0; i < 4 && n < 0.9f; i++) {
            float x = fmod(i * 0.65f + t * 0.012f, 2.6f) - 1.3f;
            float y = 0.87f + 0.04f * (i % 2);
            glColor3f(mix(1.0f, 0.12f, n), mix(1.0f, 0.12f, n), mix(1.0f, 0.22f, n));
            drawRoundLight(x - 0.045f, y, 0.026f);
            drawRoundLight(x, y + 0.012f, 0.038f);
            drawRoundLight(x + 0.045f, y, 0.028f);
            drawRect(x - 0.045f, y - 0.026f, x + 0.045f, y);
        }
        glDisable(GL_BLEND);

        // Birds
        if (n < 0.7f) {
            glColor3f(0.12f, 0.12f, 0.16f);
            glLineWidth(1.6f);
            for (int i = 0; i < 6; i++) {
                float x = fmod(t * 0.07f + 0.5f, 3.4f) - 1.5f - fabs(i - 2.0f) * 0.035f;
                float y = 0.845f + (i - 2) * 0.017f + 0.008f * sin(t + i);
                float wing = 0.011f * sin(t * 9.0f + i * 1.3f);
                glBegin(GL_LINE_STRIP);
                glVertex2f(x - 0.013f, y + wing);
                glVertex2f(x, y);
                glVertex2f(x + 0.013f, y + wing);
                glEnd();
            }
            glLineWidth(1.0f);
        }
    }

    // =====================================================================
    //  BUILDINGS (one struct + one loop)
    // =====================================================================
    struct Building {
        float x1, x2, top;
        float color[3];
        float windowX, stepX, windowW, stepY, windowH;
        bool yellowLight;
    };

    const Building buildings[7] = {
        { -0.98f, -0.80f, 0.80f, {0.7f,0.8f,0.9f}, -0.95f, 0.05f, 0.03f, 0.11f, 0.06f, false },
        { -0.80f, -0.60f, 0.60f, {0.9f,0.7f,0.8f}, -0.77f, 0.05f, 0.03f, 0.08f, 0.04f, true  },
        { -0.60f, -0.40f, 0.80f, {0.7f,0.9f,0.8f}, -0.57f, 0.05f, 0.03f, 0.11f, 0.06f, false },
        { -0.40f, -0.10f, 0.70f, {0.8f,0.7f,0.9f}, -0.37f, 0.05f, 0.03f, 0.09f, 0.05f, false },
        { -0.20f,  0.10f, 0.90f, {0.9f,0.8f,0.7f}, -0.17f, 0.08f, 0.05f, 0.13f, 0.08f, false },
        {  0.10f,  0.30f, 0.80f, {0.7f,0.9f,0.9f},  0.13f, 0.05f, 0.03f, 0.11f, 0.06f, false },
        {  0.30f,  0.50f, 0.90f, {0.9f,0.9f,0.7f},  0.33f, 0.05f, 0.03f, 0.13f, 0.08f, true  }
    };

    void drawBuildings() {
        for (int i = 0; i < 7; i++) {
            const Building& b = buildings[i];
            glColor3f(b.color[0], b.color[1], b.color[2]);
            drawRect(b.x1, 0.05f, b.x2, b.top);
            glColor3f(0.3f, 0.3f, 0.3f);
            drawRect(b.x1 + 0.02f, b.top, b.x2 - 0.02f, b.top + 0.02f);
            if (b.yellowLight) drawBuildingWindows(b.windowX, b.stepX, b.windowW, b.stepY, b.windowH, 1.0f, 0.8f, 0.4f);
            else drawBuildingWindows(b.windowX, b.stepX, b.windowW, b.stepY, b.windowH, 1.0f, 0.55f, 0.0f);
            if (i == 3) drawBillboard();
        }
    }

    // =====================================================================
    //  METRO BRIDGE, WALKWAY AND ROAD
    // =====================================================================
    void drawBridge() {
        glColor3f(0.65f, 0.65f, 0.68f);
        drawRect(-1.0f, 0.45f, 1.0f, 0.55f);
        const float pillar[4] = { -0.76f, -0.16f, 0.45f, 0.92f };
        for (int i = 0; i < 4; i++) {
            float x = pillar[i];
            glColor3f(0.4f, 0.4f, 0.4f);
            drawRect(x, -0.10f, x + 0.01f, 0.45f);
            glColor3f(0.5f, 0.5f, 0.5f);
            drawRect(x + 0.01f, -0.10f, x + 0.02f, 0.45f);
            glColor3f(0.6f, 0.6f, 0.6f);
            drawRect(x + 0.02f, -0.10f, x + 0.03f, 0.45f);
        }
    }

    void drawWalkways() {
        glColor3f(0.85f, 0.82f, 0.78f);                            // Wall behind the walkway
        drawRect(-1.0f, -0.10f, 1.0f, 0.05f);
        glColor3f(0.78f, 0.75f, 0.70f);
        for (int i = 0; i < 7; i++) drawRect(-1.0f, -0.082f + i * 0.02f, 1.0f, -0.080f + i * 0.02f);
        glColor3f(0.7f, 0.7f, 0.7f);
        for (int i = 0; i < 20; i++) drawRect(-0.95f + i * 0.1f, -0.10f, -0.945f + i * 0.1f, 0.05f);
        glColor3f(0.6f, 0.6f, 0.6f);
        drawRect(-1.0f, 0.04f, 1.0f, 0.05f);

        glColor3f(0.9f, 0.9f, 0.85f);                              // Upper and lower walkway
        drawRect(-1.0f, -0.18f, 1.0f, -0.10f);
        drawRect(-1.0f, -1.0f, 1.0f, -0.92f);
        glColor3f(0.75f, 0.75f, 0.70f);
        for (int i = 0; i < 20; i++) drawRect(-0.95f + i * 0.1f, -1.0f, -0.947f + i * 0.1f, -0.93f);
        glColor3f(0.2f, 0.2f, 0.2f);
        drawRect(-1.0f, -0.19f, 1.0f, -0.18f);
        drawRect(-1.0f, -0.93f, 1.0f, -0.92f);
    }

    // Long soft light on the wet road under a lamp
    void drawLightStreak(float x, float top, float bottom, float r, float g, float b, float alpha) {
        glBegin(GL_QUADS);
        glColor4f(r, g, b, alpha);
        glVertex2f(x - 0.010f, top);
        glVertex2f(x + 0.010f, top);
        glColor4f(r, g, b, 0.0f);
        glVertex2f(x + 0.016f, bottom);
        glVertex2f(x - 0.016f, bottom);
        glEnd();
    }

    // Wet road: draw the vehicles upside down, then cover them with transparent road colour
    void drawReflections() {
        if (wetness < 0.02f) return;
        float cover = 1.0f - 0.38f * wetness;

        clipTo(-1.0f, -0.50f, 1.0f, -0.19f);
        drawLane(0, true);
        drawSpecialVehicles(true);
        drawLane(1, true);
        glDisable(GL_SCISSOR_TEST);
        drawTransparentRect(-1.0f, -0.50f, 1.0f, -0.19f, 0.34f, 0.35f, 0.38f, cover);

        clipTo(-1.0f, -0.92f, 1.0f, -0.62f);
        drawLowerRoad(true);
        glDisable(GL_SCISSOR_TEST);
        drawTransparentRect(-1.0f, -0.92f, 1.0f, -0.62f, 0.34f, 0.35f, 0.38f, cover);

        // Traffic light colour on the road
        const float light[3][3] = { {0.1f,1.0f,0.2f}, {1.0f,0.85f,0.1f}, {1.0f,0.1f,0.1f} };
        const float* c = light[trafficState];
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        drawLightStreak(0.70f, -0.20f, -0.42f, c[0], c[1], c[2], 0.45f * wetness);
        drawLightStreak(0.70f, -0.63f, -0.86f, c[0], c[1], c[2], 0.45f * wetness);
        glDisable(GL_BLEND);
    }

    void drawRoads() {
        glColor3f(0.4f, 0.4f, 0.4f);
        drawRect(-1.0f, -0.50f, 1.0f, -0.19f);
        drawRect(-1.0f, -0.92f, 1.0f, -0.60f);
        drawReflections();

        glColor3f(0.2f, 0.8f, 0.3f);                               // Green divider
        drawRect(-1.0f, -0.60f, 1.0f, -0.50f);
        glColor3f(0.75f, 0.73f, 0.68f);                            // Path for people
        drawRect(0.60f, -0.60f, 0.80f, -0.50f);
        glColor3f(0.3f, 0.3f, 0.3f);
        drawRect(-1.0f, -0.62f, 1.0f, -0.60f);

        glColor3f(1.0f, 1.0f, 1.0f);                               // White lines
        drawRect(-1.0f, -0.22f, 1.0f, -0.20f);
        drawRect(-1.0f, -0.49f, 1.0f, -0.48f);
        drawRect(-1.0f, -0.63f, 1.0f, -0.62f);
        drawRect(-1.0f, -0.91f, 1.0f, -0.90f);
        glColor3f(1.0f, 0.9f, 0.2f);                               // Yellow lines
        drawRect(-1.0f, -0.36f, 1.0f, -0.34f);
        drawRect(-1.0f, -0.775f, 1.0f, -0.755f);

        glColor3f(1.0f, 1.0f, 1.0f);                               // Zebra crossings
        for (int i = 0; i < 5; i++) {
            drawRect(0.60f, -0.25f - i * 0.05f, 0.80f, -0.22f - i * 0.05f);
            drawRect(0.60f, -0.68f - i * 0.05f, 0.80f, -0.65f - i * 0.05f);
        }
        drawRect(0.587f, -0.48f, 0.592f, -0.22f);                  // Stop lines
        drawRect(0.808f, -0.90f, 0.813f, -0.63f);
    }

    // =====================================================================
    //  THINGS BESIDE THE ROAD
    // =====================================================================
    // Street lamp with two arms. The arms end at x - 0.1 and x + 0.1
    void drawStreetLamp(float x) {
        glColor3f(0.4f, 0.4f, 0.4f);
        drawRect(x, -0.55f, x + 0.01f, -0.30f);
        glColor3f(0.3f, 0.3f, 0.3f);
        drawRect(x - 0.01f, -0.30f, x + 0.02f, -0.29f);
        glColor3f(0.5f, 0.5f, 0.5f);
        drawRect(x - 0.10f, -0.32f, x + 0.10f, -0.31f);
        for (int side = -1; side <= 1; side += 2) {
            float lamp = x + side * 0.10f;
            glColor3f(0.2f, 0.2f, 0.2f);
            drawRect(lamp - 0.01f, -0.34f, lamp + 0.01f, -0.30f);
            glColor3f(1.0f, 1.0f, 0.8f);
            drawRect(lamp - 0.005f, -0.33f, lamp + 0.005f, -0.31f);
        }
    }

    const float LAMP_X[5] = { -0.85f, -0.45f, 0.05f, 0.55f, 0.80f };

    // Tree that moves in the wind, more when it rains
    void drawTree(float x, float bottom, float size) {
        float t = simClock() / 1000.0f;
        float wind = (isRaining ? 0.010f : 0.004f) * size * sin(t * (isRaining ? 3.2f : 1.4f) + x * 9.0f);
        glColor3f(0.42f, 0.28f, 0.16f);
        drawQuad(x - 0.006f * size, bottom, x + 0.006f * size, bottom,
                 x + 0.004f * size + wind, bottom + 0.075f * size, x - 0.004f * size + wind, bottom + 0.075f * size);
        const float leaf[6][3] = { {-0.024f,0.075f,0.026f}, {0.024f,0.075f,0.026f}, {0.0f,0.070f,0.028f},
                                   {-0.014f,0.100f,0.027f}, {0.015f,0.100f,0.026f}, {0.0f,0.118f,0.022f} };
        for (int i = 0; i < 6; i++) {
            float k = 0.42f + 0.05f * i;
            glColor3f(0.10f + 0.02f * i, k, 0.16f);
            drawRoundLight(x + leaf[i][0] * size + wind * (1.0f + leaf[i][1] * 6.0f), bottom + leaf[i][1] * size, leaf[i][2] * size);
        }
    }

    void drawGarden() {
        for (int i = 0; i < 36; i++) {                             // Flowers
            float x = -0.98f + i * 0.055f;
            if (x > 0.58f && x < 0.83f) continue;
            float y = -0.585f + 0.018f * (i % 3);
            glColor3f(0.10f, 0.50f, 0.18f);
            drawRect(x - 0.001f, y - 0.010f, x + 0.001f, y);
            if (i % 3 == 0) glColor3f(1.0f, 0.35f, 0.45f);
            else if (i % 3 == 1) glColor3f(1.0f, 0.90f, 0.30f);
            else glColor3f(1.0f, 1.0f, 1.0f);
            drawRoundLight(x, y, 0.006f);
        }
        drawTree(-0.65f, -0.555f, 1.0f);
        drawTree(-0.22f, -0.550f, 1.1f);
        drawTree(0.30f, -0.555f, 1.0f);
        drawTree(0.93f, -0.550f, 1.0f);
    }

    void drawBusStop() {
        drawTransparentRect(-0.970f, -0.130f, -0.810f, 0.030f, 0.60f, 0.80f, 0.90f, 0.55f);
        glColor3f(0.25f, 0.30f, 0.35f);
        drawRect(-0.972f, -0.135f, -0.967f, 0.035f);
        drawRect(-0.813f, -0.135f, -0.808f, 0.035f);
        glColor3f(0.10f, 0.35f, 0.65f);
        drawRect(-0.985f, 0.030f, -0.795f, 0.068f);
        drawTextLine("BUS STOP", -0.89f, 0.040f, 0.00020f, 1.0f, 1.0f, 1.0f);
        glColor3f(0.50f, 0.32f, 0.18f);                            // Bench
        drawRect(-0.955f, -0.100f, -0.825f, -0.090f);
        drawRect(-0.945f, -0.135f, -0.940f, -0.100f);
        drawRect(-0.840f, -0.135f, -0.835f, -0.100f);
    }

    // Small tea shop on the lower walkway
    void drawTeaStall(float x, float bottom) {
        glColor3f(0.35f, 0.24f, 0.15f);                            // Posts and back
        drawRect(x - 0.085f, bottom, x - 0.080f, bottom + 0.170f);
        drawRect(x + 0.080f, bottom, x + 0.085f, bottom + 0.170f);
        drawTransparentRect(x - 0.080f, bottom + 0.05f, x + 0.080f, bottom + 0.165f, 0.45f, 0.32f, 0.20f, 0.92f);

        Person seller = { x + 0.030f, bottom + 0.018f, 0.001f, 1.0f, simClock() * 0.003f,
                          {0.90f,0.90f,0.85f}, {0.3f,0.3f,0.3f}, {0,0,0}, false };
        drawIndoorPerson(seller, FRONT_VIEW, true);

        for (int i = 0; i < 4; i++) {                              // Hanging chips packets
            glColor3f(i % 2 ? 0.95f : 0.20f, 0.35f + 0.15f * i, i % 2 ? 0.15f : 0.70f);
            drawRect(x - 0.074f + i * 0.018f, bottom + 0.128f, x - 0.062f + i * 0.018f, bottom + 0.152f);
        }
        glColor3f(0.55f, 0.36f, 0.20f);                            // Counter
        drawRect(x - 0.088f, bottom, x + 0.088f, bottom + 0.055f);
        glColor3f(0.70f, 0.48f, 0.28f);
        drawRect(x - 0.092f, bottom + 0.052f, x + 0.092f, bottom + 0.060f);
        drawTextLine("CHA - 10 TK", x, bottom + 0.018f, 0.00020f, 1.0f, 0.92f, 0.60f);
        glColor3f(0.72f, 0.74f, 0.78f);                            // Kettle
        drawRect(x - 0.052f, bottom + 0.060f, x - 0.030f, bottom + 0.080f);
        drawQuad(x - 0.030f, bottom + 0.066f, x - 0.020f, bottom + 0.078f, x - 0.022f, bottom + 0.081f, x - 0.030f, bottom + 0.074f);
        drawSteam(x - 0.040f, bottom + 0.082f, 0.030f);
        for (int i = 0; i < 3; i++) {                              // Tea glasses
            glColor3f(0.75f, 0.38f, 0.15f);
            drawRect(x - 0.010f + i * 0.012f, bottom + 0.060f, x - 0.004f + i * 0.012f, bottom + 0.070f);
        }
        for (int i = 0; i < 10; i++) {                             // Striped roof
            if (i % 2) glColor3f(0.15f, 0.40f, 0.70f);
            else glColor3f(0.95f, 0.80f, 0.25f);
            drawRect(x - 0.105f + i * 0.021f, bottom + 0.162f, x - 0.084f + i * 0.021f, bottom + 0.190f);
        }
    }

    // Person with a hot glass of tea in the left hand
    void drawTeaDrinker(const TeaPerson& t, int number) {
        const Person& p = t.p;
        float time = simClock() / 1000.0f;
        bool drinking = t.state == T_DRINK && sin(time * 1.4f + number * 1.9f) > 0.55f;

        hideLeftArm = true;
        drawPersonFront(p, false, false);
        hideLeftArm = false;

        glPushMatrix();
        glTranslatef(p.x, p.y, 0.0f);
        glScalef(p.scale * X_FIX, p.scale, 1.0f);
        float x = -0.0135f, y = 0.100f;
        glColor3f(p.shirt[0] * 0.85f, p.shirt[1] * 0.85f, p.shirt[2] * 0.85f);
        drawLimb(x, y, 0.019f, drinking ? -0.65f : -0.25f, 0.008f);
        glColor3f(0.80f, 0.58f, 0.42f);
        drawLimb(x, y, 0.018f, drinking ? 2.55f : 1.75f, 0.007f);
        glColor3f(0.78f, 0.40f, 0.15f);                          // Glass of tea
        drawRect(x - 0.0045f, y, x + 0.0045f, y + 0.011f);
        glColor3f(0.90f, 0.95f, 1.0f);
        drawRect(x - 0.0045f, y + 0.011f, x + 0.0045f, y + 0.014f);
        glPopMatrix();
        if (!drinking) drawSteam(p.x + x * p.scale * X_FIX, p.y + (y + 0.015f) * p.scale, 0.020f);
    }

    void drawTeaPeople() {
        for (int i = 0; i < TEA_COUNT; i++) {
            const TeaPerson& t = teaPeople[i];
            if (t.state == T_DRINK) drawTeaDrinker(t, i);
            else if (t.state == T_ORDER) {
                drawPersonFront(t.p, true, false);
                glColor3f(1.0f, 1.0f, 1.0f);                     // "One tea please"
                drawRect(t.p.x - 0.052f, -0.800f, t.p.x + 0.060f, -0.758f);
                glBegin(GL_TRIANGLES);
                glVertex2f(t.p.x - 0.004f, -0.800f);
                glVertex2f(t.p.x + 0.012f, -0.800f);
                glVertex2f(t.p.x + 0.002f, -0.814f);
                glEnd();
                drawTextLine("1 CHA!", t.p.x + 0.004f, -0.790f, 0.00020f, 0.55f, 0.25f, 0.08f);
            }
            else drawPerson(t.p);
        }
    }

    void drawSchoolStop() {
        glColor3f(0.35f, 0.35f, 0.38f);
        drawRect(0.393f, -0.945f, 0.398f, -0.800f);
        glColor3f(0.98f, 0.78f, 0.12f);
        drawRect(0.331f, -0.822f, 0.460f, -0.776f);
        glColor3f(0.10f, 0.10f, 0.12f);
        drawRect(0.331f, -0.779f, 0.460f, -0.776f);
        drawTextLine("SCHOOL", 0.3955f, -0.809f, 0.00020f, 0.10f, 0.10f, 0.12f);
    }

    // Dog walks from one side to the other
    float dogX = -0.60f, dogSpeed = 0.0017f;

    void updateDog() {
        dogX += dogSpeed;
        if (dogX > 0.50f || dogX < -0.70f) dogSpeed = -dogSpeed;
    }

    void drawDog() {
        float a = dogX * 260.0f;
        float t = simClock() / 1000.0f;
        glPushMatrix();
        glTranslatef(dogX, -0.985f, 0.0f);
        glScalef(dogSpeed > 0 ? X_FIX : -X_FIX, 1.0f, 1.0f);
        glColor3f(0.62f, 0.42f, 0.22f);
        for (int i = 0; i < 4; i++) {
            float x = i < 2 ? -0.018f : 0.016f;
            float y = 0.026f;
            drawLimb(x, y, 0.024f, 0.45f * sin(a + i * PI), 0.006f);
        }
        drawRect(-0.022f, 0.022f, 0.022f, 0.040f);
        drawFilledCircle(-0.021f, 0.031f, 0.009f);
        drawFilledCircle(0.022f, 0.032f, 0.010f);
        drawFilledCircle(0.032f, 0.047f, 0.010f);
        drawRect(0.036f, 0.041f, 0.048f, 0.049f);
        glColor3f(0.38f, 0.24f, 0.12f);
        drawQuad(0.024f, 0.050f, 0.030f, 0.056f, 0.026f, 0.042f, 0.022f, 0.042f);
        drawRoundLight(0.048f, 0.047f, 0.003f);
        float x = -0.026f, y = 0.036f;                             // Moving tail
        drawLimb(x, y, 0.022f, -2.5f + 0.35f * sin(t * 12.0f), 0.005f);
        glPopMatrix();
    }

    // =====================================================================
    //  NIGHT LIGHTS
    // =====================================================================
    // Light that gets weaker with distance
    void drawBeam(float x, float y, float length, float height, float alpha) {
        glBegin(GL_QUADS);
        glColor4f(1.0f, 0.95f, 0.70f, alpha);
        glVertex2f(x, y - 0.004f);
        glVertex2f(x, y + 0.004f);
        glColor4f(1.0f, 0.95f, 0.70f, 0.0f);
        glVertex2f(x + length, y + height * 0.25f);
        glVertex2f(x + length, y - height);
        glEnd();
    }

    void drawShopLight(float x1, float x2, float alpha) {
        glBegin(GL_QUADS);
        glColor4f(1.0f, 0.77f, 0.45f, alpha);
        glVertex2f(x1, -0.10f);
        glVertex2f(x2, -0.10f);
        glColor4f(1.0f, 0.77f, 0.45f, 0.0f);
        glVertex2f(x2 + 0.04f, -0.18f);
        glVertex2f(x1 - 0.04f, -0.18f);
        glEnd();
    }

    void drawNightLights() {
        float dusk = duskAmount();
        if (dusk > 0.0f && !isRaining) drawOverlay(-1.0f, 1.0f, 0.45f, 0.15f, 0.13f * dusk);   // Evening colour
        drawOverlay(-1.0f, 0.02f, 0.03f, 0.12f, 0.34f * nightAmount);

        float k = (nightAmount - 0.35f) / 0.4f;                    // Lamps switch on slowly
        if (k <= 0.0f) return;
        if (k > 1.0f) k = 1.0f;

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);                         // Add light
        for (int i = 0; i < 5; i++) {
            for (int side = -1; side <= 1; side += 2) {
                float x = LAMP_X[i] + side * 0.10f;
                glBegin(GL_QUADS);
                glColor4f(1.0f, 0.90f, 0.60f, 0.34f * k);
                glVertex2f(x - 0.006f, -0.33f);
                glVertex2f(x + 0.006f, -0.33f);
                glColor4f(1.0f, 0.90f, 0.60f, 0.03f * k);
                glVertex2f(x + 0.085f, -0.50f);
                glVertex2f(x - 0.085f, -0.50f);
                glEnd();
                glColor4f(1.0f, 0.90f, 0.60f, 0.25f * k);
                drawRoundLight(x, -0.32f, 0.022f);
                drawLightStreak(x, -0.64f, -0.88f, 1.0f, 0.85f, 0.50f, 0.22f * k * wetness);
            }
        }
        for (int i = 0; i < VEHICLE_COUNT; i++) {
            const Vehicle& v = vehicles[i];
            if (!v.active || v.type == RICKSHAW) continue;
            float dir = directionOf(v);
            drawBeam(v.x + dir * HALF_LENGTH[v.type], v.y + 0.040f, dir * 0.20f, 0.05f, 0.50f * k);
        }
        drawShopLight(-0.185f, 0.135f, 0.30f * k);
        drawShopLight(-0.785f, -0.455f, 0.30f * k);
        drawShopLight(0.57f, 0.83f, 0.28f * k);
        glColor4f(1.0f, 0.70f, 0.35f, 0.18f * k);
        drawRect(-0.185f, -0.075f, 0.135f, 0.040f);
        drawRect(-0.785f, -0.075f, -0.455f, 0.030f);
        glColor4f(1.0f, 0.75f, 0.35f, 0.16f * k);                  // Tea shop lamp
        drawRect(-0.965f, -0.885f, -0.805f, -0.780f);
        glDisable(GL_BLEND);

        drawBillboard();                                           // The screen stays bright
    }

    // The two shops
    void drawStores() {
        // ------ Store1 (McDonald's) ------
        glColor3f(0.6f, 0.6f, 0.6f); // Medium gray base
        glBegin(GL_QUADS);
        glVertex2f(-0.80f, -0.10f);
        glVertex2f(-0.30f, -0.10f);
        glVertex2f(-0.30f,  0.20f);
        glVertex2f(-0.80f,  0.20f);
        glEnd();

        // Store1 red panel - Bright McDonald's red
        glColor3f(0.9f, 0.1f, 0.1f);
        glBegin(GL_QUADS);
        glVertex2f(-0.50f, 0.05f);
        glVertex2f(-0.30f, 0.05f);
        glVertex2f(-0.30f, 0.25f);
        glVertex2f(-0.50f, 0.25f);
        glEnd();

        // McDonald's logo - Golden yellow
        glColor3f(1.0f, 0.8f, 0.2f);
        glLineWidth(4.0f);
        glBegin(GL_LINE_STRIP);
        glVertex2f(-0.47f,0.08f);
        glVertex2f(-0.44f, 0.17f);
        glVertex2f(-0.43f, 0.17f);
        glVertex2f(-0.40f, 0.11f);
        glVertex2f(-0.38f, 0.17f);
        glVertex2f(-0.37f, 0.17f);
        glVertex2f(-0.33f, 0.08f);
        glEnd();
        glLineWidth(1.0f);

        // Store1 gray top line
        glColor3f(0.8f, 0.8f, 0.8f);
        glBegin(GL_QUADS);
        glVertex2f(-0.81f, 0.05f);
        glVertex2f(-0.50f, 0.05f);
        glVertex2f(-0.50f, 0.07f);
        glVertex2f(-0.81f, 0.07f);
        glEnd();

        drawBurgerShop();

        // McDonald's Text - White text
        glColor3f(1.0f, 1.0f, 1.0f);
        glPushMatrix();
        glTranslatef(-0.80f, 0.12f, 0.0f);
        glScalef(0.00045f, 0.00045f, 0.00045f);
        glLineWidth(2.7f);
        const char* text1 = "McDonald's";
        for (int i = 0; text1[i] != '\0'; i++) {
            glutStrokeCharacter(GLUT_STROKE_ROMAN, text1[i]);
        }
        glPopMatrix();

        // ------ Store2 (Starbucks) ------
        glColor3f(0.6f, 0.6f, 0.6f); // Medium gray base
        glBegin(GL_QUADS);
        glVertex2f(-0.20f, -0.10f);
        glVertex2f( 0.30f, -0.10f);
        glVertex2f( 0.30f,  0.20f);
        glVertex2f(-0.20f,  0.20f);
        glEnd();

        drawCoffeeShop();

        // Store2 green panel - Starbucks green
        glColor3f(0.0f, 0.5f, 0.2f);
        glBegin(GL_QUADS);
        glVertex2f(0.12f, 0.05f);
        glVertex2f(0.30f, 0.05f);
        glVertex2f(0.30f, 0.25f);
        glVertex2f(0.12f, 0.25f);
        glEnd();

        // Starbucks Text - White text
        glColor3f(1.0f, 1.0f, 1.0f);
        glPushMatrix();
        glTranslatef(-0.18f, 0.12f, 0.0f);
        glScalef(0.00045f, 0.00045f, 0.00045f);
        glLineWidth(2.7f);
        const char* text2 = "Starbucks Coffee";
        for (int i = 0; text2[i] != '\0'; i++) {
            glutStrokeCharacter(GLUT_STROKE_ROMAN, text2[i]);
        }
        glPopMatrix();
    }

    // =====================================================================
    //  TEXT AND HELP ON THE SCREEN (not moved by the camera)
    // =====================================================================
    bool showHelp = false;

    void drawHudText(const char* text, float x, float y) {
        glRasterPos2f(x, y);
        for (int i = 0; text[i] != '\0'; i++) glutBitmapCharacter(GLUT_BITMAP_HELVETICA_12, text[i]);
    }

    void drawHud() {
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluOrtho2D(-1.0, 1.0, -1.0, 1.0);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        drawButtons();

        char line[80];
        float y = 0.845f;
        if (paused || simSpeed != 1.0f) {
            glColor3f(0.12f, 0.13f, 0.16f);
            drawRect(-0.982f, y - 0.020f, -0.70f, y + 0.032f);
            glColor3f(1.0f, 0.9f, 0.3f);
            if (paused) sprintf(line, "PAUSED (Space)");
            else sprintf(line, "Speed: %.1fx", simSpeed);
            drawHudText(line, -0.965f, y - 0.004f);
        }
        // Time of the city
        int h = (int)cityHour, m = (int)((cityHour - h) * 60.0f);
        const char* part = "NIGHT";
        if (isTime(5.5f, 11.0f)) part = "MORNING";
        else if (isTime(11.0f, 14.0f)) part = "NOON";
        else if (isTime(14.0f, 17.5f)) part = "AFTERNOON";
        else if (isTime(17.5f, 19.0f)) part = "EVENING";
        sprintf(line, "%02d:%02d %s  %s", h % 12 == 0 ? 12 : h % 12, m, h < 12 ? "AM" : "PM", part);
        glColor3f(0.12f, 0.13f, 0.16f);
        drawRect(0.480f, 0.935f, 0.820f, 0.985f);
        glColor3f(1.0f, 0.9f, 0.4f);
        drawHudText(line, 0.500f, 0.950f);

        if (showHelp) {
            const char* help[12] = {
                "KEYS   (K = close)",
                "N / D : night / day          T : stop / start the clock",
                "5 6 7 8 : morning, noon, afternoon, night",
                "R : rain          M : sound          H : horn",
                "1 2 3 4 : red, yellow, green, auto light",
                "E : call the ambulance now",
                "C : police catches a fast car now",
                "Z / X : zoom in / out          0 : normal view",
                "Arrow keys : move the camera (when zoomed)",
                "+ / - : faster / slower",
                "Space : pause",
                "ESC : exit"
            };
            drawTransparentRect(-0.55f, -0.36f, 0.55f, 0.52f, 0.05f, 0.06f, 0.10f, 0.88f);
            for (int i = 0; i < 12; i++) {
                if (i == 0) glColor3f(1.0f, 0.85f, 0.30f);
                else glColor3f(1.0f, 1.0f, 1.0f);
                drawHudText(help[i], -0.49f, 0.44f - i * 0.066f);
            }
        } else {
            glColor3f(0.12f, 0.13f, 0.16f);
            drawRect(0.835f, 0.935f, 0.985f, 0.985f);
            glColor3f(1.0f, 1.0f, 1.0f);
            drawHudText("K = help", 0.855f, 0.950f);
        }
    }

    // =====================================================================
    //  UPDATE
    // =====================================================================
    int frameCount = 0;

    // One step of the whole city (16 milliseconds)
    void simulationStep() {
        simTime += 16.0;

        // Day and night change slowly
        // City clock: one hour is 6 seconds in the day and 3 seconds at night
        if (clockRuns) {
            cityHour += 0.016f / (isNight ? 3.0f : 6.0f);
            if (cityHour >= 24.0f) {     // New day
                cityHour -= 24.0f;
                morningTripDone = afternoonTripDone = false;
            }
        }
        nightTarget = (cityHour < 5.5f || cityHour > 18.2f) ? 1.0f : 0.0f;
        float change = 0.004f;
        if (quickChange > 0) { quickChange--; change = 0.014f; }
        if (nightAmount < nightTarget) nightAmount = minimum(nightTarget, nightAmount + change);
        if (nightAmount > nightTarget) nightAmount -= minimum(nightAmount - nightTarget, change);
        isNight = nightAmount > 0.5f;

        // Road gets wet in rain and dries slowly
        if (isRaining && wetness < 1.0f) wetness += 0.006f;
        if (!isRaining && wetness > 0.0f) wetness -= 0.002f;
        if (wetness < 0.0f) wetness = 0.0f;

        updateTrain();
        updateTrafficLight();

        // Ambulance and police come by themselves, every 45 seconds
        frameCount++;
        if (frameCount % 2800 == 700) ambulanceWanted = true;
        if (frameCount % 2800 == 1900) chaseWanted = true;
        updateEmergency();
        updateSchoolBusStart();
        updateVehicles();
        updateBusKids();
        updateWalkKids();
        updateTeaPeople();
        updateBusRiders();
        updatePeople();
        updateCrossers();
        updateRiders();
        updateShop(customers, CUSTOMER_COUNT, SHOP_DOOR, shopDoor);
        updateShop(guests, GUEST_COUNT, BURGER_DOOR, burgerDoor);
        updateDog();
        updateRain();

        airplanePosition += airplaneSpeed;
        if (airplanePosition > 2.0f) airplanePosition = -1.5f;
    }

    void updateCamera() {
        float step = 0.02f / camZoom;
        if (arrowKey[0]) camX -= step;
        if (arrowKey[1]) camX += step;
        if (arrowKey[2]) camY += step;
        if (arrowKey[3]) camY -= step;
        float edge = 1.0f - 1.0f / camZoom;                        // Never look outside the city
        if (camX > edge) camX = edge;
        if (camX < -edge) camX = -edge;
        if (camY > edge) camY = edge;
        if (camY < -edge) camY = -edge;
    }

    void update(int value) {
        static int lastTime = glutGet(GLUT_ELAPSED_TIME);
        static float waiting = 0.0f;                               // Time not simulated yet
        int now = glutGet(GLUT_ELAPSED_TIME);
        int passed = now - lastTime;
        lastTime = now;
        if (passed > 100) passed = 100;

        if (!paused) {
            waiting += passed * simSpeed;
            while (waiting >= 16.0f) {
                simulationStep();
                waiting -= 16.0f;
            }
        }
        updateCamera();
        glutPostRedisplay(); // Redraw the scene
        glutTimerFunc(16, update, 0); // Call this function every 16ms (60 FPS)
    }

    // =====================================================================
    //  KEYBOARD
    // =====================================================================
    void keyboard(unsigned char key, int x, int y) {
        switch (key) {
            case 27: exit(0); break;                               // ESC
            case 'n': case 'N': case '8': setHour(20.0f); cout << "Night Mood" << endl; break;
            case 'd': case 'D':
                setHour(11.0f);
                setRain(false);                                    // Normal day: no rain
                cout << "Day Mood" << endl;
                break;
            case '5': setHour(6.2f); break;                        // Morning: school time
            case '6': setHour(12.0f); break;                       // Noon
            case '7': setHour(13.9f); break;                       // Afternoon: school is over
            case 't': case 'T': clockRuns = !clockRuns; break;
            case 'r': case 'R': setRain(!isRaining); break;
            case 'm': case 'M':
                soundOn = !soundOn;
                refreshLoopSounds();
                if (!soundOn) {
                    stopSound(trainSound);
                    stopSound(thunderSound);
                    stopSound(hornSound);
                    stopSound(bellSound);
                    stopSound(sirenSound);
                    stopSound(whistleSound);
                } else if (vehicles[AMBULANCE_ID].active || chasePhase == 1) {
                    playSound(sirenSound);
                }
                break;
            case 'h': case 'H': playSound(hornSound); break;
            case '1': pressTrafficButton(0); break;                // Red
            case '2': pressTrafficButton(1); break;                // Yellow
            case '3': pressTrafficButton(2); break;                // Green
            case '4': pressTrafficButton(3); break;                // Automatic
            case 'e': case 'E': ambulanceWanted = true; break;
            case 'c': case 'C': chaseWanted = true; break;
            case 'k': case 'K': showHelp = !showHelp; break;
            case ' ': paused = !paused; break;
            case '+': case '=': if (simSpeed < 4.0f) simSpeed *= 2.0f; break;
            case '-': case '_': if (simSpeed > 0.5f) simSpeed /= 2.0f; break;
            case 'z': case 'Z': if (camZoom < 4.0f) camZoom *= 1.25f; break;
            case 'x': case 'X': camZoom /= 1.25f; if (camZoom < 1.01f) camZoom = 1.0f; break;
            case '0': camZoom = 1.0f; camX = camY = 0.0f; break;
        }
        glutPostRedisplay();
    }

    void setArrow(int key, bool pressed) {
        if (key == GLUT_KEY_LEFT) arrowKey[0] = pressed;
        if (key == GLUT_KEY_RIGHT) arrowKey[1] = pressed;
        if (key == GLUT_KEY_UP) arrowKey[2] = pressed;
        if (key == GLUT_KEY_DOWN) arrowKey[3] = pressed;
    }

    void specialKeyDown(int key, int x, int y) {
        setArrow(key, true);
    }

    void specialKeyUp(int key, int x, int y) {
        setArrow(key, false);
    }

    // =====================================================================
    //  DISPLAY: far things first, near things last
    // =====================================================================
    void display() {
        glClear(GL_COLOR_BUFFER_BIT);

        // Camera
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluOrtho2D(camX - 1.0 / camZoom, camX + 1.0 / camZoom, camY - 1.0 / camZoom, camY + 1.0 / camZoom);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

        // 1. Sky
        drawSky();
        drawSkyDetails();
        if (isRaining) drawOverlay(-0.1f, 0.45f, 0.48f, 0.53f, 0.65f - 0.40f * nightAmount);
        drawAirplane(airplanePosition, 0.90f, 0.6f);

        // 2. City
        drawWalkways();
        drawRoads();
        drawBuildings();
        drawBridge();
        drawStores();

        // 3. Metro
        drawStationBack();
        drawBridgeBanner();
        drawTrain(trainPosition);
        drawPlatformRiders();
        drawStationFront();
        drawStationClock(0.70f, 0.836f);

        // 4. Upper walkway
        drawBusStop();
        drawFlagBanner(-0.245f, -0.105f);
        drawStreetRiders();
        drawStreetCustomers();
        drawStreetGuests();
        drawBusRiders();
        drawWalkingOfficer(patrolOfficer);
        drawPeople();
        drawWalkKids();
        drawCrossers(-0.18f, 1.0f);
        drawStandingBoard(0.36f, -0.168f);
        drawTrafficLight(0.70f, -0.18f);

        // 5. Upper road and green divider
        drawLane(0, false);
        drawSpecialVehicles(false);
        drawPoliceWork();
        drawLane(1, false);
        drawCrossers(-0.60f, -0.18f);
        drawGarden();
        drawTrafficPolice(0.865f, -0.560f);
        drawTrafficLight(0.70f, -0.60f);
        for (int i = 0; i < 5; i++) drawStreetLamp(LAMP_X[i]);

        // 6. Lower road and lower walkway
        drawLowerRoad(false);
        drawTeaStall(-0.885f, -0.945f);
        drawSchoolStop();
        drawTeaPeople();
        drawBusKids();
        drawCrossers(-2.0f, -0.60f);
        drawDog();

        // 7. Light, rain and buttons
        drawNightLights();
        drawRain();
        drawHud();

        glutSwapBuffers();
    }

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(1000, 750);
    glutInitWindowPosition(300, 20);
    glutCreateWindow("Modern City Scenery with Animated Metro Train");
    myInit();

    srand((unsigned)time(NULL));
    initRain();
    initSounds();
    refreshLoopSounds();
    playSound(trainSound);
    cout << "Press K in the window to see all keys" << endl;

    glutDisplayFunc(display);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(specialKeyDown);
    glutSpecialUpFunc(specialKeyUp);
    glutMouseFunc(mouse);
    glutTimerFunc(0, update, 0); // Start the animation timer
    glutMainLoop();
    return 0;
}
