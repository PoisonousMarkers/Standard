#pragma once
// Records how a Bulwark's armour comes off, with nothing drawn: real robots on their own ground lose
// one tile after another in many situations, and every step says where each bone and each loose
// tile was. For measuring what passes through what.
//   wrackline --release-study NAME [--bulwark-v03] [--tiles N] --hidden     writes NAME.jsonl and NAME.bin
#include "FitScene.h"
#include <cstdio>

namespace wl {

class ReleaseStudy : public Scene {
public:
    ReleaseStudy(std::string file, const FitScene::View& view) : m_file(std::move(file)), m_view(view) {}
    void onEnter() override; // does it all
    void fixedUpdate(float) override { app().quit(); }

private:
    struct Trial {
        const char* what; // still, bump, drives, wheel gone, dying
        const char* tile;
        unsigned seed;
    };
    void run(int number, const Trial& trial);
    void record(World& world, int number, const Trial& trial, int step, Entity root);
    int matrix(const mat4& m);

    std::string m_file;
    FitScene::View m_view;
    Tuning m_tuning;
    Art m_art;
    FILE* m_lines = nullptr;
    FILE* m_matrices = nullptr;
    int m_count = 0, m_frames = 0;
};

} // namespace wl
