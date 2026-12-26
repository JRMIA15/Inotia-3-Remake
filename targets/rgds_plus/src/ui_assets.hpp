#pragma once

#include <SDL.h>
#include <array>
#include <cstdint>
#include <string>

namespace inotia3 {
namespace native { class SpritePack; }

enum class Ornament { Wood, Stone, Light, Dark, Pile, Gear, Speech, Coin, TL, BL, TR, BR, GearSlot, GearFocus, BagActive, Bag, QuestBag, Bar, BarFocus, Empty0, Empty1, Empty2, Empty3, Empty4, Empty5, Empty6, Empty7, Signpost, Question, Exclamation, Count };

/// Decodes original PNG icon & portrait sheets once and creates per-renderer SDL textures.
class UiAssets {
public:
    ~UiAssets() { shutdown(); }

    bool init(const std::string& resDir, SDL_Renderer* botRen);
    void cacheGrimoire(const native::SpritePack& pack);
    bool drawOrnament(SDL_Renderer* ren, Ornament id, const SDL_Rect& dst) const;
    bool drawBust(SDL_Renderer* ren, int index, const SDL_Rect& dst) const;
    void shutdown();

    bool drawSkillIconByIndex(SDL_Renderer* ren, int iconIdx,
                              const SDL_Rect& dst, bool dimmed = false) const;
    bool drawItemIcon(SDL_Renderer* ren, int itemIconId,
                      const SDL_Rect& dst, bool dimmed = false) const;
    bool drawMiniPortrait(SDL_Renderer* ren, int portraitIdx, bool activeColor,
                          const SDL_Rect& dst) const;
    bool drawWorldMap(SDL_Renderer* ren, const SDL_Rect& dst) const;

    bool hasSkillIcons() const { return botSkill_ != nullptr; }
    bool hasItemIcons() const { return botItem1_ != nullptr; }
    bool hasWorldMap() const { return botWorldMap_ != nullptr; }

private:
    std::array<SDL_Texture*, static_cast<size_t>(Ornament::Count)> ornaments_{};
    std::array<SDL_Texture*, 20> busts_{};
    SDL_Renderer* botRen_ = nullptr;
    SDL_Texture* botSkill_ = nullptr;
    SDL_Texture* botItem1_ = nullptr;
    SDL_Texture* botItem2_ = nullptr;
    SDL_Texture* botWorldMap_ = nullptr;
    int wmW_ = 0;
    int wmH_ = 0;

    SDL_Texture* itemTexFor(SDL_Renderer* ren, int itemIconId) const;
    static bool copyWithTint(SDL_Renderer* ren, SDL_Texture* tex,
                             const SDL_Rect& src, const SDL_Rect& dst, bool dimmed);
};

} // namespace inotia3
