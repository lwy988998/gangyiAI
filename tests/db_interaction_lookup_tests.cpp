#include "db.hpp"
#include <cassert>
#include <filesystem>
#include <chrono>
#include <iostream>

int main() {
    using gangyi::LearningInteraction;
    const auto path = std::filesystem::temp_directory_path() /
        ("gy-interaction-lookup-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".db");
    assert(!std::filesystem::exists(path));
    const LearningInteraction first{u8"输入'🙂", "chat-user", u8"{\"原文\":\"完整\\n\"}", "2026-12-04", {}, {}, {}};
    const LearningInteraction second{"' OR 1=1 --", "other", "different", "2026-12-05", "course", "conversation", "subject"};
    const auto check = [](const LearningInteraction& a,const LearningInteraction& b) {
        assert(a.id==b.id && a.kind==b.kind && a.payload==b.payload && a.createdAt==b.createdAt);
        assert(a.courseId==b.courseId && a.conversationId==b.conversationId && a.subject==b.subject);
    };
    {
        gangyi::Database db; db.open(path.string()); db.migrate();
        assert(db.insert(first) && db.insert(second));
        const auto revision = db.learningRevision();
        check(*db.getLearningInteraction(first.id),first); check(*db.getLearningInteraction(second.id),second);
        assert(!db.getLearningInteraction("") && !db.getLearningInteraction("missing") && !db.getLearningInteraction("' OR 1=1"));
        assert(db.listInteractions().size()==2 && db.learningRevision()==revision);
    }
    {
        gangyi::Database db; db.open(path.string()); db.migrate();
        check(*db.getLearningInteraction(first.id),first); check(*db.getLearningInteraction(second.id),second);
    }
    // 仅清理本测试创建的明确单文件，不递归操作临时目录。
    std::filesystem::remove(path);
    std::filesystem::remove(path.string()+"-wal");
    std::filesystem::remove(path.string()+"-shm");
    std::cout << "按主键读取输入、绑定参数与重开数据库检查通过\n";
}
