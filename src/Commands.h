// 撤销 / 重做：命令模式。每个具体命令只描述“如何执行、如何撤销”，
// CommandHistory 统一管理撤销栈和重做栈。
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "AnnotationDocument.h"

class Command {
public:
    virtual ~Command() = default;
    virtual void execute(AnnotationDocument& doc) = 0;
    virtual void undo(AnnotationDocument& doc) = 0;
    virtual std::wstring description() const = 0;
};

// 添加一条批注。
class AddAnnotationCommand : public Command {
public:
    explicit AddAnnotationCommand(std::unique_ptr<Annotation> annotation);
    void execute(AnnotationDocument& doc) override;
    void undo(AnnotationDocument& doc) override;
    std::wstring description() const override;
    int annotationId() const { return id_; }

private:
    std::unique_ptr<Annotation> pending_;  // 未在文档中时由命令持有
    int id_;
    std::wstring label_;
};

// 删除一条批注，撤销时放回原位置。
class DeleteAnnotationCommand : public Command {
public:
    explicit DeleteAnnotationCommand(int id) : id_(id) {}
    void execute(AnnotationDocument& doc) override;
    void undo(AnnotationDocument& doc) override;
    std::wstring description() const override { return L"删除批注"; }

private:
    int id_;
    int index_ = -1;
    std::unique_ptr<Annotation> removed_;
};

// 清空全部批注。
class ClearAllCommand : public Command {
public:
    void execute(AnnotationDocument& doc) override;
    void undo(AnnotationDocument& doc) override;
    std::wstring description() const override { return L"清空全部批注"; }

private:
    std::vector<std::unique_ptr<Annotation>> removed_;
};

// 修改一条批注（移动、缩放、大爆炸、改意见）：保存修改前后的快照。
class ModifyAnnotationCommand : public Command {
public:
    ModifyAnnotationCommand(std::unique_ptr<Annotation> before, std::unique_ptr<Annotation> after,
                            std::wstring description);
    void execute(AnnotationDocument& doc) override;
    void undo(AnnotationDocument& doc) override;
    std::wstring description() const override { return description_; }

private:
    void apply(AnnotationDocument& doc, const Annotation& state);

    std::unique_ptr<Annotation> before_;
    std::unique_ptr<Annotation> after_;
    std::wstring description_;
};

// 全部复原所有大爆炸位移（单步可撤销）。
class ResetAllMovementsCommand : public Command {
public:
    void execute(AnnotationDocument& doc) override;
    void undo(AnnotationDocument& doc) override;
    std::wstring description() const override { return L"全部复原位移"; }

private:
    std::vector<std::unique_ptr<Annotation>> beforeStates_;
};

class CommandHistory {
public:
    static constexpr size_t kMaxDepth = 300;  // 限制历史深度，长时间操作内存不会无限增长

    // 执行并入栈；执行失败（抛异常）时不入栈。
    void execute(std::unique_ptr<Command> command, AnnotationDocument& doc);
    // 记录一个已经生效的命令（例如拖动过程中实时修改的结果）。
    void record(std::unique_ptr<Command> command);

    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    std::wstring undoText() const { return canUndo() ? undo_.back()->description() : L""; }
    std::wstring redoText() const { return canRedo() ? redo_.back()->description() : L""; }
    bool undo(AnnotationDocument& doc);
    bool redo(AnnotationDocument& doc);
    void clear();
    size_t undoDepth() const { return undo_.size(); }

private:
    void push(std::unique_ptr<Command> command);

    std::vector<std::unique_ptr<Command>> undo_;
    std::vector<std::unique_ptr<Command>> redo_;
};
