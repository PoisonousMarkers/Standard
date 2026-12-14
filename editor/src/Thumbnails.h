#pragma once
// Preview images for project files, shown by the asset browser and the inspector's
// prefab header:
//   - models (.glb / .gltf) and prefabs (.prefab.json) are rendered: the model, or the
//     prefab's meshes and models, scaled to fit, seen from a fixed three-quarter view
//     under neutral studio lighting (Renderer::renderPreview: an offscreen pass of its
//     own that never touches the viewport's frame);
//   - images (.png / .jpg / .tga / .bmp) are scaled down;
//   - material assets (.material.json) are a sphere with the material.
//   - sounds (.wav) are their waveform (AudioTools.cpp).
//
// Thumbnails are made a few per frame, inside a time budget, so a folder with hundreds
// of models never stalls the UI: get() returns nullptr until the image is ready and
// the caller draws a file-type icon meanwhile. They are cached in memory and on disk
// in <project>/.thumbs/<hash>.png; the hash covers the path, the file's modification
// time and size, so an edited file gets a new thumbnail and stale ones are never used.
#include <Standard.h>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd::editor {

class Editor;

class Thumbnails {
public:
    static constexpr u32 kSize = 128; // pixels, square

    explicit Thumbnails(Editor& editor) : m_editor(editor) {}

    // Whether files of this name get a preview image at all.
    static bool supports(const std::string& fileName);

    // The thumbnail of a project file (absolute path), or nullptr while it is being
    // made, when there is none (unsupported type, broken file) or when the file is
    // missing. Queues the work on first use. The texture stays valid for this frame.
    Texture* get(const std::string& absolutePath);
    // True while get() would return nullptr only because the image isn't made yet.
    bool pending(const std::string& absolutePath) const;

    // Call once per frame: makes queued thumbnails until the time budget is used up,
    // notices changed files (every second or so) and releases replaced textures.
    void update();

    // Makes the image for one file right away, bypassing the caches (tests, tools).
    // Empty (width 0) if the file has no preview.
    Image render(const std::string& absolutePath);

    // A sphere with this material, lit like the other previews (material assets, the
    // inspector's material preview). Empty if the renderer has no sphere mesh.
    Image renderMaterial(const Material& material, u32 size = kSize);

    // Forget everything in memory (the disk cache stays). Call when files change wholesale.
    void clear();
    // Where the disk cache for the current project lives (with a trailing slash).
    std::string cacheDir() const;
    // File name inside cacheDir() for a file in its current state; "" if it doesn't exist.
    std::string cacheFile(const std::string& absolutePath) const;

    size_t queued() const { return m_queue.size(); }
    size_t ready() const;

private:
    enum class State { Queued, Ready, None };
    struct Entry {
        State state = State::Queued;
        TextureRef texture;
        i64 stamp = 0;   // modification time when the thumbnail was made / queued
        u64 bytes = 0;
        u64 lastUse = 0; // frame
    };
    Image renderModel(const std::string& relativePath);
    Image renderPrefab(const std::string& absolutePath);
    Image renderImage(const std::string& absolutePath);
    // zoom > 1 comes closer; materialLook: lighting for material swatches.
    Image renderDraws(std::vector<PreviewDraw> draws, u32 size = kSize, float zoom = 1.0f, bool materialLook = false);
    bool make(const std::string& path, Entry& entry); // false: nothing was rendered (disk cache hit or no preview)

    Editor& m_editor;
    std::unordered_map<std::string, Entry> m_entries; // by absolute path
    std::deque<std::string> m_queue;
    struct Retired {
        TextureRef texture;
        u64 frame;
    };
    std::vector<Retired> m_retired; // replaced textures a draw list of this frame may still use
    u64 m_frame = 0;
    double m_lastPoll = 0.0;
};

} // namespace sd::editor
