#pragma once

#include <SDL_mixer.h>
#include <condition_variable>
#include <deque>
#include <list>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace inotia3 {

/// SDL2_mixer audio wrapper wired to libgame.so SoundManager JNI callbacks (streaming BGM + cached SFX).
class AudioManager {
public:
    ~AudioManager();

    bool init(const std::string& resDir);
    void shutdown();
    void update(bool wake, bool outputRemoved);

    void onSoundCreate(int id, const std::string& name, bool isStreaming, bool isAmbience = false);
    void onSoundPlay(int id, int repeat);
    void onSoundPause(int id);
    void onSoundResume(int id);
    void onSoundStop(int id);
    void onSoundDestroy(int id);
    void onSoundVolume(int vol);
    void onSoundSetVolume(int id, int vol);
    void onSoundStreamVolume(int vol, bool isStreaming);
    void onSoundStopAll(bool isStreaming);

    bool isAvailable() const { return available_; }

private:
    struct Slot {
        std::string name;
        std::string resolvedPath;
        bool isStreaming = false;
        bool isAmbience = false;
        int volume = 100;
        Mix_Music* music = nullptr;
        Mix_Chunk* chunk = nullptr;
        int channel = -1;
        uint32_t lastPlayMs = 0;
    };

    bool available_ = false;
    std::string resDir_;
    int volBgm_ = 100;
    int volEft_ = 100;
    int activeMusicSlotId_ = -1;
    int pendingMusicSlotId_ = -1;
    int pendingAmbientSlotId_ = -1;
    uint32_t lastCheckMs_ = 0;
    int loadErrLogCount_ = 0;
    std::unordered_map<int, Slot> slots_;
    std::unordered_map<std::string, Mix_Chunk*> chunkCache_;
    std::list<std::string> chunkLru_;
    std::unordered_map<std::string, std::list<std::string>::iterator> chunkLruIndex_;
    std::unordered_map<std::string, std::string> lowerFileIndex_;
    static constexpr size_t kMaxCachedChunks = 192;

    std::thread preloadThread_;
    std::mutex preloadMtx_;
    std::condition_variable preloadCv_;
    std::deque<std::string> preloadQueue_;
    std::unordered_set<std::string> preloadInFlight_;
    std::vector<std::pair<std::string, Mix_Chunk*>> preloadReady_;
    bool preloadStop_ = false;

    void preloadWorker();
    void enqueuePreload(const std::string& path);
    void drainPreloadedChunks();
    void touchChunkLru(const std::string& path);
    void evictChunkCacheIfNeeded();

    bool openMixerWithFallback(int maxRetries);
    void closeMixer();
    void startPreloading();
    std::string resolveAudioPath(const std::string& name) const;
    int toMixVol(int vol0to100) const;
    static bool isChunkSlot(const Slot& s) { return !s.isStreaming || s.isAmbience; }
    static bool ownsChannel(const Slot& s) {
        return s.channel >= 0 && s.chunk && Mix_GetChunk(s.channel) == s.chunk;
    }
};

} // namespace inotia3
