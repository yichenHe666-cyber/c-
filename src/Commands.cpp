#include "Commands.h"

// ------------------------------------------------------------------ AddAnnotationCommand

AddAnnotationCommand::AddAnnotationCommand(std::unique_ptr<Annotation> annotation)
    : pending_(std::move(annotation)), id_(pending_ ? pending_->id() : 0) {
    if (!pending_) {
        throw DocumentError("不能添加空批注");
    }
    label_ = L"添加" + pending_->kindLabel() + L"批注";
}

void AddAnnotationCommand::execute(AnnotationDocument& doc) {
    if (!pending_) {
        return;  // 已在文档中
    }
    doc.insert(doc.count(), std::move(pending_));
}

void AddAnnotationCommand::undo(AnnotationDocument& doc) {
    pending_ = doc.remove(id_);
}

std::wstring AddAnnotationCommand::description() const {
    return label_;
}

// ------------------------------------------------------------------ DeleteAnnotationCommand

void DeleteAnnotationCommand::execute(AnnotationDocument& doc) {
    index_ = doc.indexOf(id_);
    if (index_ < 0) {
        throw DocumentError("要删除的批注不存在");
    }
    removed_ = doc.remove(id_);
}

void DeleteAnnotationCommand::undo(AnnotationDocument& doc) {
    if (removed_) {
        doc.insert(static_cast<size_t>(index_), std::move(removed_));
    }
}

// ------------------------------------------------------------------ ClearAllCommand

void ClearAllCommand::execute(AnnotationDocument& doc) {
    if (doc.empty()) {
        throw DocumentError("当前没有批注");
    }
    removed_ = doc.removeAll();
}

void ClearAllCommand::undo(AnnotationDocument& doc) {
    for (auto& a : removed_) {
        doc.insert(doc.count(), std::move(a));
    }
    removed_.clear();
}

// ------------------------------------------------------------------ ModifyAnnotationCommand

ModifyAnnotationCommand::ModifyAnnotationCommand(std::unique_ptr<Annotation> before, std::unique_ptr<Annotation> after,
                                                 std::wstring description)
    : before_(std::move(before)), after_(std::move(after)), description_(std::move(description)) {
    if (!before_ || !after_ || before_->id() != after_->id() || before_->kind() != after_->kind()) {
        throw DocumentError("修改命令的前后状态不匹配");
    }
}

void ModifyAnnotationCommand::apply(AnnotationDocument& doc, const Annotation& state) {
    const int index = doc.indexOf(state.id());
    if (index < 0) {
        throw DocumentError("要修改的批注不存在");
    }
    // 先移除再插入同一位置，保证文档始终拥有独立的对象。
    doc.remove(state.id());
    doc.insert(static_cast<size_t>(index), state.clone());
}

void ModifyAnnotationCommand::execute(AnnotationDocument& doc) {
    apply(doc, *after_);
}

void ModifyAnnotationCommand::undo(AnnotationDocument& doc) {
    apply(doc, *before_);
}

// ------------------------------------------------------------------ ResetAllMovementsCommand

void ResetAllMovementsCommand::execute(AnnotationDocument& doc) {
    beforeStates_.clear();
    for (size_t i = 0; i < doc.count(); ++i) {
        Annotation* a = doc.at(i);
        if (a->canResetMovement()) {
            beforeStates_.push_back(a->clone());
            a->resetMovement();
        }
    }
    if (beforeStates_.empty()) {
        throw DocumentError("当前没有需要复原的位移");
    }
    doc.notifyChanged();
}

void ResetAllMovementsCommand::undo(AnnotationDocument& doc) {
    for (const auto& state : beforeStates_) {
        const int idx = doc.indexOf(state->id());
        if (idx >= 0) {
            doc.remove(state->id());
            doc.insert(static_cast<size_t>(idx), state->clone());
        }
    }
}

// ------------------------------------------------------------------ CommandHistory

void CommandHistory::execute(std::unique_ptr<Command> command, AnnotationDocument& doc) {
    command->execute(doc);
    push(std::move(command));
}

void CommandHistory::record(std::unique_ptr<Command> command) {
    push(std::move(command));
}

void CommandHistory::push(std::unique_ptr<Command> command) {
    undo_.push_back(std::move(command));
    if (undo_.size() > kMaxDepth) {
        undo_.erase(undo_.begin());
    }
    redo_.clear();
}

bool CommandHistory::undo(AnnotationDocument& doc) {
    if (undo_.empty()) {
        return false;
    }
    std::unique_ptr<Command> cmd = std::move(undo_.back());
    undo_.pop_back();
    cmd->undo(doc);
    redo_.push_back(std::move(cmd));
    return true;
}

bool CommandHistory::redo(AnnotationDocument& doc) {
    if (redo_.empty()) {
        return false;
    }
    std::unique_ptr<Command> cmd = std::move(redo_.back());
    redo_.pop_back();
    cmd->execute(doc);
    undo_.push_back(std::move(cmd));
    return true;
}

void CommandHistory::clear() {
    undo_.clear();
    redo_.clear();
}
