#include "font_loader.hpp"

#include <fstream>

namespace inotia3::native {

bool FontLoader::loadLanguage(const std::string& resDir, int langId) {
    if (fontBytes_.empty()) {
        std::vector<uint8_t> fbuf;
        if (loadAssetFile(resDir + "/font.fnt.jpg", fbuf)) {
            fontBytes_ = std::move(fbuf);
        }
    }

    // Optional external UTF-8 override for Indonesian (langId == 2)
    if (langId == 2) {
        std::ifstream ifs(resDir + "/memorytext_id.txt");
        if (ifs) {
            activeText_.strings.clear();
            std::string line;
            while (std::getline(ifs, line)) {
                activeText_.strings.push_back(std::move(line));
            }
            if (!activeText_.strings.empty()) return true;
        }
    }

    const char* file = "memorytext_en.dat.jpg";
    if (langId == 1) file = "memorytext_fr.dat.jpg";
    else if (langId == 3) file = "memorytext_jp.dat.jpg";
    else if (langId == 4) file = "memorytext_zhhans.dat.jpg";
    else if (langId == 5) file = "memorytext_zhhant.dat.jpg";

    std::vector<uint8_t> raw;
    if (!loadAssetFile(resDir + "/" + file, raw)) {
        if (langId != 0 && loadAssetFile(resDir + "/memorytext_en.dat.jpg", raw)) {
            return activeText_.parse(raw);
        }
        return false;
    }
    return activeText_.parse(raw);
}

const std::string& FontLoader::text(size_t index) const {
    return activeText_.get(index);
}

} // namespace inotia3::native
