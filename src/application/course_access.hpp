#pragma once

#include "db.hpp"

#include <string>

namespace gangyi::application {

inline bool isActiveCourse(const Course& course) {
    return course.status == "active";
}

// 旧版进度接口允许仅凭学习目标保存记录。必填课程编号的入口仍需单独校验非空。
inline bool isActiveOrUnspecified(const Database& db, const std::string& courseId) {
    if (courseId.empty()) return true;
    const auto course = db.getCourse(courseId);
    return course && isActiveCourse(*course);
}

}  // namespace gangyi::application
