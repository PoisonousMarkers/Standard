// Standalone character bench. No Campaign, profile, raid, or save-system writes.
#include "FitScene.h"
#include "Kit.h"
#include "Motion.h"
#include "PoseAdjustments.h"
#include "app/Application.h"
#include "Prefs.h"
#include "Theme.h"
#include "rhi/GpuDevice.h"
#include "render/Renderer.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl::viewer {
using namespace sd;
using Profile = nlohmann::json;
namespace ui = ImGui;
constexpr float step = 1.0f / 60.0f;
struct Studio : Scene {
    Art art;
    PlayerModel player;
    Kit kit;
    PoseAdjustments offsets;
    vec3 feet{0};
    bool sweep = false;
    int review = 0;
    int clip = 0, frame = -1, target = 0;
    bool playing = true, loop = true, original = false, rebuild = true, left = false;
    float yaw = 0.35f, tilt = 0.08f, height = 0.84f, distance = 3.95f, pan = 0, pitch = 0;
    float speed = 1, accumulator = 0;
    int last() const { return std::max(1, static_cast<int>(std::round(clipDuration(clip, kit) * 60)) - 1); }
    void onEnter() override {
        app().setDebugOverlayVisible(false);
        kit.init();
        auto& r = app().renderer();
        art.cube = r.createMesh(primitives::cube());
        art.sphere = r.createMesh(primitives::sphere(0.5f, 24, 16));
        art.cylinder = r.createMesh(Art::tube(0.5f, 20));
        art.wheel = r.createMesh(Art::tyre(20));
        art.dress = kit.appearance();
        art.loadModels(r, false);
        camera.fovY = math::radians(37.0f);
        camera.nearPlane = 0.025f;
        environment.sky = false;
        environment.sun = environment.sunShadows = true;
        environment.sunIntensity = 2.7f;
        environment.ambient = vec3(0.54f,0.59f,0.66f);
        environment.shadowDistance = 15;
        environment.post.tonemapper = Tonemapper::AgX;
        environment.post.autoExposure = false;
        environment.post.exposure = 0.0f;
        environment.post.bloomIntensity = 0.0f;
        environment.post.vignette = environment.post.filmGrain = 0;
        update(0);
    }
    void resetRig() {
        world().clear();
        if (!(art.dress == kit.appearance())) {
            art.dress = kit.appearance();
            art.loadModels(app().renderer(), false);
        }
        Material floor;
        floor.color = color::hex(0x161f29, 1);
        floor.roughness = 0.95f;
        // Hatch and boat poses travel below the waterline.
        const float ground = std::string(clipGroup(clip)) == "Exits" || std::string(clipName(clip)) == "Swim" ? -6.0f : -0.05f;
        world().add<MeshRenderer>(world().create(Transform{{0,ground,0},quat(1,0,0,0),{400,0.1f,400}}), art.cube, floor);
        player = PlayerModel{};
        player.build(world(), art);
        kit.bind(world(), art, player);
        kit.dress(player);
        frame = -1;
        rebuild = false;
    }
    void show(int index) {
        clip = index;
        target = 0;
        accumulator = 0;
        rebuild = true;
    }
    void seek(int n) { playing = false; target = std::clamp(n, 0, last()); accumulator = 0; }
    void update(float dt) override {
        app().setDebugOverlayVisible(false);
        if (sweep && dt > 0) {
            const int shots = clipCount() + kit.choices(1);
            if (review >= shots) {
                std::printf("Inspected %d clips and %d primary choices.\n",clipCount(),kit.choices(1));
                sweep = false;
                app().quit();
                return;
            }
            if (review < clipCount()) show(review);
            else { kit.select(1,review - clipCount()); show(0); }
            seek(last());
            ++review;
        }
        target = std::min(target, last()); // a new magazine can shorten a paused reload
        if (playing) {
            accumulator += std::min(0.1f,dt) * speed;
            const int count = static_cast<int>(accumulator / step);
            accumulator -= count * step;
            target += count;
            if (target > last()) {
                if (loop) { target %= last()+1; rebuild = true; }
                else seek(last());
            }
        }
        // Replay fixed ticks when scrubbing backwards so springs, contacts and reloads agree.
        if (rebuild || frame > target) resetRig();
        while (frame < target) {
            PlayerPose p;
            p.side = left ? -1.0f : 1.0f;
            p.pitch = pitch;
            kit.apply(p);
            p.motion.fluid = true;
            sample(p, clip, ++frame * step, kit);
            if (!original) p.adjust = offsets;
            feet = p.feet;
            player.pose(p, step);
            kit.parts(player);
        }
        const vec3 forward(std::sin(yaw),0,std::cos(yaw));
        const vec3 focus = feet + vec3(0,height,0) + pan * vec3(forward.z,0,-forward.x);
        camera.position = focus + distance * (forward * std::cos(tilt) + vec3(0,std::sin(tilt),0));
        camera.lookAt(focus);
        environment.sunDirection = glm::normalize(-forward + vec3(-0.55f,-1.1f,0.1f));
    }
    void render(Renderer& renderer, float) override {
        Scene::render(renderer, 1.0f);
        drawRobotModels(world(), renderer, 1.0f);
    }
};

struct Controls : AppLayer {
    Application* m_app = nullptr;
    ImGuiContext* m_context = nullptr;
    float m_scale = 1;
    std::filesystem::path file;
    std::string notice;
    char filter[64]{};
    bool hidden = false;
    bool loadReview = false;
    void onAttach(Application& app) override {
        m_app = &app;
        IMGUI_CHECKVERSION();
        m_context = ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        m_scale = SDL_GetWindowDisplayScale(app.window().handle());
        if (m_scale <= 0.0f) m_scale = 1.0f;
        editor::theme::loadFonts();
        editor::theme::apply(editor::EditorPrefs{}, m_scale);
        ImGui_ImplSDL3_InitForSDLGPU(app.window().handle());
        ImGui_ImplSDLGPU3_InitInfo info{};
        info.Device = app.gpu().handle();
        info.ColorTargetFormat = app.gpu().swapchainFormat();
        info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
        ImGui_ImplSDLGPU3_Init(&info);
        app.renderer().setUiPass([this](SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, u32, u32) {
            ImDrawData* draw = ImGui::GetDrawData();
            if (!draw) return;
            ImGui_ImplSDLGPU3_PrepareDrawData(draw, cmd);
            SDL_GPUColorTargetInfo target{};
            target.texture = swapchain;
            target.load_op = SDL_GPU_LOADOP_LOAD; // over the game's picture
            target.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
            ImGui_ImplSDLGPU3_RenderDrawData(draw, cmd, pass);
            SDL_EndGPURenderPass(pass);
        });
        if (char* path = SDL_GetPrefPath("Standard","WracklineViewer")) {
            file = std::filesystem::u8path(path) / "pose.json";
            SDL_free(path);
        }
    }

    void onDetach() override {
        if (!m_app) return;

        m_app->renderer().setUiPass({});
        SDL_WaitForGPUIdle(m_app->gpu().handle());
        ImGui_ImplSDLGPU3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(static_cast<ImGuiContext*>(m_context));
        m_context = nullptr;
        m_app = nullptr;
    }
    bool onEvent(SDL_Event& e) override {
        ImGui_ImplSDL3_ProcessEvent(&e);
        return false;
    }
    Profile profile(const Studio& s) {
        Profile j;
        for (auto& d : kPoseDials) j["offsets"][d.label] = s.offsets.*d.value;
        for (int i=0;i<s.kit.count();++i) j["kit"].push_back(s.kit.selected(i));
        j["frame"] = s.target;
        j["camera"] = {s.yaw,s.tilt,s.distance,s.height,s.pan};
        j["clip"] = s.clip;
        j["left"] = s.left;
        j["pitch"] = s.pitch;
        return j;
    }
    void restore(Studio& s) {
        try {
            Profile j;
            std::ifstream(file) >> j;
            auto kit = j.at("kit").get<std::vector<int>>();
            PoseAdjustments pose;
            for (auto& d : kPoseDials)
                pose.*d.value = std::clamp(j.at("offsets").at(d.label).get<float>(),d.low,d.high);
            const int clip = std::clamp(j.at("clip").get<int>(),0,clipCount()-1);
            const bool left = j.at("left").get<bool>();
            const float pitch = std::clamp(j.at("pitch").get<float>(),-1.3f,1.3f);
            for (int i=0;i<s.kit.count() && i<static_cast<int>(kit.size());++i)
                if (kit[i]>=0 && kit[i]<s.kit.choices(i) && kit[i]!=s.kit.selected(i)) s.kit.select(i,kit[i]);
            s.offsets = pose;
            s.original = false;
            s.left = left;
            s.pitch = pitch;
            s.show(clip);
            if (j.contains("camera")) {
                const auto v=j.at("camera").get<std::array<float,5>>();
                s.yaw=v[0]; s.tilt=std::clamp(v[1],-1.45f,1.45f);
                s.distance=std::clamp(v[2],0.24f,10.0f);
                s.height=v[3]; s.pan=v[4];
            }
            s.seek(j.value("frame",0));
            notice = "Loaded pose.json";
        } catch (...) { notice = "No valid saved pose"; }
    }

    void onFrame(float) override {
        auto* scene = dynamic_cast<Studio*>(m_app->scene());
        if (!scene) return;
        auto& s = *scene;
        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ui::NewFrame();
        auto& io = ui::GetIO();
        if (!io.WantTextInput) {
            if (ui::IsKeyPressed(ImGuiKey_F2,false)) { s.show(1); s.playing=true; }
            if (ui::IsKeyPressed(ImGuiKey_F3,false)) { s.kit.select(0,1); s.show(0); s.playing=true; }
            if (ui::IsKeyPressed(ImGuiKey_F4,false)) { s.distance=1.25f; s.height=1.45f; s.tilt=0.08f; s.pan=0; }
            if (ui::IsKeyPressed(ImGuiKey_F5,false)) { s.distance=3.95f; s.height=0.84f; s.tilt=0.08f; s.pan=0; }
            if (ui::IsKeyPressed(ImGuiKey_F6,false)) loadReview=true;
            if (ui::IsKeyPressed(ImGuiKey_Space,false)) s.playing = !s.playing;
            if (ui::IsKeyPressed(ImGuiKey_LeftArrow)) s.seek(s.target-1);
            if (ui::IsKeyPressed(ImGuiKey_RightArrow)) s.seek(s.target+1);
            if (ui::IsKeyPressed(ImGuiKey_H,false)) hidden = !hidden;
        }
        if (!io.WantCaptureMouse) {
            if (ui::IsMouseDragging(0)) {
                s.yaw -= io.MouseDelta.x*0.009f;
                s.tilt = std::clamp(s.tilt + io.MouseDelta.y*0.008f,-1.45f,1.45f);
            }
            if (ui::IsMouseDragging(1)) {
                s.height += io.MouseDelta.y * s.distance * 0.00085f;
                s.pan -= io.MouseDelta.x * s.distance * 0.00085f;
            }
            s.distance = std::clamp(s.distance * std::pow(0.87f,io.MouseWheel),0.24f,10.0f);
        }
        if (hidden) { ui::Render(); return; }
        const auto size = io.DisplaySize;
        const float unit = ui::GetFontSize(), pad = unit*0.75f;
        const float width = std::min(size.x*0.29f,unit*21.0f);
        const float bottom = unit*6.8f;
        auto& st = ui::GetStyle();
        st.WindowRounding = 9;
        st.FrameRounding = 4;
        st.WindowPadding = {pad,pad};
        st.Colors[ImGuiCol_WindowBg] = {0.045f,0.072f,0.092f,0.97f};
        st.Colors[ImGuiCol_Header] = {0.10f,0.35f,0.37f,1};
        st.Colors[ImGuiCol_Button] = {0.12f,0.21f,0.25f,1};
        st.Colors[ImGuiCol_ButtonHovered] = {0.14f,0.44f,0.45f,1};
        st.Colors[ImGuiCol_SliderGrab] = {0.36f,0.90f,0.83f,1};
        auto panel = [&](const char* name,float x,float y,float w,float h) {
            ui::SetNextWindowPos({x,y});
            ui::SetNextWindowSize({w,h});
            ui::Begin(name,nullptr,ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings);
        };
        auto heading = [](const char* name) { ui::TextColored({0.43f,0.91f,0.84f,1},"%s",name); };
        const float topH = size.y-bottom-3*pad;
        panel("Catalogue",pad,pad,width,topH);
        heading("WRACKLINE    /    MOTION");
        ui::Spacing();
        ui::SetNextItemWidth(-1);
        ui::InputTextWithHint("##filter","Find an animation",filter,sizeof(filter));
        ui::BeginChild("clips");
        std::string group;
        for(int i=0;i<clipCount();i++) {
            const auto title = std::string(clipGroup(i))+" "+clipName(i);
            if (*filter && !SDL_strcasestr(title.c_str(),filter)) continue;
            if(group != clipGroup(i)) {
                group = clipGroup(i);
                ui::Spacing();
                ui::SeparatorText(group.c_str());
            }
            ui::PushID(i);
            if(ui::Selectable(clipName(i),s.clip==i)) s.show(i);
            ui::PopID();
        }
        ui::EndChild();
        ui::End();
        panel("Inspector",size.x-pad-width,pad,width,topH);
        heading("CHARACTER    /    INSPECTOR");
        ui::Spacing();
        if (ui::Button("Save")) {
            std::ofstream out(file);
            out << profile(s).dump(2);
            notice = out.flush() ? "Saved pose.json" : "Save failed";
        }
        ui::SameLine();
        if (ui::Button("Load")) restore(s);
        ui::SameLine();
        if (ui::Button("Copy JSON")) { SDL_SetClipboardText(profile(s).dump(2).c_str()); notice="Copied to clipboard"; }
        if (!notice.empty()) ui::TextDisabled("%s", notice.c_str());
        ui::Spacing();
        if(ui::BeginTabBar("inspector")) {
            if(ui::BeginTabItem("Gear")) {
                for(int i=0;i<s.kit.count();++i) {
                    if (i==1 || i==7 || i==13 || i==16)
                        ui::SeparatorText(i==1?"Primary":i==7?"Secondary":i==13?"Equipment":"Appearance");
                    ui::PushID(i);
                    ui::TextDisabled("%s",s.kit.label(i));
                    ui::SetNextItemWidth(-1);
                    if (ui::BeginCombo("##option",s.kit.name(i,s.kit.selected(i)).c_str())) {
                        for (int j=0;j<s.kit.choices(i);++j) {
                            ui::PushID(j);
                            const bool picked = ui::Selectable(s.kit.name(i,j).c_str(),j==s.kit.selected(i));
                            ui::PopID();
                            if (picked) { s.kit.select(i,j); s.rebuild=true; break; }
                        }
                        ui::EndCombo();
                    }
                    ui::PopID();
                }
                ui::EndTabItem();
            }
            if(ui::BeginTabItem("Pose",nullptr,loadReview ? ImGuiTabItemFlags_SetSelected : 0)) {
                loadReview=false;
                if(ui::Checkbox("Compare original",&s.original)) s.rebuild=true;
                if(ui::Button("Reset offsets")) { s.offsets={}; s.original=false; s.rebuild=true; }
                int i=0;
                for(const auto& d:kPoseDials) {
                    if(i==0 || i==4 || i==8 || i==14) ui::SeparatorText(i==0?"Arms":i==4?"Shoulders":i==8?"Weapon":"Idle");
                    ui::PushID(i++);
                    ui::TextUnformatted(d.label);
                    ui::SetNextItemWidth(-1);
                    if(ui::SliderFloat("##value",&(s.offsets.*d.value),d.low,d.high,"%.2f",ImGuiSliderFlags_AlwaysClamp)) {
                        s.original=false;
                        if(!s.playing) s.rebuild=true;
                    }
                    ui::PopID();
                }
                ui::EndTabItem();
            }
            if(ui::BeginTabItem("View")) {
                if(ui::Checkbox("Left shoulder",&s.left)) s.rebuild=true;
                if(ui::SliderAngle("Aim",&s.pitch,-70,70)) s.rebuild=true;
                ui::SeparatorText("Camera");
                if(ui::Button("Front")) s.yaw=math::kPi;
                ui::SameLine();
                if(ui::Button("Rear")) s.yaw=0;
                ui::SameLine();
                if(ui::Button("Side")) s.yaw=math::kPi*0.5f;
                if(ui::Button("Full body")) { s.distance=3.95f; s.height=0.84f; s.tilt=0.08f; s.pan=0; }
                if(ui::Button("Shoulders")) { s.distance=1.25f; s.height=1.45f; s.tilt=0.08f; s.pan=0; }
                if(ui::Button("Feet")) { s.distance=1.2f; s.height=0.25f; s.tilt=0.18f; s.pan=0; }
                ui::SeparatorText("Shortcuts");
                ui::TextWrapped("Drag to orbit, right drag to pan, wheel to zoom. Space toggles playback. Arrow keys step frames. H hides or shows controls. F2 market, F3 max rifle, F4 shoulders, F5 full body, F6 pose.");
                ui::EndTabItem();
            }
            ui::EndTabBar();
        }
        ui::End();
        panel("Transport",pad,size.y-bottom-pad,size.x-2*pad,bottom);
        if (ui::Button(s.playing?"Pause":"Play")) s.playing=!s.playing;
        ui::SameLine(); if(ui::Button("|<")) s.seek(0);
        ui::SameLine(); if(ui::Button("-1")) s.seek(s.target-1);
        ui::SameLine(); if(ui::Button("+1")) s.seek(s.target+1);
        ui::SameLine(); ui::Checkbox("Loop",&s.loop);
        ui::SameLine(); ui::SetNextItemWidth(unit*7);
        ui::SliderFloat("##speed",&s.speed,0.05f,2.0f,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
        ui::SameLine(); heading(clipName(s.clip));
        ui::SameLine(); ui::TextDisabled("   %.2f s    |    %.0f fps", s.target*step,io.Framerate);
        int n=s.target;
        ui::SetNextItemWidth(-1);
        if (ui::SliderInt("##timeline",&n,0,s.last(),"Frame %d",ImGuiSliderFlags_AlwaysClamp)) s.seek(n);
        ui::End();
        ui::Render();
    }
};
} // namespace wl::viewer

int main(int argc,char** argv) {
    sd::AppConfig cfg;
    cfg.appName="WracklineViewer";
    cfg.orgName="Standard";
    cfg.assetsFolder="wrackline_assets";
    cfg.window.title="WRACKLINE   /   Character Studio";
    cfg.window.width=1600;
    cfg.window.height=900;
    cfg.srgbSwapchain=false;
    try {
        sd::Application app(cfg,argc,argv);
        auto studio=std::make_unique<wl::viewer::Studio>();
        for (int i=1; i<argc; ++i)
            if (std::string(argv[i])=="--sweep") studio->sweep=true;
        app.setScene(std::move(studio));
        app.attachLayer(std::make_unique<wl::viewer::Controls>());
        return app.run();
    } catch(const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());
        return 1;
    }
}
