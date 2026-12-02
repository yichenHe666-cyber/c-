#include "AppState.h"

#include <filesystem>
#include <set>

#include "Json.h"
#include "TextUtil.h"

// ================================================================== RecentFiles

RecentFiles::RecentFiles(std::wstring storageDir) : storageDir_(std::move(storageDir)) {}

std::wstring RecentFiles::storeFilePath() const {
    return FileUtil::joinPath(storageDir_, L"recent.json");
}

std::wstring RecentFiles::normalizePath(const std::wstring& path) {
    if (path.empty()) {
        return {};
    }
    return std::filesystem::path(path).lexically_normal().wstring();
}

void RecentFiles::load() {
    items_.clear();
    const std::wstring file = storeFilePath();
    if (!FileUtil::exists(file)) {
        return;
    }
    try {
        const JsonValue root = JsonValue::parse(FileUtil::readAll(file));
        const JsonValue& arr = root.get("items");
        if (!arr.isArray()) {
            return;
        }
        std::set<std::wstring> seen;
        for (size_t i = 0; i < arr.size() && items_.size() < kMaxEntries; ++i) {
            const std::wstring p = normalizePath(TextUtil::toWide(arr.at(i).asString()));
            if (p.empty()) {
                continue;
            }
            const std::wstring key = TextUtil::toLower(p);
            if (seen.insert(key).second) {
                items_.push_back(p);
            }
        }
    } catch (...) {
        items_.clear();
    }
}

void RecentFiles::add(const std::wstring& path) {
    const std::wstring norm = normalizePath(path);
    if (norm.empty()) {
        return;
    }
    const std::wstring key = TextUtil::toLower(norm);
    for (auto it = items_.begin(); it != items_.end();) {
        if (TextUtil::toLower(*it) == key) {
            it = items_.erase(it);
        } else {
            ++it;
        }
    }
    items_.insert(items_.begin(), norm);
    if (items_.size() > kMaxEntries) {
        items_.resize(kMaxEntries);
    }
    save();
}

void RecentFiles::remove(const std::wstring& path) {
    const std::wstring key = TextUtil::toLower(normalizePath(path));
    bool removed = false;
    for (auto it = items_.begin(); it != items_.end();) {
        if (TextUtil::toLower(*it) == key) {
            it = items_.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (removed) {
        save();
    }
}

void RecentFiles::clear() {
    items_.clear();
    save();
}

void RecentFiles::save() const {
    if (storageDir_.empty()) {
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(storageDir_), ec);
    if (ec) {
        return;
    }
    JsonValue arr = JsonValue::array();
    for (const std::wstring& item : items_) {
        arr.push(TextUtil::toUtf8(item));
    }
    JsonValue root = JsonValue::object();
    root.set("items", arr);
    FileUtil::writeAll(storeFilePath(), root.dump(2));
}

// ================================================================== AutoSaveStore

AutoSaveStore::AutoSaveStore(std::wstring storageDir)
    : autoSaveDir_(FileUtil::joinPath(storageDir, L"autosave")) {}

std::wstring AutoSaveStore::projectFilePath() const {
    return FileUtil::joinPath(autoSaveDir_, L"recovery.ehproj");
}

std::wstring AutoSaveStore::metaFilePath() const {
    return FileUtil::joinPath(autoSaveDir_, L"recovery_meta.json");
}

std::wstring AutoSaveStore::imageFilePath() const {
    return FileUtil::joinPath(autoSaveDir_, L"recovery_image.png");
}

void AutoSaveStore::saveSnapshot(const AnnotationDocument& doc, const ImageResource& image,
                                 const std::wstring& originalProjectPath) const {
    if (!doc.hasCanvas() || !doc.isDirty() || doc.empty() || autoSaveDir_.empty()) {
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(autoSaveDir_), ec);
    if (ec) {
        return;
    }

    const bool wasClipboard = doc.isClipboardCanvas();
    std::wstring overrideImg;
    if (wasClipboard) {
        if (!image.isLoaded()) {
            return;
        }
        overrideImg = imageFilePath();
        image.savePng(overrideImg);
    }

    const std::string projJson = ProjectSerializer().saveSnapshot(doc, projectFilePath(), overrideImg);
    FileUtil::writeAll(projectFilePath(), projJson);

    JsonValue meta = JsonValue::object();
    meta.set("originalProjectPath", TextUtil::toUtf8(originalProjectPath));
    meta.set("wasClipboard", wasClipboard);
    FileUtil::writeAll(metaFilePath(), meta.dump(2));
}

bool AutoSaveStore::hasRecovery() const {
    return FileUtil::exists(projectFilePath()) && FileUtil::exists(metaFilePath());
}

AutoSaveStore::RecoveryData AutoSaveStore::loadRecovery() const {
    const JsonValue meta = JsonValue::parse(FileUtil::readAll(metaFilePath()));
    RecoveryData data;
    data.originalProjectPath = TextUtil::toWide(meta.stringOr("originalProjectPath", ""));
    data.wasClipboard = meta.boolOr("wasClipboard", false);
    data.project = ProjectSerializer().load(FileUtil::readAll(projectFilePath()), projectFilePath());
    return data;
}

void AutoSaveStore::clear() const {
    std::error_code ec;
    std::filesystem::remove(std::filesystem::path(projectFilePath()), ec);
    std::filesystem::remove(std::filesystem::path(metaFilePath()), ec);
    std::filesystem::remove(std::filesystem::path(imageFilePath()), ec);
}
