#include "audio/OggVorbis.h"
#include <climits>
#include <cstdlib>
#include <cstring>

// stb_vorbis in its own translation unit: it defines one-letter macros (L, C, R) and
// declares a lot of file-local helpers.
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_COMMENTS // unused here, and their sizes come from the file
#include <stb_vorbis.c>

namespace sd {

bool looksLikeOgg(const void* bytes, size_t size) {
    return bytes && size >= 4 && std::memcmp(bytes, "OggS", 4) == 0;
}

bool decodeOggVorbis(const void* bytes, size_t size, SDL_AudioSpec& spec, std::vector<u8>& pcm, std::string& error) {
    if (!looksLikeOgg(bytes, size)) {
        error = "not an Ogg stream";
        return false;
    }
    if (size > static_cast<size_t>(INT_MAX)) {
        error = "file too large";
        return false;
    }
    int channels = 0;
    int rate = 0;
    short* samples = nullptr;
    const int frames = stb_vorbis_decode_memory(static_cast<const unsigned char*>(bytes), static_cast<int>(size), &channels,
                                                &rate, &samples);
    if (frames < 0 || !samples) {
        std::free(samples);
        error = "not a readable Ogg Vorbis file";
        return false;
    }
    if (channels <= 0 || rate <= 0 || frames == 0) {
        std::free(samples);
        error = "Ogg Vorbis file has no audio";
        return false;
    }
    const size_t byteCount = static_cast<size_t>(frames) * static_cast<size_t>(channels) * sizeof(short);
    pcm.resize(byteCount);
    std::memcpy(pcm.data(), samples, byteCount);
    std::free(samples);
    spec = SDL_AudioSpec{};
    spec.format = SDL_AUDIO_S16; // native-endian 16 bit, which is what stb_vorbis writes
    spec.channels = channels;
    spec.freq = rate;
    return true;
}

} // namespace sd
