#include <iostream>
#include <fstream>
#include <vector>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <SDL2/SDL.h>

const uint8_t fontset[80] = {
    0xF0, 0x90, 0x90, 0x90, 0xF0,
    0x20, 0x60, 0x20, 0x20, 0x70,
    0xF0, 0x10, 0xF0, 0x80, 0xF0,
    0xF0, 0x10, 0xF0, 0x10, 0xF0,
    0x90, 0x90, 0xF0, 0x10, 0x10,
    0xF0, 0x80, 0xF0, 0x10, 0xF0,
    0xF0, 0x80, 0xF0, 0x90, 0xF0,
    0xF0, 0x10, 0x20, 0x40, 0x40,
    0xF0, 0x90, 0xF0, 0x90, 0xF0,
    0xF0, 0x90, 0xF0, 0x10, 0xF0,
    0xF0, 0x90, 0xF0, 0x90, 0x90,
    0xE0, 0x90, 0xE0, 0x90, 0xE0,
    0xF0, 0x80, 0x80, 0x80, 0xF0,
    0xE0, 0x90, 0x90, 0x90, 0xE0,
    0xF0, 0x80, 0xF0, 0x80, 0xF0,
    0xF0, 0x80, 0xF0, 0x80, 0x80
};

uint8_t keymap[16] = {
    SDLK_x, SDLK_1, SDLK_2, SDLK_3,
    SDLK_q, SDLK_w, SDLK_e, SDLK_a,
    SDLK_s, SDLK_d, SDLK_z, SDLK_c,
    SDLK_4, SDLK_r, SDLK_f, SDLK_v
};

class Chip8 {
public:
    uint8_t memory[4096];
    uint8_t V[16];
    uint16_t I;
    uint16_t pc;
    uint8_t delay_timer;
    uint8_t sound_timer;
    uint16_t stack[16];
    uint8_t sp;
    uint8_t keypad[16];
    uint32_t display[64 * 32];

    Chip8() { reset(); }

    void reset() {
        pc = 0x200;
        I = 0;
        sp = 0;
        delay_timer = 0;
        sound_timer = 0;

        std::memset(memory, 0, sizeof(memory));
        std::memset(V, 0, sizeof(V));
        std::memset(stack, 0, sizeof(stack));
        std::memset(keypad, 0, sizeof(keypad));
        std::memset(display, 0, sizeof(display));

        for (int i = 0; i < 80; ++i) memory[i] = fontset[i];
    }

    bool loadROM(const std::string& filename) {
        std::ifstream file(filename, std::ios::binary | std::ios::ate);
        if (!file.is_open()) return false;

        std::streampos size = file.tellg();
        file.seekg(0, std::ios::beg);
        if (size > (4096 - 0x200)) return false;

        file.read(reinterpret_cast<char*>(&memory[0x200]), size);
        file.close();
        return true;
    }

    void cycle() {
        uint16_t opcode = (memory[pc] << 8) | memory[pc + 1];
        pc += 2;

        uint8_t x = (opcode & 0x0F00) >> 8;
        uint8_t y = (opcode & 0x00F0) >> 4;
        uint8_t n = opcode & 0x000F;
        uint8_t nn = opcode & 0x00FF;
        uint16_t nnn = opcode & 0x0FFF;

        switch (opcode & 0xF000) {
            case 0x0000:
                if (opcode == 0x00E0) std::memset(display, 0, sizeof(display));
                else if (opcode == 0x00EE) { --sp; pc = stack[sp]; }
                break;
            case 0x1000: pc = nnn; break;
            case 0x2000: stack[sp] = pc; ++sp; pc = nnn; break;
            case 0x3000: if (V[x] == nn) pc += 2; break;
            case 0x4000: if (V[x] != nn) pc += 2; break;
            case 0x5000: if (V[x] == V[y]) pc += 2; break;
            case 0x6000: V[x] = nn; break;
            case 0x7000: V[x] += nn; break;
            case 0x8000:
                switch (n) {
                    case 0x0: V[x] = V[y]; break;
                    case 0x1: V[x] |= V[y]; break;
                    case 0x2: V[x] &= V[y]; break;
                    case 0x3: V[x] ^= V[y]; break;
                    case 0x4: {
                        uint16_t sum = V[x] + V[y];
                        V[0xF] = (sum > 255) ? 1 : 0;
                        V[x] = sum & 0xFF;
                        break;
                    }
                    case 0x5: V[0xF] = (V[x] >= V[y]) ? 1 : 0; V[x] -= V[y]; break;
                    case 0x6: V[0xF] = V[x] & 0x1; V[x] >>= 1; break;
                    case 0x7: V[0xF] = (V[y] >= V[x]) ? 1 : 0; V[x] = V[y] - V[x]; break;
                    case 0xE: V[0xF] = (V[x] & 0x80) >> 7; V[x] <<= 1; break;
                }
                break;
            case 0x9000: if (V[x] != V[y]) pc += 2; break;
            case 0xA000: I = nnn; break;
            case 0xB000: pc = nnn + V[0]; break;
            case 0xC000: V[x] = (rand() % 256) & nn; break;
            case 0xD000: {
                uint8_t xPos = V[x] % 64;
                uint8_t yPos = V[y] % 32;
                V[0xF] = 0;

                for (int row = 0; row < n; ++row) {
                    if (yPos + row >= 32) break;
                    uint8_t spriteByte = memory[I + row];

                    for (int col = 0; col < 8; ++col) {
                        if (xPos + col >= 64) break;
                        if ((spriteByte & (0x80 >> col)) != 0) {
                            uint32_t* screenPixel = &display[(yPos + row) * 64 + (xPos + col)];
                            if (*screenPixel == 0xFFFFFFFF) V[0xF] = 1;
                            *screenPixel ^= 0xFFFFFFFF;
                        }
                    }
                }
                break;
            }
            case 0xE000:
                if (nn == 0x9E) { if (keypad[V[x]]) pc += 2; }
                else if (nn == 0xA1) { if (!keypad[V[x]]) pc += 2; }
                break;
            case 0xF000:
                switch (nn) {
                    case 0x07: V[x] = delay_timer; break;
                    case 0x0A: {
                        bool keyPressed = false;
                        for (int i = 0; i < 16; ++i) {
                            if (keypad[i]) { V[x] = i; keyPressed = true; break; }
                        }
                        if (!keyPressed) pc -= 2;
                        break;
                    }
                    case 0x15: delay_timer = V[x]; break;
                    case 0x18: sound_timer = V[x]; break;
                    case 0x1E: I += V[x]; break;
                    case 0x29: I = V[x] * 5; break;
                    case 0x33:
                        memory[I] = V[x] / 100;
                        memory[I + 1] = (V[x] / 10) % 10;
                        memory[I + 2] = V[x] % 10;
                        break;
                    case 0x55: for (int i = 0; i <= x; ++i) memory[I + i] = V[i]; break;
                    case 0x65: for (int i = 0; i <= x; ++i) V[i] = memory[I + i]; break;
                }
                break;
        }

        if (delay_timer > 0) --delay_timer;
        if (sound_timer > 0) --sound_timer;
    }
};

int main(int argc, char* argv[]) {
    if (argc < 2) return 1;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) return 1;

    SDL_Window* window = SDL_CreateWindow(
        "CHIP-8 Emulator",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        640, 320,
        SDL_WINDOW_SHOWN
    );

    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    SDL_Texture* texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        64, 32
    );

    Chip8 chip8;
    if (!chip8.loadROM(argv[1])) return 1;

    bool running = true;
    SDL_Event e;

    while (running) {
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            else if (e.type == SDL_KEYDOWN) {
                if (e.key.keysym.sym == SDLK_ESCAPE) running = false;
                for (int i = 0; i < 16; ++i) {
                    if (e.key.keysym.sym == keymap[i]) chip8.keypad[i] = 1;
                }
            } else if (e.type == SDL_KEYUP) {
                for (int i = 0; i < 16; ++i) {
                    if (e.key.keysym.sym == keymap[i]) chip8.keypad[i] = 0;
                }
            }
        }

        for (int i = 0; i < 10; ++i) chip8.cycle();

        SDL_UpdateTexture(texture, nullptr, chip8.display, 64 * sizeof(uint32_t));
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);

        SDL_Delay(16);
    }

    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}