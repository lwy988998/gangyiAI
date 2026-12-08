#pragma once

#include <stdexcept>

namespace gangyi {

// 课堂新增和备课生成共用任务级校验额度。
inline constexpr int generatedInteractionFailureLimit = 3;

class GeneratedProgramValidationError : public std::invalid_argument {
public:
    using std::invalid_argument::invalid_argument;
};

}
