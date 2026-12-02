// 会话持久化：最近打开文件列表与崩溃自动恢复存储。
#pragma once

#include <string>
#include <vector>

#include "AnnotationDocument.h"
#include "ImageResource.h"
#include "Serialization.h"

class RecentFiles {
public:
    static constexpr size_t kMaxEntries = 8;

    explicit RecentFiles(std::wstring storageDir);

    void load();
    void add(const std::wstring& path);
    void remove(const std::wstring& path);
    void clear();

    const std::vector<std::wstring>& items() const { return items_; }

private:
    void save() const;
    std::wstring storeFilePath() const;
    static std::wstring normalizePath(const std::wstring& path);

    std::wstring storageDir_;
    std::vector<std::wstring> items_;
};

class AutoSaveStore {
public:
    struct RecoveryData {
        ProjectSerializer::LoadedProject project;
        std::wstring originalProjectPath;
        bool wasClipboard = false;
    };

    explicit AutoSaveStore(std::wstring storageDir);

    void saveSnapshot(const AnnotationDocument& doc, const ImageResource& image,
                      const std::wstring& originalProjectPath) const;
    bool hasRecovery() const;
    RecoveryData loadRecovery() const;
    void clear() const;

private:
    std::wstring projectFilePath() const;
    std::wstring metaFilePath() const;
    std::wstring imageFilePath() const;

    std::wstring autoSaveDir_;
};
