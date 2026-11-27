#pragma once

#include "core/Renderer.h"
#include <string>
#include <vector>

enum class ItemCategory {
    All = 0,
    ToolsAndGear = 1,
    FoodAndPotions = 2,
    GemsAndTreasures = 3,
    SpawnEggs = 4,
    Misc = 5
};

struct ItemEntry {
    std::string filename;       // e.g. "diamond_sword.png"
    std::string displayName;    // e.g. "Diamond Sword"
    std::string searchLower;    // lowercased displayName + filename for fast search
    std::wstring fullPath;
    ItemCategory category = ItemCategory::Misc;
    bool loaded = false;
    gfx::Image image;
};

class ItemCatalog {
public:
    bool scanDirectory(const std::wstring& itemDir);

    int count() const { return static_cast<int>(items_.size()); }
    const ItemEntry& entry(int index) const { return items_[index]; }

    // Lazy-loads and returns the item's pixel image.
    const gfx::Image& getImage(int index);

    // Finds an item index by filename (case-insensitive). Returns fallbackIndex if not found.
    int findByFilename(const std::string& filename, int fallbackIndex = 0) const;

    // Filters item indices by category and search query.
    std::vector<int> filter(ItemCategory category, const std::string& query) const;

    static const char* categoryName(ItemCategory cat);
    static std::string formatDisplayName(const std::string& filename);

private:
    static ItemCategory classifyItem(const std::string& lowerName);

    std::vector<ItemEntry> items_;
};
