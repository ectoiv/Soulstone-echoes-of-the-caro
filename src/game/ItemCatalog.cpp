#include "ItemCatalog.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace fs = std::filesystem;

namespace {

std::string toLowerASCII(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

bool containsAny(const std::string& text, const std::initializer_list<const char*>& keywords) {
    for (const char* kw : keywords) {
        if (text.find(kw) != std::string::npos) return true;
    }
    return false;
}

} // namespace

const char* ItemCatalog::categoryName(ItemCategory cat) {
    switch (cat) {
        case ItemCategory::All:              return "All";
        case ItemCategory::ToolsAndGear:     return "Tools";
        case ItemCategory::FoodAndPotions:   return "Food";
        case ItemCategory::GemsAndTreasures: return "Gems";
        case ItemCategory::SpawnEggs:        return "Eggs";
        case ItemCategory::Misc:             return "Misc";
    }
    return "All";
}

std::string ItemCatalog::formatDisplayName(const std::string& filename) {
    std::string stem = filename;
    auto dot = stem.rfind('.');
    if (dot != std::string::npos) {
        stem = stem.substr(0, dot);
    }

    std::string out;
    bool newWord = true;
    std::string word;
    auto flushWord = [&]() {
        if (word.empty()) return;
        if (!out.empty()) out.push_back(' ');
        if (word == "tnt") {
            out += "TNT";
        } else {
            word[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(word[0])));
            out += word;
        }
        word.clear();
    };

    for (char c : stem) {
        if (c == '_' || c == '-') {
            flushWord();
            newWord = true;
        } else {
            word.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
            newWord = false;
        }
    }
    (void)newWord;
    flushWord();
    return out.empty() ? filename : out;
}

ItemCategory ItemCatalog::classifyItem(const std::string& lower) {
    if (lower.find("spawn_egg") != std::string::npos) {
        return ItemCategory::SpawnEggs;
    }
    if (containsAny(lower, {
            "sword", "axe", "pickaxe", "shovel", "hoe", "spear", "bow", "trident",
            "mace", "shield", "helmet", "chestplate", "leggings", "boots", "armor",
            "elytra", "arrow", "shears", "flint", "fishing_rod", "spyglass",
            "compass", "clock", "brush", "saddle", "harness", "lead"
        })) {
        return ItemCategory::ToolsAndGear;
    }
    if (containsAny(lower, {
            "apple", "bread", "carrot", "potato", "beef", "porkchop", "mutton",
            "chicken", "rabbit", "salmon", "cod", "pufferfish", "tropical_fish",
            "stew", "soup", "pie", "cookie", "cake", "berries", "melon", "honey",
            "milk", "potion", "bottle", "sugar", "chorus_fruit", "kelp", "beetroot",
            "wheat", "egg", "cocoa"
        })) {
        return ItemCategory::FoodAndPotions;
    }
    if (containsAny(lower, {
            "diamond", "emerald", "gold", "iron", "copper", "netherite", "amethyst",
            "lapis", "quartz", "redstone", "coal", "ingot", "nugget", "shard",
            "nether_star", "heart_of_the_sea", "ender_pearl", "ender_eye", "end_crystal",
            "totem", "prismarine", "music_disc", "trim", "sherd", "trial_key",
            "heavy_core", "breeze_rod", "blaze_rod", "blaze_powder", "ghast_tear",
            "slime_ball", "magma_cream", "echo_shard"
        })) {
        return ItemCategory::GemsAndTreasures;
    }
    return ItemCategory::Misc;
}

bool ItemCatalog::scanDirectory(const std::wstring& itemDir) {
    items_.clear();
    std::error_code ec;
    if (!fs::exists(itemDir, ec) || !fs::is_directory(itemDir, ec)) {
        return false;
    }

    for (const auto& dirEntry : fs::directory_iterator(itemDir, ec)) {
        if (!dirEntry.is_regular_file(ec)) continue;
        fs::path p = dirEntry.path();
        std::string ext = toLowerASCII(p.extension().string());
        if (ext != ".png") continue;

        ItemEntry entry;
        entry.filename = p.filename().string();
        entry.displayName = formatDisplayName(entry.filename);
        entry.searchLower = toLowerASCII(entry.displayName + " " + entry.filename);
        entry.fullPath = p.wstring();
        entry.category = classifyItem(toLowerASCII(entry.filename));
        items_.push_back(std::move(entry));
    }

    std::sort(items_.begin(), items_.end(), [](const ItemEntry& a, const ItemEntry& b) {
        return a.displayName < b.displayName;
    });
    return !items_.empty();
}

const gfx::Image& ItemCatalog::getImage(int index) {
    static const gfx::Image empty;
    if (index < 0 || index >= static_cast<int>(items_.size())) return empty;
    ItemEntry& item = items_[index];
    if (!item.loaded) {
        item.image = gfx::LoadImageFile(item.fullPath);
        item.loaded = true;
    }
    return item.image;
}

int ItemCatalog::findByFilename(const std::string& filename, int fallbackIndex) const {
    if (items_.empty()) return -1;
    std::string target = toLowerASCII(filename);
    for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
        if (toLowerASCII(items_[i].filename) == target) {
            return i;
        }
    }
    return std::clamp(fallbackIndex, 0, static_cast<int>(items_.size()) - 1);
}

std::vector<int> ItemCatalog::filter(ItemCategory category, const std::string& query) const {
    std::vector<int> result;
    result.reserve(items_.size());
    std::string q = toLowerASCII(query);

    for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
        if (category != ItemCategory::All && items_[i].category != category) {
            continue;
        }
        if (!q.empty() && items_[i].searchLower.find(q) == std::string::npos) {
            continue;
        }
        result.push_back(i);
    }
    return result;
}
