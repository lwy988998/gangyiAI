// 【逐行批注】 引入头文件 "learning_agent.hpp"，为后续实现提供类型或接口声明。
#include "learning_agent.hpp"
// 【逐行批注】 引入头文件 "agent_lessons.hpp"，为后续实现提供类型或接口声明。
#include "agent_lessons.hpp"
#include "agent_curriculum.hpp"
#include <algorithm>
#include <iterator>
// 【逐行批注】 引入头文件 "agent_profiles.hpp"，为后续实现提供类型或接口声明。
#include "agent_profiles.hpp"
// 【逐行批注】 引入头文件 "question_evidence.hpp"，为后续实现提供类型或接口声明。
#include "question_evidence.hpp"
// 【逐行批注】 引入头文件 "teaching_evidence.hpp"，为后续实现提供类型或接口声明。
#include "teaching_evidence.hpp"
#include "deep_course.hpp"
#include "interactive_capabilities.hpp"
#include "component_activity.hpp"
#include "set_exercise.hpp"
// 【逐行批注】 引入头文件 "search_client.hpp"，为后续实现提供类型或接口声明。
#include "search_client.hpp"
// 【逐行批注】 引入头文件 <curl/curl.h>，为后续实现提供类型或接口声明。
#include <curl/curl.h>
// 【逐行批注】 引入头文件 <atomic>，为后续实现提供类型或接口声明。
#include <atomic>
// 【逐行批注】 引入头文件 <chrono>，为后续实现提供类型或接口声明。
#include <chrono>
// 【逐行批注】 引入头文件 <filesystem>，为后续实现提供类型或接口声明。
#include <filesystem>
// 【逐行批注】 引入头文件 <fstream>，为后续实现提供类型或接口声明。
#include <fstream>
// 【逐行批注】 引入头文件 <iostream>，为后续实现提供类型或接口声明。
#include <iostream>
// 【逐行批注】 引入头文件 <map>，为后续实现提供类型或接口声明。
#include <map>
// 【逐行批注】 引入头文件 <set>，为后续实现提供类型或接口声明。
#include <set>
// 【逐行批注】 引入头文件 <cstdlib>，为后续实现提供类型或接口声明。
#include <cstdlib>
// 【逐行批注】 处理条件编译指令：#ifdef _WIN32。
#ifdef _WIN32
// 【逐行批注】 处理条件编译指令：#ifndef NOMINMAX。
#ifndef NOMINMAX
// 【逐行批注】 定义编译期常量或宏：#define NOMINMAX。
#define NOMINMAX
// 【逐行批注】 处理条件编译指令：#endif。
#endif
// 【逐行批注】 引入头文件 <windows.h>，为后续实现提供类型或接口声明。
#include <windows.h>
// 【逐行批注】 处理条件编译指令：#endif。
#endif

// 【逐行批注】 计算右侧结果并写入 using Json，更新当前运行状态。
using Json = nlohmann::json;

#ifdef _WIN32
// Windows命令行和环境路径统一转为UTF-8；不能把系统代码页字节交给u8path或SQLite。
std::string evaluationUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    const auto size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) throw std::runtime_error("Windows字符串无法转为UTF-8");
    std::string output(size, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), output.data(), size, nullptr, nullptr);
    return output;
}
const char* evaluationEnv(const char* name) {
    static thread_local std::map<std::string, std::string> values;
    const std::wstring wideName(name, name + std::string(name).size());
    const auto size = GetEnvironmentVariableW(wideName.c_str(), nullptr, 0);
    if (!size) return nullptr;
    std::wstring wideValue(size, L'\0');
    const auto length = GetEnvironmentVariableW(wideName.c_str(), wideValue.data(), size);
    if (!length || length >= size) return nullptr;
    wideValue.resize(length); values[name] = evaluationUtf8(wideValue);
    return values[name].c_str();
}
#else
const char* evaluationEnv(const char* name) { return std::getenv(name); }
#endif

// 持续记录搜索和授权拒绝，主控不得把发送前中止误记为成功。
std::atomic_bool evaluationSearchBlocked{false};
std::atomic_bool evaluationAuthorizationBlocked{false};
void validateEvaluationAuthorization(const std::string& endpoint);
bool localEvaluationEndpoint(const std::string& url);
// 与产品chatEndpoint保持相同规则：去掉全部尾斜杠，接受完整聊天地址。
std::string evaluationChatEndpoint(std::string endpoint) {
    while (!endpoint.empty() && endpoint.back() == '/') endpoint.pop_back();
    const std::string suffix = "/chat/completions";
    if (endpoint.size() >= suffix.size() && endpoint.compare(endpoint.size()-suffix.size(), suffix.size(), suffix) == 0) return endpoint;
    return endpoint + suffix;
}
extern "C" CURLcode __real_curl_easy_perform(CURL* handle);
// 【逐行批注】 调用 __wrap_curl_easy_perform 完成本行所需操作：extern "C" CURLcode __wrap_curl_easy_perform(CURL* handle) {。
extern "C" CURLcode __wrap_curl_easy_perform(CURL* handle) {
    // 【逐行批注】 计算右侧结果并写入 auto mode，更新当前运行状态。
    const auto mode = evaluationEnv("GANGYI_EVAL_MODE");
    // 【逐行批注】 判断条件 (mode && std::string(mode) == "live") {，成立时执行对应分支。
    if (mode && std::string(mode) == "live") {
        // 【逐行批注】 计算右侧结果并写入 char* url，更新当前运行状态。
        char* url = nullptr; curl_easy_getinfo(handle, CURLINFO_EFFECTIVE_URL, &url);
        // 【逐行批注】 计算右侧结果并写入 std::string address，更新当前运行状态。
        const std::string address = url ? url : "";
        if (address.find("/tools/search") != std::string::npos || address.find("/web-search") != std::string::npos) {
            // 两版教学都使用冻结资料；搜索另行验收，不能暗中绕过次数预算。
            // 【逐行批注】 计算右侧结果并写入 evaluationSearchBlocked，更新当前运行状态。
            evaluationSearchBlocked = true; return CURLE_ABORTED_BY_CALLBACK;
        // 【逐行批注】 结束当前代码块。
        }
        try {
            const auto endpoint = evaluationEnv("AI_BASE_URL");
            validateEvaluationAuthorization(endpoint ? endpoint : "");
            if (evaluationAuthorizationBlocked) return CURLE_ABORTED_BY_CALLBACK;
            if (address != evaluationChatEndpoint(endpoint ? endpoint : ""))
                throw std::runtime_error("非授权模型端点");
        } catch (...) {
            evaluationAuthorizationBlocked = true; return CURLE_ABORTED_BY_CALLBACK;
        }
        // 【逐行批注】 判断条件 (address.find("/tools/search") != std::string::npos || address.f…，成立时执行对应分支。

    // 【逐行批注】 结束当前代码块。
    }
    // 【逐行批注】 结束当前函数并返回结果：return __real_curl_easy_perform(handle);。
    if (!mode || std::string(mode) != "live") {
        char* url = nullptr; curl_easy_getinfo(handle, CURLINFO_EFFECTIVE_URL, &url);
        if (!localEvaluationEndpoint(url ? url : "")) return CURLE_ABORTED_BY_CALLBACK;
        curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 0L);
        curl_easy_setopt(handle, CURLOPT_PROXY, "");
    }
    return __real_curl_easy_perform(handle);
// 【逐行批注】 结束当前代码块。
}
// 【逐行批注】 定义函数 localEvaluationEndpoint，执行该函数声明的职责。
bool localEvaluationEndpoint(const std::string& url) {
    // 【逐行批注】 按循环规则重复处理：for (const auto* prefix : {"http://127.0.0.1:", "http://localhost:", "http…。
    for (const auto* prefix : {"http://127.0.0.1:", "http://localhost:", "http://[::1]:"}) {
        // 【逐行批注】 调用 host 完成本行所需操作：const std::string host(prefix);。
        const std::string host(prefix);
        // 【逐行批注】 判断条件 (url.rfind(host, 0) != 0) continue;，成立时执行对应分支。
        if (url.rfind(host, 0) != 0) continue;
        // 【逐行批注】 计算右侧结果并写入 index，更新当前运行状态。
        auto index = host.size(); const auto start = index;
        // 【逐行批注】 在条件成立期间循环处理：while (index < url.size() && url[index] >= '0' && url[index] <= '9') ++ind…。
        while (index < url.size() && url[index] >= '0' && url[index] <= '9') ++index;
        // 【逐行批注】 结束当前函数并返回结果：return index > start && (index == url.size() || url[index] == '/');。
        return index > start && (index == url.size() || url[index] == '/');
    // 【逐行批注】 结束当前代码块。
    }
    // 【逐行批注】 结束当前函数并返回结果：return false;。
    return false;
// 【逐行批注】 结束当前代码块。
}

// 【逐行批注】 定义函数 validateEvaluationAuthorization，执行该函数声明的职责。
void validateEvaluationAuthorization(const std::string& endpoint) {
    // 【逐行批注】 计算右侧结果并写入 auto mode，更新当前运行状态。
    const auto mode = evaluationEnv("GANGYI_EVAL_MODE");
    // 【逐行批注】 判断条件 ((!mode || std::string(mode) != "live") && localEvaluationEndpoi…，成立时执行对应分支。
    if ((!mode || std::string(mode) != "live") && localEvaluationEndpoint(endpoint)) return;
    // 【逐行批注】 计算右侧结果并写入 auto path，更新当前运行状态。
    const auto path = evaluationEnv("GANGYI_EVAL_DECISION_FILE");
    // 【逐行批注】 计算右侧结果并写入 auto budgetPath，更新当前运行状态。
    const auto budgetPath = evaluationEnv("GANGYI_EVAL_BUDGET_FILE");
    // 【逐行批注】 计算右侧结果并写入 auto model，更新当前运行状态。
    const auto model = evaluationEnv("AI_MODEL");
    // 【逐行批注】 计算右侧结果并写入 auto denied，更新当前运行状态。
    const auto denied = [] { throw gangyi::AIClientError("eval_authorization", "本轮授权、冻结配置或累计预算不匹配，未发送请求"); };
    // 【逐行批注】 判断条件 (!mode || std::string(mode) != "live" || !path || !budgetPath ||…，成立时执行对应分支。
    if (!mode || std::string(mode) != "live" || !path || !budgetPath || !model) denied();
    // 【逐行批注】 计算右侧结果并写入 auto read，更新当前运行状态。
    const auto read = [](const std::string& filename) {
        // 【逐行批注】 声明对象 input，并通过构造函数初始化其状态。
        std::ifstream input(std::filesystem::u8path(filename), std::ios::binary);
        // 【逐行批注】 结束当前函数并返回结果：return std::string(std::istreambuf_iterator<char>(input), std::istrea…。
        return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    // 【逐行批注】 执行当前声明或表达式：};。
    };
    // 【逐行批注】 计算右侧结果并写入 auto approved，更新当前运行状态。
    const auto approved = Json::parse(read(path));
    // 【逐行批注】 判断条件 (!approved.value("newPaidCallsAllowedThisRound", false) || appro…，成立时执行对应分支。
    if (!approved.value("newPaidCallsAllowedThisRound", false) || approved.value("baseUrl", "") != endpoint ||
        // 【逐行批注】 调用 denied 完成本行所需操作：approved.value("model", "") != model || endpoint.rfind("https://", 0)…。
        approved.value("model", "") != model || endpoint.rfind("https://", 0) != 0) denied();
    // 【逐行批注】 计算右侧结果并写入 auto original，更新当前运行状态。
    const auto original = approved.at("originalBudgetPath").get<std::string>();
    // 【逐行批注】 判断条件 (gangyi::resourceDigest(read(original)) != approved.at("original…，成立时执行对应分支。
    if (gangyi::resourceDigest(read(original)) != approved.at("originalBudgetSha256")) denied();
    // 【逐行批注】 计算右侧结果并写入 auto active，更新当前运行状态。
    const auto active = std::filesystem::weakly_canonical(std::filesystem::u8path(budgetPath));
    // 【逐行批注】 判断条件 (active != std::filesystem::weakly_canonical(std::filesystem::u8…，成立时执行对应分支。
    if (active != std::filesystem::weakly_canonical(std::filesystem::u8path(approved.at("activeBudgetPath").get<std::string>())) ||
        // 【逐行批注】 调用 weakly_canonical、u8path、denied 完成本行所需操作：active == std::filesystem::weakly_canonical(std::filesystem::u8path(o…。
        active == std::filesystem::weakly_canonical(std::filesystem::u8path(original))) denied();
    // 【逐行批注】 计算右侧结果并写入 auto budget，更新当前运行状态。
    const auto budget = Json::parse(read(budgetPath));
    // 【逐行批注】 计算右侧结果并写入 auto frozen，更新当前运行状态。
    const auto frozen = Json::parse(read(original));
    // 【逐行批注】 按循环规则重复处理：for (const auto* field : {"limitTokens", "usedTokens", "reservedTokens"})。
    for (const auto* field : {"limitTokens", "usedTokens", "reservedTokens"})
        // 【逐行批注】 判断条件 (!budget.at(field).is_number_integer() || budget.at(field).get<l…，成立时执行对应分支。
        if (!budget.at(field).is_number_integer() || budget.at(field).get<long long>() < 0) denied();
    // 【逐行批注】 判断条件 (!approved.at("limitTokens").is_number_integer() || approved.at(…，成立时执行对应分支。
    if (!approved.at("limitTokens").is_number_integer() || approved.at("limitTokens").get<long long>() <= 0 ||
        // 【逐行批注】 执行当前声明或表达式：budget.at("limitTokens") != approved.at("limitTokens") ||。
        budget.at("limitTokens") != approved.at("limitTokens") ||
        // 【逐行批注】 执行当前声明或表达式：approved.at("knownUsedTokens") != frozen.at("usedTokens") || approved.at("unknownRes…。
        approved.at("knownUsedTokens") != frozen.at("usedTokens") || approved.at("unknownReservedTokens") != frozen.at("reservedTokens") ||
        // 【逐行批注】 执行当前声明或表达式：budget.at("usedTokens").get<long long>() < frozen.at("usedTokens").get<long long>() …。
        budget.at("usedTokens").get<long long>() < frozen.at("usedTokens").get<long long>() ||
        // 【逐行批注】 调用 denied 完成本行所需操作：budget.at("reservedTokens").get<long long>() < frozen.at("reservedTok…。
        budget.at("reservedTokens").get<long long>() < frozen.at("reservedTokens").get<long long>()) denied();
// 【逐行批注】 结束当前代码块。
    if (budget.contains("limitRequests")) {
        const auto safe = [](const Json& v) { return v.is_number_integer() &&
            (v.is_number_unsigned() ? v.get<unsigned long long>() <= 9007199254740991ULL : v.get<long long>() >= 0); };
        for (const auto* field : {"limitRequests", "httpRequests", "reservedRequests"}) if (!safe(budget.at(field))) denied();
        if (budget.at("limitRequests") != approved.at("limitRequests") || budget.at("limitRequests").get<unsigned long long>() == 0 ||
            budget.at("httpRequests").get<unsigned long long>() + budget.at("reservedRequests").get<unsigned long long>() > budget.at("limitRequests").get<unsigned long long>()) denied();
    }
    if (evaluationEnv("GANGYI_TUTOR_EXPERIMENT")) {
        // 当前执行器在每次原生模型回调前重新校验授权及冻结材料，不只依赖启动时的Python检查。
        const auto expected = evaluationEnv("GANGYI_TUTOR_AUTH_SHA256");
        if (!expected || gangyi::resourceDigest(read(path)) != expected) denied();
        for (const auto* field : {"approvedBy", "approvedAt", "approvalNote"})
            if (!approved.contains(field) || !approved.at(field).is_string() || approved.at(field).get<std::string>().empty()) denied();
        for (const auto& pair : {std::make_pair("manifestPath", "manifestSha256"), std::make_pair("configurationPath", "configurationSha256")})
            if (gangyi::resourceDigest(read(approved.at(pair.first).get<std::string>())) != approved.at(pair.second)) denied();
        if (!approved.at("frozenFiles").is_array() || approved.at("frozenFiles").empty()) denied();
        for (const auto& item : approved.at("frozenFiles"))
            if (gangyi::resourceDigest(read(item.at("path").get<std::string>())) != item.at("sha256")) denied();
    }

}
// 仅开发验收使用：请求前预留输入字节上界、输出及全部SDK故障/兼容重试，未知用量不退款。
// 【逐行批注】 声明数据结构或类型 EvaluationBudget 及其成员接口。
class EvaluationBudget {
    inline static bool storageFailed_ = false;
    inline static std::map<std::string, Json> observedBudgets_;
    static constexpr std::size_t maximum_ = 9007199254740991ULL;
    std::filesystem::path file_;
    std::size_t reservation_ = 0, requestUpper_ = 0, reservedRequests_ = 0;
    std::map<std::string, std::string> previous_;
    static std::size_t count(const Json& value) {
        if (!value.is_number_integer() || (value.is_number_unsigned() ?
            value.get<unsigned long long>() > maximum_ : value.get<long long>() < 0))
            throw gangyi::AIClientError("eval_budget", "预算或用量必须为安全范围内的非负整数");
        const auto result = value.get<unsigned long long>();
        if (result > maximum_) throw gangyi::AIClientError("eval_budget", "预算数字超出安全范围");
        return static_cast<std::size_t>(result);
    }
    static std::size_t add(std::size_t a, std::size_t b) {
        if (a > maximum_ || b > maximum_ - a) throw gangyi::AIClientError("eval_budget", "预算数字溢出");
        return a + b;
    }
    static std::size_t multiply(std::size_t a, std::size_t b) {
        if (a && b > maximum_ / a) throw gangyi::AIClientError("eval_budget", "预算数字溢出");
        return a * b;
    }
    Json read() const {
        try {
            std::ifstream input(file_); Json value; input >> value;
            for (const auto* field : {"limitTokens", "usedTokens", "reservedTokens"}) count(value.at(field));
            for (const auto* field : {"httpRequests", "reservedRequests", "unknownUsageRequests", "limitRequests"})
                if (value.contains(field)) count(value.at(field));
            if (count(value.at("limitTokens")) == 0 || value.value("unexpectedUsage", false) ||
                add(count(value.at("usedTokens")), count(value.at("reservedTokens"))) > count(value.at("limitTokens")))
                throw std::runtime_error("Token预算已耗尽或异常");
            if (value.contains("limitRequests") && (count(value.at("limitRequests")) == 0 ||
                add(count(value.at("httpRequests")), count(value.at("reservedRequests"))) > count(value.at("limitRequests"))))
                throw std::runtime_error("HTTP预算已耗尽或异常");
            const auto key = file_.u8string();
            if (observedBudgets_.count(key)) {
                const auto& previous = observedBudgets_.at(key);
                for (const auto* field : {"usedTokens", "httpRequests", "unknownUsageRequests", "reservedTokens", "reservedRequests"})
                    if (count(value.value(field, Json(0))) < count(previous.value(field, Json(0))))
                        throw std::runtime_error("预算水位被回滚");
                for (const auto* field : {"limitTokens", "limitRequests"})
                    if (value.value(field, Json()) != previous.value(field, Json())) throw std::runtime_error("预算上限被修改");
            }
            return value;
        } catch (...) {
            storageFailed_ = true;
            throw gangyi::AIClientError("eval_budget_storage", "预算账本不可用，停止全部后续请求");
        }
    }
    void write(const Json& value) const {
        // 预留与结算均原子提交；任何写盘失败都保留旧账本并停止之后的调用。
        auto temporary = file_; temporary += ".tmp";
        try {
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            if (!output) throw std::runtime_error("预算临时文件无法打开");
            output << value.dump(2); output.flush(); output.close();
            if (!output) throw std::runtime_error("预算临时文件写入失败");
#ifdef _WIN32
            if (!MoveFileExW(temporary.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                throw std::runtime_error("预算原子提交失败");
#else
            std::filesystem::rename(temporary, file_);
#endif
            observedBudgets_[file_.u8string()] = value;
        } catch (...) {
            storageFailed_ = true;
            throw gangyi::AIClientError("eval_budget_storage", "预算保存失败，停止全部后续请求");
        }
    }
    struct Lock {
#ifdef _WIN32
        HANDLE handle = INVALID_HANDLE_VALUE;
        explicit Lock(const std::filesystem::path& file) {
            const auto lockFile = file.wstring() + L".lock";
            for (int attempt = 0; attempt < 3000; ++attempt) {
                handle = CreateFileW(lockFile.c_str(), GENERIC_READ|GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (handle != INVALID_HANDLE_VALUE) return;
                Sleep(10);
            }
            throw std::runtime_error("验收用量锁暂不可用，未调用模型");
        }
        ~Lock() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
#else
        explicit Lock(const std::filesystem::path&) { throw std::runtime_error("预算验收入口仅用于本机Windows"); }
#endif
    };
public:
    static bool storageFailed() { return storageFailed_; }
    EvaluationBudget(gangyi::Database& db, const gangyi::ChatOptions& options) {
        if (storageFailed_) throw gangyi::AIClientError("eval_budget_storage", "预算已失败，禁止继续请求");
        const auto path = evaluationEnv("GANGYI_EVAL_BUDGET_FILE"); if (!path || !*path) return;
        file_ = std::filesystem::u8path(path);
        if (options.maxTokens <= 0) throw gangyi::AIClientError("eval_budget", "输出上限无效");
        requestUpper_ = add(static_cast<std::size_t>(options.maxTokens), 1024);
        for (const auto& message : options.messages) {
            if (!message.imageDataUrl.empty()) throw gangyi::AIClientError("eval_budget", "当前预算只支持文字，不估算图像额度");
            requestUpper_ = add(requestUpper_, add(message.content.size(), 64));
        }
        int attempts = options.maxAttempts;
        if (attempts <= 0) {
            attempts = 2;
            if (const auto setting = evaluationEnv("AI_RETRY_ATTEMPTS")) {
                std::size_t end = 0; attempts = std::stoi(setting, &end);
                if (end != std::string(setting).size()) throw gangyi::AIClientError("eval_budget", "重试设置无效");
            }
        }
        if (attempts < 1 || attempts > 100) throw gangyi::AIClientError("eval_budget", "SDK重试次数超出预算支持范围");
        reservation_ = multiply(requestUpper_, static_cast<std::size_t>(attempts + 1));
        for (const auto& row : db.myAIRecords("usage")) previous_[row.id] = row.payload;
        Lock lock(file_); auto value = read();
        const auto tokens = add(count(value.at("usedTokens")), count(value.at("reservedTokens")));
        if (reservation_ > count(value.at("limitTokens")) - tokens)
            throw gangyi::AIClientError("eval_budget", "Token预算不足以预留下一次请求");
        if (value.contains("limitRequests")) {
            // 覆盖实际HTTP重试与一次用量参数兼容重试，不把回调数量当HTTP次数。
            reservedRequests_ = static_cast<std::size_t>(attempts + 1);
            const auto requests = add(count(value.at("httpRequests")), count(value.at("reservedRequests")));
            if (reservedRequests_ > count(value.at("limitRequests")) - requests)
                throw gangyi::AIClientError("eval_budget", "HTTP预算不足以预留重试");
            value["reservedRequests"] = add(count(value.at("reservedRequests")), reservedRequests_);
        }
        value["reservedTokens"] = add(count(value.at("reservedTokens")), reservation_); write(value);
    }
    void settle(gangyi::Database& db) {
        if (file_.empty() || reservation_ == 0) return;
        try {
            std::size_t tokens = 0, unknown = 0, requests = 0;
            for (const auto& row : db.myAIRecords("usage")) if (!previous_.count(row.id) || previous_.at(row.id) != row.payload) {
                const auto value = Json::parse(row.payload); ++requests;
                const auto usage = value.value("tokens", Json());
                if (usage.is_object() && usage.contains("total_tokens") && !usage.at("total_tokens").is_null())
                    tokens = add(tokens, count(usage.at("total_tokens")));
                else ++unknown;
            }
            Lock lock(file_); auto value = read();
            const auto held = count(value.at("reservedTokens"));
            if (held < reservation_ || (reservedRequests_ && count(value.at("reservedRequests")) < reservedRequests_))
                throw std::runtime_error("请求预留被修改");
            // 没有可靠HTTP记录时保留全部预留，未知Token用量也不退款。
            value["reservedTokens"] = add(held - reservation_, requests == 0 ? reservation_ : multiply(unknown, requestUpper_));
            value["usedTokens"] = add(count(value.at("usedTokens")), tokens);
            value["httpRequests"] = add(count(value.value("httpRequests", Json(0))), requests);
            if (reservedRequests_)
                value["reservedRequests"] = count(value.at("reservedRequests")) - reservedRequests_ + (requests == 0 ? reservedRequests_ : 0);
            value["unknownUsageRequests"] = add(count(value.value("unknownUsageRequests", Json(0))), unknown);
            if (add(tokens, multiply(unknown, requestUpper_)) > reservation_ || (reservedRequests_ && requests > reservedRequests_))
                value["unexpectedUsage"] = true;
            write(value); reservation_ = 0;
        } catch (...) {
            storageFailed_ = true;
            throw gangyi::AIClientError("eval_budget_storage", "预算无法可靠结算，保留预留并停止后续请求");
        }
    }
};
// 只构造有明确合成来源的组件材料；校验与计算直接调用产品实现。
Json evaluationComponentSetup(const Json& test) {
    const auto fixtures = test.value("componentFixtures", Json::array());
    if (!fixtures.is_array() || fixtures.size() > 8) throw std::invalid_argument("合成组件材料须为至多8项的列表");
    Json media = Json::array(), ids = Json::array(), states = Json::object(), traces = Json::object();
    std::set<std::string> unique;
    for (const auto& fixture : fixtures) {
        const auto id = fixture.at("id").get<std::string>();
        if (id.empty() || id.size() > 100 || !unique.insert(id).second) throw std::invalid_argument("合成组件身份为空或重复");
        auto config = fixture.at("config");
        if (!config.is_object()) throw std::invalid_argument("合成组件配置无效");
        const auto type = config.value("type", "");
        if (type != "sets" && !gangyi::isInteractiveLab(type)) throw std::invalid_argument("合成材料须使用已注册交互，静态图示不能计为操作");
        config["id"] = id; config["title"] = "工程合成组件材料，非学生实际操作";
        media.push_back(config); ids.push_back(id);
        const auto& sequence = fixture.at("states");
        if (!sequence.is_array() || sequence.empty() || sequence.size() > 20) throw std::invalid_argument("合成组件状态须为1至20项");
        Json events = Json::array(); int seq = 0;
        for (const auto& state : sequence) events.push_back({{"seq",++seq},{"kind","change"},{"state",state}});
        states[id] = sequence.back();
        traces[id] = {{"schemaVersion",1},{"contentVersion",1},{"sessionId","synthetic-evaluation"},
            {"totalChanges",seq},{"truncated",false},{"events",events}};
    }
    if (fixtures.empty()) return Json::object();
    const auto content = gangyi::normalizeDeepContent({{"lecture",{{{"id","evaluation-components"},
        {"title","合成操作证据"},{"body","以下配置和操作由工程人员编写，不是真实学生证据。"},
        {"sectionId","concept"},{"mediaIds",ids}}}},{"slides",Json::array()},{"media",media}});
    const Json event = {{"requestId","evaluation-preflight"},{"deepView","lecture"},
        {"contentId","evaluation-components"},{"mediaState",states},{"componentActivities",traces}};
    const auto checked = gangyi::checkedComponentActivities({{"id","eval-lesson"},{"deepContent",content}}, event);
    return {{"content",content},{"event",event},{"validatedActivities",checked},
        {"evidenceSource","synthetic_fixture"},{"studentActivityVerified",false}};
}

Json evaluationQuestions(const Json& test, const Json& componentSetup) {
    const auto& source = test.at("questions");
    if (!source.is_array()) throw std::invalid_argument("评测须提供要预装的题目列表");
    Json questions = Json::array();
    for (const auto& question : source) {
        if (!questions.empty() && !test.value("seedSecond", true)) break;
        if (question.contains("setExercise"))
            questions.push_back(gangyi::checkedSetExerciseQuestion(question, componentSetup.value("content", Json::object())));
        else questions.push_back(question);
    }
    return questions;
}

// 开发验收入口直接调用现有 C++ 主控；不进入安装包。评分标准只来自隔离用例。
// 固定题目和自由目标评测共用提示审计，不改变原始回复、授权或预算边界。
Json evaluationPromptAudit(const gangyi::ChatOptions& options, bool capturePrompts,
                          Json& promptAudit, bool responseStorageFailed) {
    if (responseStorageFailed) throw std::runtime_error("原始回复记录已失败，不能继续实验");
    if (evaluationSearchBlocked) throw gangyi::AIClientError("eval_search_mode", "教学对照要求冻结资料；出现新搜索，停止后续模型请求");
    Json prompt = {{"purpose", options.activity.purpose}, {"inputBytes", 0}};
    prompt["temperature"] = options.temperature; prompt["maxTokens"] = options.maxTokens;
    prompt["timeoutMs"] = options.timeoutMs; prompt["requestModel"] = options.model;
    Json messages = Json::array(); std::size_t bytes = 0;
    for (const auto& message : options.messages) {
        bytes += message.content.size(); messages.push_back({{"role", message.role}, {"content", message.content}});
    }
    prompt["inputBytes"] = bytes;
    if (capturePrompts) prompt["messages"] = messages;
    promptAudit.push_back(std::move(prompt));
    return messages;
}

// 流式片段逐条落盘；完整、异常及未知用量沿用同一预算结算实现。
gangyi::AIResult evaluationModelResponse(gangyi::Database& db, const gangyi::ChatOptions& options,
    const std::function<bool(const std::string&)>& sink, const Json& messages, Json& usage,
    const std::function<void(const Json&)>& recordResponse) {
    const auto start = std::chrono::steady_clock::now();
    if (const auto limit=evaluationEnv("GANGYI_EVAL_MAX_CALLS"))
        if (usage.size()>=static_cast<std::size_t>(std::stoul(limit)))
            throw gangyi::AIClientError("eval_call_limit","本次协议复核的请求次数已用完，未继续调用模型");
    auto requestOptions=options;
    if (const auto limit=evaluationEnv("GANGYI_EVAL_MAX_OUTPUT_TOKENS"))
        requestOptions.maxTokens=std::min(options.maxTokens,std::stoi(limit));
    const std::string endpoint = evaluationEnv("AI_BASE_URL") ? evaluationEnv("AI_BASE_URL") : "";
    validateEvaluationAuthorization(endpoint);
    if (const auto mode = evaluationEnv("GANGYI_EVAL_MODE"); mode && std::string(mode) == "live" &&
        (evaluationEnv("GANGYI_EVAL_MAX_OUTPUT_TOKENS") || options.maxTokens != requestOptions.maxTokens))
        throw gangyi::AIClientError("eval_authorization", "真实对照禁止缩减产品输出上限");
    gangyi::AIClient client; gangyi::AIResult response;
    EvaluationBudget budget(db,requestOptions);
    std::string partial;
    const auto capture = [&](const std::string& chunk) {
        recordResponse({{"kind", "chunk"}, {"text", chunk}, {"promptSha256", gangyi::resourceDigest(messages.dump())}});
        partial += chunk; return sink(chunk);
    };
    try { response = client.chatStream(requestOptions, capture); }
    catch (...) { recordResponse({{"rawResponse", partial}, {"partial", true}, {"completed", false},
        {"promptSha256", gangyi::resourceDigest(messages.dump())}}); budget.settle(db); usage.push_back({{"model", options.model}, {"tokenUsage", nullptr}, {"failed", true},
        {"durationMs", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count()}}); throw; }
    recordResponse({{"rawResponse", response.content}, {"partial", false}, {"completed", true}, {"model", response.model},
        {"usage", response.tokenUsage}, {"promptSha256", gangyi::resourceDigest(messages.dump())}});
    budget.settle(db);
    usage.push_back({{"model", response.model}, {"tokenUsage", response.tokenUsage},
        {"durationMs", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count()}});
    return response;
}

// 自由目标评测只提交产品事件；课程和题目必须由正式主控保存。
int evaluateFreeGoal(const Json& test, const char* databasePath, const char* outputName) {
    for (const auto* field : {"questions", "concept", "componentFixtures", "libraryDatabase", "fixtureMode"})
        if (test.contains(field)) throw std::invalid_argument("自由目标入口不接受预装教学材料或固定模型演示");
    const auto goal = test.at("goal").get<std::string>();
    if (goal.find_first_not_of(" \t\r\n") == std::string::npos)
        throw std::invalid_argument("请填写自由学习目标");
    const auto outputPath = std::filesystem::absolute(std::filesystem::u8path(outputName)).lexically_normal();
    const auto databaseFile = std::filesystem::absolute(std::filesystem::u8path(databasePath)).lexically_normal();
    auto responsePath = outputPath; responsePath += ".responses.jsonl";
    const auto resumeValue = evaluationEnv("GANGYI_EVAL_RESUME");
    const bool resume = resumeValue && std::string(resumeValue) == "1";
    const auto readFile = [](const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("评测恢复文件不存在或不可读");
        return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    };
    Json previous = Json::object();
    std::string journalContent;
    const auto caseDigest = gangyi::resourceDigest(test.dump());
    const Json identity = {{"caseSha256", caseDigest}, {"databasePath", databaseFile.u8string()},
        {"outputPath", outputPath.u8string()}, {"rawResponsesPath", responsePath.u8string()},
        {"initialSeededCourseCount", 0}, {"initialSeededQuestionCount", 0}};
    if (resume) {
        if (!std::filesystem::exists(databaseFile)) throw std::invalid_argument("恢复数据库不存在");
        previous = Json::parse(readFile(outputPath));
        journalContent = readFile(responsePath);
        const auto recordedBytes = previous.at("rawResponsesBytes").get<std::size_t>();
        if (previous.value("schema", "") != "free-goal-evaluation-v2" ||
            previous.value("experimentCaseSha256", "") != caseDigest || previous.at("identity") != identity ||
            !previous.at("turns").is_array() || recordedBytes > journalContent.size() ||
            gangyi::resourceDigest(journalContent.substr(0, recordedBytes)) != previous.at("rawResponsesSha256"))
            throw std::invalid_argument("恢复检查点、用例、路径或原始回复记录不匹配");
        if (!journalContent.empty() && journalContent.back() != '\n')
            throw std::invalid_argument("原始回复日志末行不完整，保留证据并停止恢复");
    } else if (std::filesystem::exists(databaseFile) || std::filesystem::exists(outputPath) ||
               std::filesystem::exists(responsePath)) {
        throw std::invalid_argument("自由目标评测需要新的隔离数据库和输出路径，恢复请显式设置 GANGYI_EVAL_RESUME=1");
    }
    gangyi::Database db; db.open(databasePath);
    if (resume) {
        if (Json::parse(db.profileMeta("free-goal-evaluation-identity")) != identity)
            throw std::invalid_argument("数据库不是该检查点创建的自由目标隔离数据库");
    } else {
        db.migrate();
        if (!db.listCourses().empty()) throw std::runtime_error("隔离数据库含已有课程，拒绝作为自由目标起点");
        db.setProfileMeta("free-goal-evaluation-identity", identity.dump());
        db.setProfileMeta("free-goal-evaluation-resume-count", "0");
    }
    gangyi::AIActivity::configureUsage(databasePath);
    gangyi::AgentAccess access{"local-profile", {}};
    Json usage = Json::array(), audit = Json::array(), turns = Json::array();
    std::string courseId, lessonId, latestTaskId;
    if (resume) {
        turns = previous.at("turns");
        access.courseIds = previous.at("courseIds").get<std::vector<std::string>>();
        lessonId = previous.at("lessonId"); latestTaskId = previous.at("latestTaskId");
        courseId = previous.at("courseId");
        for (const auto& id : access.courseIds)
            if (!db.getCourse(id)) throw std::invalid_argument("检查点课程在数据库中不存在");
        for (const auto& turn : turns) {
            const auto& old = turn.at("task"); const auto row = db.getClassroomActivity(old.at("id"));
            if (!row || row->kind != "agent-task") throw std::invalid_argument("检查点任务在数据库中不存在");
            const auto current = Json::parse(row->payload);
            if (current.value("scopeId", "") != access.scopeId || current.at("event") != old.at("event") ||
                current.value("controlVersion", 0) < old.value("controlVersion", 0) ||
                current.value("seq", 0) < old.value("seq", 0))
                throw std::invalid_argument("检查点任务身份或数据库执行进度不匹配");
        }
        std::istringstream records(journalContent); std::string line;
        while (std::getline(records, line)) {
            const auto record = Json::parse(line);
            if (record.value("type", "") == "prompt_audit") audit.push_back(record.at("audit"));
        }
        // 数据库可能已保存检查点之后的请求；从真实 HTTP 记录恢复，绝不回滚预算或清零用量。
        for (const auto& row : db.myAIRecords("usage")) {
            const auto request = Json::parse(row.payload);
            usage.push_back({{"model", request.value("model", "")}, {"tokenUsage", request.value("tokens", Json())},
                {"durationMs", request.value("durationMs", 0)}, {"failed", request.value("status", "") != "completed"},
                {"recoveredHttpRecord", true}, {"httpRequestId", row.id}});
        }
    }
    int resumeCount = 0;
    if (resume) {
        // 恢复次数来自数据库，不能因检查点落后而倒退。
        db.savepoint([&] {
            resumeCount = Json::parse(db.profileMeta("free-goal-evaluation-resume-count")).get<int>() + 1;
            db.setProfileMeta("free-goal-evaluation-resume-count", std::to_string(resumeCount));
        });
    }
    std::ofstream journal(responsePath, std::ios::binary | std::ios::app);
    if (!journal) throw std::runtime_error("无法创建原始模型回复记录");
    bool storageFailed = false;
    const auto record = [&](const Json& value) {
        journal << value.dump() << '\n'; journal.flush();
        if (!journal) { storageFailed = true; throw std::runtime_error("原始模型回复保存失败"); }
    };
    gangyi::LearningAgent agent(databasePath, [&](const gangyi::ChatOptions& options,
            const std::function<bool(const std::string&)>& sink) {
        const auto messages = evaluationPromptAudit(options, test.value("capturePrompts", false), audit, storageFailed);
        record({{"type", "prompt_audit"}, {"audit", audit.back()}});
        return evaluationModelResponse(db, options, sink, messages, usage, record);
    });
    gangyi::registerAgentLessonTools(agent);
    const auto checkpoint = [&] {
        Json lessons = Json::array(), lessonViews = Json::array(), requests = Json::array(), interactions = Json::array();
        for (const auto& id : access.courseIds)
            for (const auto& row : db.listClassroomActivities(id))
                if (row.kind == "agent-lesson") {
                    const auto lesson = Json::parse(row.payload); lessons.push_back(lesson);
                    if (lesson.value("entered", false)) lessonViews.push_back(gangyi::agentLessonView(db, access, row.id));
                }
        for (const auto& row : db.myAIRecords("usage")) {
            auto request = Json::parse(row.payload); request["id"] = row.id; requests.push_back(request);
        }
        for (const auto& row : db.listInteractions())
            interactions.push_back({{"id", row.id}, {"kind", row.kind}, {"payload", Json::parse(row.payload)}});
        journal.flush();
        const auto journalBytes = readFile(responsePath);
        const Json result = {{"schema", "free-goal-evaluation-v2"}, {"identity", identity},
            {"resumeCount", resumeCount},
            {"courseId", courseId}, {"latestTaskId", latestTaskId},
            {"rawResponsesBytes", journalBytes.size()}, {"rawResponsesSha256", gangyi::resourceDigest(journalBytes)}, {"caseId", test.at("id")},
            {"goal", goal}, {"initialSeededCourseCount", 0}, {"initialSeededQuestionCount", 0},
            {"courseIds", access.courseIds}, {"lessonId", lessonId}, {"lessons", lessons}, {"lessonViews", lessonViews},
            {"turns", turns}, {"usage", usage}, {"httpRequests", requests}, {"httpRequestCount", requests.size()},
            {"interactions", interactions}, {"promptAudit", audit}, {"rawResponsesPath", responsePath.u8string()},
            {"experimentCaseSha256", gangyi::resourceDigest(test.dump())}};
        auto temporary = outputPath; temporary += ".tmp";
        { std::ofstream output(temporary, std::ios::binary); output << result.dump(2); output.flush();
          if (!output) throw std::runtime_error("自由目标评测检查点写入失败"); }
#ifdef _WIN32
        if (!MoveFileExW(temporary.c_str(), outputPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("自由目标评测检查点替换失败");
#else
        std::filesystem::rename(temporary, outputPath);
#endif
    };
    Json events = Json::array({{{"type", "plan_course"}, {"goal", goal}, {"mode", test.value("mode", "deep")}}});
    for (const auto& event : test.value("turns", Json::array())) events.push_back(event);
    if (turns.size() > events.size()) throw std::invalid_argument("检查点轮次数超过当前用例");
    const auto completedTurns = turns.size();
    std::size_t stopAfterTurns = 0;
    if (const auto stop = evaluationEnv("GANGYI_EVAL_STOP_AFTER_TURNS")) {
        const std::string value(stop); std::size_t parsed = 0;
        stopAfterTurns = std::stoull(value, &parsed);
        if (parsed != value.size() || stopAfterTurns == 0 || value.front() == '-')
            throw std::invalid_argument("检查点停止轮次必须是正整数");
    }
    checkpoint();
    int index = 0;
    for (auto event : events) {
        if (static_cast<std::size_t>(index) < completedTurns) { ++index; continue; }
        if (stopAfterTurns && static_cast<std::size_t>(index) >= stopAfterTurns) break;
        const auto processMode = event.value("process", "complete");
        if (processMode != "complete" && processMode != "quantum" && processMode != "none")
            throw std::invalid_argument("评测执行方式只能为 complete、quantum 或 none");
        event.erase("process");
        if (event.contains("requestId")) throw std::invalid_argument("评测轮次请求标识由入口生成");
        event["requestId"] = "free-goal-turn-" + std::to_string(index++);
        if (event.value("courseId", "") == "$generated") {
            if (courseId.empty()) throw std::runtime_error("主控尚未保存课程，不能绑定后续事件");
            event["courseId"] = courseId;
        }
        if (event.value("topicId", "") == "$first") {
            const auto outline = gangyi::agentOutline(db, access, event.at("courseId"));
            event["topicId"] = outline.at("courseStructure").at(0).at("topics").at(0).at("id");
        }
        if (event.value("lessonId", "") == "$latest") {
            if (lessonId.empty()) throw std::runtime_error("主控尚未保存课时，不能绑定后续事件");
            event["lessonId"] = lessonId;
        }
        if (event.value("sectionId", "") == "$latestQuestion") {
            const auto row = db.getClassroomActivity(event.at("lessonId"));
            if (!row) throw std::runtime_error("作答课时不存在");
            const auto lesson = Json::parse(row->payload);
            bool found = false;
            for (auto it = lesson.at("sections").rbegin(); it != lesson.at("sections").rend(); ++it)
                if (it->value("kind", "") == "question") {
                    event["sectionId"] = it->at("id"); event["sectionVersion"] = it->at("version");
                    found = true; break;
                }
            if (!found) throw std::runtime_error("主控尚未保存题目，不能提交预装作答");
        }
        Json task;
        if (event.at("type") == "control") {
            if (event.value("taskId", "") == "$latest") {
                if (latestTaskId.empty()) throw std::runtime_error("尚无可控制的主控任务");
                event["taskId"] = latestTaskId;
            }
            // 控制操作和回执在同一保存点提交，进程退出后重放不会再次推进控制版本。
            const auto receiptKey = "free-goal-control:" + event.at("requestId").get<std::string>();
            db.savepoint([&] {
                const auto receipt = db.profileMeta(receiptKey);
                if (receipt.empty()) {
                    task = gangyi::agentControl(db, access, event);
                    db.setProfileMeta(receiptKey, Json{{"operation", event}, {"taskId", task.at("id")}}.dump());
                } else {
                    const auto saved = Json::parse(receipt);
                    if (saved.at("operation") != event) throw std::invalid_argument("恢复控制操作与已有回执不匹配");
                    task = gangyi::agentView(db, access, saved.at("taskId"));
                }
            });
        } else {
            // 进入课堂沿用产品入口，保留访问记录、首次教学去重与备课接管规则。
            task = event.at("type") == "lesson_start" ? gangyi::agentStartLesson(db, access, event) :
                gangyi::agentSubmit(db, access, event);
        }
        latestTaskId = task.at("id");
        const bool mayProcess = event.at("type") != "control" ||
            event.value("command", "") == "resume" || event.value("command", "") == "retry";
        if (mayProcess && processMode == "quantum") agent.processQuantum(db, latestTaskId);
        else if (mayProcess && processMode == "complete") agent.process(db, latestTaskId);
        const auto row = db.getClassroomActivity(task.at("id"));
        if (!row) throw std::runtime_error("主控任务未保存");
        task = Json::parse(row->payload);
        if (task.value("course", Json()).is_object()) {
            const auto id = task.at("course").at("id").get<std::string>();
            if (!db.getCourse(id)) throw std::runtime_error("课程回执与实际保存结果不一致");
            courseId = id;
            if (std::find(access.courseIds.begin(), access.courseIds.end(), id) == access.courseIds.end())
                access.courseIds.push_back(id);
        }
        if (task.value("lesson", Json()).is_object()) {
            const auto id = task.at("lesson").at("id").get<std::string>();
            const auto lesson = db.getClassroomActivity(id);
            if (!lesson || lesson->kind != "agent-lesson" || lesson->courseId != courseId)
                throw std::runtime_error("课时回执与实际课程保存结果不一致");
            lessonId = id;
        }
        gangyi::agentExposeTask(db, access, {{"taskId", task.at("id")}, {"seq", task.at("seq")}, {"complete", true}});
        Json displayed = Json::array();
        if (!lessonId.empty()) {
            const auto saved = Json::parse(db.getClassroomActivity(lessonId)->payload);
            if (saved.value("entered", false) && saved.at("status") == "ready") {
                Json evaluations = Json::array();
                for (const auto& section : saved.at("sections"))
                    displayed.push_back({{"id", section.at("id")}, {"version", section.at("version")}});
                const auto view = gangyi::agentLessonView(db, access, lessonId);
                for (const auto& evaluation : view.at("evaluations"))
                    if (!evaluation.value("feedback", "").empty())
                        evaluations.push_back({{"id", evaluation.at("id")},
                            {"feedback", evaluation.at("feedback")}, {"complete", true}});
                // 此入口模拟完整阅读已保存课时；不把备课完成当成学生已经看见。
                gangyi::agentExposeTask(db, access, {{"lessonId", lessonId}, {"sections", displayed},
                    {"evaluations", evaluations}, {"complete", true}});
            }
        }
        turns.push_back({{"operation", event}, {"processMode", processMode},
            {"event", task.at("event")}, {"task", task}, {"displayedSections", displayed},
            {"currentInputs", gangyi::agentContext(db, access, task.at("event")).at("currentInputs")}});
        checkpoint();
        if (storageFailed || EvaluationBudget::storageFailed() || evaluationAuthorizationBlocked || evaluationSearchBlocked)
            throw std::runtime_error("自由目标评测审计或授权检查失败，停止后续请求");
        if (task.at("status") == "failed" || task.at("status") == "superseded") {
            // 失败后仅允许用例显式控制原任务；不能自动新建任务冒充恢复成功。
            if (static_cast<std::size_t>(index) >= events.size() || events.at(index).value("type", "") != "control") break;
        }
    }
    return 0;
}

// 【逐行批注】 定义函数 main，执行该函数声明的职责。
#ifdef _WIN32
int wmain(int argc, wchar_t** wideArgv) {
    std::vector<std::string> arguments;
    for (int index = 0; index < argc; ++index) arguments.push_back(evaluationUtf8(wideArgv[index]));
    std::vector<char*> pointers;
    for (auto& argument : arguments) pointers.push_back(argument.data());
    char** argv = pointers.data();
#else
int main(int argc, char** argv) {
#endif
    // 【逐行批注】 开始可能抛出异常的保护代码块。
    try {
        if (argc == 2 && std::string(argv[1]) == "--interactive-capabilities") {
            std::cout << gangyi::interactiveCapabilities().dump(2) << std::endl; return 0;
        }
        if (argc == 3 && std::string(argv[1]) == "--inspect-component-fixtures") {
            std::ifstream input(std::filesystem::u8path(argv[2])); Json source; input >> source;
            Json rows = Json::array(); bool valid = true;
            for (const auto& test : source.at("cases")) {
                try {
                    auto setup = evaluationComponentSetup(test);
                    Json row = {{"caseId", test.at("id")}, {"valid", true}};
                    if (test.contains("questions")) row["checkedQuestions"] = evaluationQuestions(test, setup).size();
                    row["setup"] = std::move(setup);
                    rows.push_back(std::move(row));
                }
                catch (const std::exception& error) {
                    valid = false; rows.push_back({{"caseId",test.value("id", "")},{"valid",false},{"error",error.what()}});
                }
            }
            std::cout << Json{{"valid",valid},{"httpRequests",0},{"cases",rows}}.dump(2) << std::endl;
            return valid ? 0 : 1;
        }
        // 【逐行批注】 判断条件 (argc == 2 && std::string(argv[1]) == "--check-live-authorizatio…，成立时执行对应分支。
        if (argc == 3 && std::string(argv[1]) == "--normalize-evaluation-endpoint") {
            std::cout << evaluationChatEndpoint(argv[2]); return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--check-live-authorization") {
            // 【逐行批注】 计算右侧结果并写入 auto endpoint，更新当前运行状态。
            const auto endpoint = evaluationEnv("AI_BASE_URL");
            // 【逐行批注】 调用 validateEvaluationAuthorization 完成本行所需操作：validateEvaluationAuthorization(endpoint ? endpoint : "");。
            validateEvaluationAuthorization(endpoint ? endpoint : "");
            // 【逐行批注】 执行当前声明或表达式：std::cout << "{\"authorized\":true,\"httpRequests\":0}" << std::endl; return 0;。
            std::cout << "{\"authorized\":true,\"httpRequests\":0}" << std::endl; return 0;
        // 【逐行批注】 结束当前代码块。
        }
        // 【逐行批注】 判断条件 (argc == 2 && std::string(argv[1]) == "--check-live-search-block…，成立时执行对应分支。
        if (argc == 2 && std::string(argv[1]) == "--check-live-search-block") {
            // 【逐行批注】 计算右侧结果并写入 auto* handle，更新当前运行状态。
            auto* handle = curl_easy_init();
            // 【逐行批注】 调用 curl_easy_setopt 完成本行所需操作：curl_easy_setopt(handle, CURLOPT_URL, "http://127.0.0.1:9/v1/tools/se…。
            curl_easy_setopt(handle, CURLOPT_URL, "http://127.0.0.1:9/v1/tools/search");
            // 【逐行批注】 计算右侧结果并写入 auto result，更新当前运行状态。
            const auto result = __wrap_curl_easy_perform(handle); curl_easy_cleanup(handle);
            // 【逐行批注】 判断条件 (result != CURLE_ABORTED_BY_CALLBACK || !evaluationSearchBlocked…，成立时执行对应分支。
            if (result != CURLE_ABORTED_BY_CALLBACK || !evaluationSearchBlocked) return 1;
            // 【逐行批注】 执行当前声明或表达式：std::cout << "{\"searchBlocked\":true,\"httpRequests\":0}" << std::endl; return 0;。
            std::cout << "{\"searchBlocked\":true,\"httpRequests\":0}" << std::endl; return 0;
        // 【逐行批注】 结束当前代码块。
        }
        // 【逐行批注】 判断条件 (argc == 3 && std::string(argv[1]) == "--budget-self-test") {，成立时执行对应分支。
        if (argc == 3 && std::string(argv[1]) == "--budget-self-test") {
            // 免费重现旧版本请求ID更新、未知用量和请求前预算拦截。
            // 【逐行批注】 计算右侧结果并写入 auto folder，更新当前运行状态。
            const auto folder = std::filesystem::u8path(argv[2]);
            // 【逐行批注】 判断条件 (!std::filesystem::create_directory(folder)) throw std::runtime_…，成立时执行对应分支。
            if (!std::filesystem::create_directory(folder)) throw std::runtime_error("预算夹具目录已存在");
            // 【逐行批注】 计算右侧结果并写入 auto budgetPath，更新当前运行状态。
            const auto budgetPath = folder / "budget.json";
            // 【逐行批注】 调用 file 完成本行所需操作：{ std::ofstream file(budgetPath); file << Json{{"limitTokens", 100000…。
            { std::ofstream file(budgetPath); file << Json{{"limitTokens", 100000}, {"usedTokens", 0}, {"reservedTokens", 0}}.dump(); }
// 【逐行批注】 处理条件编译指令：#ifdef _WIN32。
#ifdef _WIN32
            // 【逐行批注】 调用 _putenv_s 完成本行所需操作：_putenv_s("GANGYI_EVAL_BUDGET_FILE", budgetPath.u8string().c_str());。
            _putenv_s("GANGYI_EVAL_BUDGET_FILE", budgetPath.u8string().c_str());
// 【逐行批注】 处理条件编译指令：#endif。
#endif
            // 【逐行批注】 执行当前声明或表达式：gangyi::Database fixture; fixture.open((folder / "isolated.db").u8string()); fixture…。
            gangyi::Database fixture; fixture.open((folder / "isolated.db").u8string()); fixture.migrate();
            // 【逐行批注】 计算右侧结果并写入 auto save，更新当前运行状态。
            const auto save = [&](Json tokens) {
                // 【逐行批注】 计算右侧结果并写入 auto previous，更新当前运行状态。
                const auto previous = fixture.myAIRecord("usage:legacy-task:1");
                // 【逐行批注】 判断条件 (!fixture.saveMyAIRecord({"usage:legacy-task:1", "usage", Json{{…，成立时执行对应分支。
                if (!fixture.saveMyAIRecord({"usage:legacy-task:1", "usage", Json{{"tokens", tokens}}.dump(), "2026-10-14", 0}, previous ? previous->version : 0))
                    // 【逐行批注】 检测到错误情形时抛出异常：throw std::runtime_error("预算夹具用量未保存");。
                    throw std::runtime_error("预算夹具用量未保存");
            // 【逐行批注】 执行当前声明或表达式：};。
            };
            // 【逐行批注】 调用 save 完成本行所需操作：save({{"total_tokens", 5}});。
            save({{"total_tokens", 5}});
            // 【逐行批注】 计算右侧结果并写入 gangyi::ChatOptions options; options.maxToke…，更新当前运行状态。
            gangyi::ChatOptions options; options.maxTokens = 1;
            // 【逐行批注】 调用 budget、save 完成本行所需操作：{ EvaluationBudget budget(fixture, options); save({{"total_tokens", 1…。
            { EvaluationBudget budget(fixture, options); save({{"total_tokens", 11}}); budget.settle(fixture); }
            // 【逐行批注】 调用 budget、save 完成本行所需操作：{ EvaluationBudget budget(fixture, options); save(nullptr); budget.se…。
            { EvaluationBudget budget(fixture, options); save(nullptr); budget.settle(fixture); }
            // 【逐行批注】 计算右侧结果并写入 options.maxTokens，更新当前运行状态。
            options.maxTokens = 100000; bool rejected = false;
            // 【逐行批注】 开始可能抛出异常的保护代码块。
            try { EvaluationBudget budget(fixture, options); } catch (const gangyi::AIClientError& error) { rejected = error.errorType == "eval_budget"; }
            // 【逐行批注】 调用 file 完成本行所需操作：Json value; { std::ifstream file(budgetPath); file >> value; }。
            Json value; { std::ifstream file(budgetPath); file >> value; }
            // 【逐行批注】 判断条件 (!rejected || value.at("usedTokens") != 11 || value.at("reserved…，成立时执行对应分支。
            if (!rejected || value.at("usedTokens") != 11 || value.at("reservedTokens") != 1025 ||
                // 【逐行批注】 执行当前声明或表达式：value.at("httpRequests") != 2 || value.at("unknownUsageRequests") != 1)。
                value.at("httpRequests") != 2 || value.at("unknownUsageRequests") != 1)
                // 【逐行批注】 检测到错误情形时抛出异常：throw std::runtime_error("预算统计或请求前拦截不符合预期");。
                throw std::runtime_error("预算统计或请求前拦截不符合预期");
            // 【逐行批注】 执行当前声明或表达式：std::cout << "预算回归通过：旧ID更新计入、未知额度保留、超额请求未执行。\n";。
            std::cout << "预算回归通过：旧ID更新计入、未知额度保留、超额请求未执行。\n";
            // 【逐行批注】 结束当前函数并返回结果：return 0;。
            return 0;
        // 【逐行批注】 结束当前代码块。
        }
        // 【逐行批注】 判断条件 (argc != 4) throw std::invalid_argument("参数：用例JSON 隔离数据库 输出JSON"…，成立时执行对应分支。
        if (argc != 4) throw std::invalid_argument("参数：用例JSON 隔离数据库 输出JSON");
        // 【逐行批注】 声明对象 input，并通过构造函数初始化其状态。
        std::ifstream input(std::filesystem::u8path(argv[1])); Json test; input >> test;
        if (test.value("entry", "") == "free_goal") return evaluateFreeGoal(test, argv[2], argv[3]);
        const auto componentSetup = evaluationComponentSetup(test);
        const auto seededQuestions = evaluationQuestions(test, componentSetup);
        // 【逐行批注】 执行当前声明或表达式：gangyi::Database db; db.open(argv[2]); db.migrate();。
        gangyi::Database db; db.open(argv[2]); db.migrate();
        // 【逐行批注】 调用 configureUsage 完成本行所需操作：gangyi::AIActivity::configureUsage(argv[2]);。
        gangyi::AIActivity::configureUsage(argv[2]);
        // 【逐行批注】 判断条件 (test.contains("preferences"))，成立时执行对应分支。
        if (test.contains("preferences"))
            // 【逐行批注】 执行当前声明或表达式：db.saveMyAIRecord({"preferences", "preferences", test.at("preferences").dump(), "202…。
            db.saveMyAIRecord({"preferences", "preferences", test.at("preferences").dump(), "2026-10-13", 0}, 0);
        // 【逐行批注】 执行当前声明或表达式：const gangyi::AgentAccess access{"local-profile", {"eval-course"}};。
        const gangyi::AgentAccess access{"local-profile", {"eval-course"}};
        // 【逐行批注】 计算右侧结果并写入 std::string lessonId，更新当前运行状态。
        const std::string lessonId = "eval-lesson", courseId = "eval-course";
        // 【逐行批注】 计算右侧结果并写入 bool resumeExisting，更新当前运行状态。
        const bool resumeExisting = evaluationEnv("GANGYI_EVAL_RESUME") && db.getClassroomActivity(lessonId).has_value();
        // 【逐行批注】 判断条件 (!resumeExisting) {，成立时执行对应分支。
        if (!resumeExisting) {
        // 【逐行批注】 执行当前声明或表达式：db.insert(gangyi::Course{courseId, access.scopeId, {}, test.at("title"), "deep", tes…。
        db.insert(gangyi::Course{courseId, access.scopeId, {}, test.at("title"), "deep", test.at("title"),
            // 【逐行批注】 执行当前声明或表达式：{}, "ai", "active", "2026-10-13", "2026-10-13"});。
            {}, "ai", "active", "2026-10-13", "2026-10-13"});
        if (test.contains("subject")) {
            // 学科来自合成评测材料的显式元数据，不从问题文本猜测或覆盖真实课程。
            auto outline = Json{{"subject", test.at("subject")}};
            if (!test.value("componentFixtures", Json::array()).empty()) outline["pedagogy"] = "deep-v1";
            db.insert(gangyi::CourseSnapshot{"eval-outline", courseId, 1, outline.dump(), "2026-11-17"});
        }
        // 两版从同一已保存来源复制固定原文，避免资料变化影响同协议对照。
        // 【逐行批注】 判断条件 (test.value("libraryDatabase", Json()).is_string()) {，成立时执行对应分支。
        if (test.value("libraryDatabase", Json()).is_string()) {
            // 【逐行批注】 执行当前声明或表达式：gangyi::Database sources; sources.open(test.at("libraryDatabase").get<std::string>()…。
            gangyi::Database sources; sources.open(test.at("libraryDatabase").get<std::string>());
            // 【逐行批注】 计算右侧结果并写入 auto ids，更新当前运行状态。
            const auto ids = test.at("librarySourceIds").get<std::vector<std::string>>();
            // 【逐行批注】 按循环规则重复处理：for (const auto& id : ids) {。
            for (const auto& id : ids) {
                // 【逐行批注】 计算右侧结果并写入 auto source，更新当前运行状态。
                const auto source = sources.myAIRecord(id);
                // 【逐行批注】 判断条件 (!source || source->kind != "library-source") throw std::runtime…，成立时执行对应分支。
                if (!source || source->kind != "library-source") throw std::runtime_error("验收原文来源不存在");
                // 【逐行批注】 计算右侧结果并写入 payload，更新当前运行状态。
                auto payload = Json::parse(source->payload); payload["courseIds"] = {courseId};
                // 【逐行批注】 计算右侧结果并写入 auto snapshot，更新当前运行状态。
                const auto snapshot = sources.myAIRecord(payload.at("snapshotId"));
                // 【逐行批注】 判断条件 (!snapshot || snapshot->kind != "library-snapshot") throw std::r…，成立时执行对应分支。
                if (!snapshot || snapshot->kind != "library-snapshot") throw std::runtime_error("验收原文尚未读取");
                // 【逐行批注】 执行当前声明或表达式：db.saveMyAIRecord({source->id, source->kind, payload.dump(), source->updatedAt, 0}, …。
                db.saveMyAIRecord({source->id, source->kind, payload.dump(), source->updatedAt, 0}, 0);
                // 【逐行批注】 执行当前声明或表达式：db.saveMyAIRecord({snapshot->id, snapshot->kind, snapshot->payload, snapshot->update…。
                db.saveMyAIRecord({snapshot->id, snapshot->kind, snapshot->payload, snapshot->updatedAt, 0}, 0);
            // 【逐行批注】 结束当前代码块。
            }
        // 【逐行批注】 结束当前代码块。
        }
        // 【逐行批注】 计算右侧结果并写入 Json sections，更新当前运行状态。
        Json sections = Json::array();
        // 【逐行批注】 执行当前声明或表达式：sections.push_back({{"id", "concept"}, {"kind", "explanation"}, {"title", "学过的相关概念"},。
        sections.push_back({{"id", "concept"}, {"kind", "explanation"}, {"title", "学过的相关概念"},
            // 【逐行批注】 执行当前声明或表达式：{"body", test.at("concept")}, {"version", 1}, {"helpType", "explanation"}});。
            {"body", test.at("concept")}, {"version", 1}, {"helpType", "explanation"}});
        // 【逐行批注】 计算右侧结果并写入 int index，更新当前运行状态。
        int index = 0;
        // 【逐行批注】 按循环规则重复处理：for (const auto& question : test.at("questions")) {。
        for (const auto& question : seededQuestions) {
            // 【逐行批注】 判断条件 (index > 0 && !test.value("seedSecond", true)) break;，成立时执行对应分支。
            // 【逐行批注】 计算右侧结果并写入 auto id，更新当前运行状态。
            const auto id = "question-" + std::to_string(index++);
            // 【逐行批注】 执行当前声明或表达式：sections.push_back({{"id", id}, {"kind", "question"}, {"title", "实际作答"}, {"questionK…。
            sections.push_back({{"id", id}, {"kind", "question"}, {"title", "实际作答"}, {"questionKind", "practice"},
                // 【逐行批注】 调用 teachingQuestionIdentity 完成本行所需操作：{"version", 1}, {"question", question}, {"questionId", gangyi::teachi…。
                {"version", 1}, {"question", question}, {"questionId", gangyi::teachingQuestionIdentity(courseId, question)}});
        // 【逐行批注】 结束当前代码块。
        }
        // 【逐行批注】 计算右侧结果并写入 Json lesson，更新当前运行状态。
        Json lesson = {{"id", lessonId}, {"scopeId", access.scopeId}, {"courseId", courseId}, {"title", test.at("title")},
            // 【逐行批注】 执行当前声明或表达式：{"purpose", "依据真实回答诊断并安排独立复练"}, {"status", "ready"}, {"entered", true},。
            {"purpose", "依据真实回答诊断并安排独立复练"}, {"status", "ready"}, {"entered", true},
            // 【逐行批注】 执行当前声明或表达式：{"version", 1}, {"model", "预编验收材料"}, {"updatedAt", "2026-10-13"}, {"sections", secti…。
            {"version", 1}, {"model", "预编验收材料"}, {"updatedAt", "2026-10-13"}, {"sections", sections},
            // 【逐行批注】 执行当前声明或表达式：{"sourceLearningVersion", db.learningRevision()}, {"teachingFocus", {{"practiceSecti…。
            {"sourceLearningVersion", db.learningRevision()}, {"teachingFocus", {{"practiceSectionId", "question-0"}}}};
        // 【逐行批注】 执行当前声明或表达式：db.upsert(gangyi::ClassroomActivity{lessonId, courseId, "agent-lesson", lesson.dump(…。
        if (!componentSetup.empty()) lesson["deepContent"] = componentSetup.at("content");
        db.upsert(gangyi::ClassroomActivity{lessonId, courseId, "agent-lesson", lesson.dump(), "2026-10-13", 0, 0});
        // 【逐行批注】 调用 agentExposeTask 完成本行所需操作：gangyi::agentExposeTask(db, access, {{"lessonId", lessonId}, {"sectio…。
        gangyi::agentExposeTask(db, access, {{"lessonId", lessonId}, {"sections", {{{"id", "concept"}, {"version", 1}}}}});
        // 【逐行批注】 结束当前代码块。
        }
        // 【逐行批注】 计算右侧结果并写入 auto runStarted，更新当前运行状态。
        const auto runStarted = std::chrono::steady_clock::now();
        auto responsePath = std::filesystem::u8path(argv[3]); responsePath += ".responses.jsonl";
        if (std::filesystem::exists(responsePath) && !resumeExisting) throw std::runtime_error("原始回复记录已存在，拒绝覆盖");
        std::ofstream responseJournal(responsePath, std::ios::binary | std::ios::app);
        if (!responseJournal) throw std::runtime_error("无法创建原始模型回复记录");
        bool responseStorageFailed = false;
        const auto recordResponse = [&](Json value) {
            responseJournal << value.dump() << '\n'; responseJournal.flush();
            if (!responseJournal) { responseStorageFailed = true; throw std::runtime_error("原始回复保存失败，停止后续请求"); }
        };
        // 【逐行批注】 计算右侧结果并写入 Json usage，更新当前运行状态。
        Json usage = Json::array(), promptAudit = Json::array();
        // 【逐行批注】 判断条件 (resumeExisting) for (const auto& row : db.myAIRecords("usage"))…，成立时执行对应分支。
        if (resumeExisting) for (const auto& row : db.myAIRecords("usage")) {
            // 【逐行批注】 计算右侧结果并写入 auto saved，更新当前运行状态。
            const auto saved = Json::parse(row.payload);
            // 【逐行批注】 调用 Json 完成本行所需操作：usage.push_back({{"model", saved.value("model", "")}, {"tokenUsage", …。
            usage.push_back({{"model", saved.value("model", "")}, {"tokenUsage", saved.value("tokens", Json())},
                // 【逐行批注】 执行当前声明或表达式：{"durationMs", saved.value("durationMs", 0)}, {"failed", saved.value("status", "") !…。
                {"durationMs", saved.value("durationMs", 0)}, {"failed", saved.value("status", "") != "completed"},
                // 【逐行批注】 执行当前声明或表达式：{"recoveredHttpRecord", true}});。
                {"recoveredHttpRecord", true}});
        // 【逐行批注】 结束当前代码块。
        }
        // 【逐行批注】 定义函数 agent，执行该函数声明的职责。
        gangyi::LearningAgent agent(argv[2], [&](const gangyi::ChatOptions& options, const std::function<bool(const std::string&)>& sink) {
            const auto messages = evaluationPromptAudit(options, test.value("capturePrompts", false), promptAudit, responseStorageFailed);
            if (test.value("fixtureMode", false)) {
                // 【逐行批注】 计算右侧结果并写入 auto context，更新当前运行状态。
                const auto context = Json::parse(options.messages[1].content);
                // 【逐行批注】 计算右侧结果并写入 auto event，更新当前运行状态。
                const auto event = context.at("event"); const auto actual = context.at("currentInputs").at(0);
                // 【逐行批注】 计算右侧结果并写入 Json decision，更新当前运行状态。
                Json decision = {{"teaching", {{"helpType", "none"}}}, {"message", "请继续独立作答。"},
                    // 【逐行批注】 调用 array 完成本行所需操作：{"actions", Json::array()}, {"state", "waiting_student"}};。
                    {"actions", Json::array()}, {"state", "waiting_student"}};
                // 【逐行批注】 判断条件 (options.activity.purpose == "判断本次回答或追问") {，成立时执行对应分支。
                if (options.activity.purpose == "判断本次回答或追问") {
                    // 【逐行批注】 执行当前声明或表达式：Json action;。
                    Json action;
                    // 【逐行批注】 判断条件 (event.at("text").get<std::string>().find("为什么") != std::string:…，成立时执行对应分支。
                    if (event.at("text").get<std::string>().find("为什么") != std::string::npos)
                        // 【逐行批注】 计算右侧结果并写入 action，更新当前运行状态。
                        action = {{"id", "classify"}, {"tool", "classify_input"}, {"args", {{"interactionId", actual.at("interactionId")},
                            // 【逐行批注】 执行当前声明或表达式：{"isAnswer", false}, {"reason", "这是方法原因的追问"}}}};。
                            {"isAnswer", false}, {"reason", "这是方法原因的追问"}}}};
                    // 【逐行批注】 执行前一条件不成立时的分支。
                    else {
                        // 【逐行批注】 计算右侧结果并写入 bool incorrect，更新当前运行状态。
                        const bool incorrect = event.at("text").get<std::string>().find("2/5") != std::string::npos;
                        // 【逐行批注】 计算右侧结果并写入 action，更新当前运行状态。
                        action = {{"id", "grade"}, {"tool", "evaluate_answer"}, {"args", {{"interactionId", actual.at("interactionId")},
                            // 【逐行批注】 执行当前声明或表达式：{"score", incorrect ? 20 : 95}, {"credible", true}, {"feedback", incorrect ? "分母不同，先…。
                            {"score", incorrect ? 20 : 95}, {"credible", true}, {"feedback", incorrect ? "分母不同，先统一每份大小，再相加。" : "结果与通分过程正确，再用自己的话说明理由。"},
                            // 【逐行批注】 执行当前声明或表达式：{"feedbackHelpType", incorrect ? "hint" : "none"},。
                            {"feedbackHelpType", incorrect ? "hint" : "none"},
                            // 【逐行批注】 执行当前声明或表达式：{"reason", "依据本题原题和实际回答"}, {"uncertainty", "固定页面演示记录，不代表真实教学验收。"},。
                            {"reason", "依据本题原题和实际回答"}, {"uncertainty", "固定页面演示记录，不代表真实教学验收。"},
                            // 【逐行批注】 执行当前声明或表达式：{"diagnosis", {{"summary", incorrect ? "分子分母分别相加，忽略每份大小不同。" : "本次计算正确，需要结合帮助程度判断独立理解…。
                            {"diagnosis", {{"summary", incorrect ? "分子分母分别相加，忽略每份大小不同。" : "本次计算正确，需要结合帮助程度判断独立理解。"},
                                // 【逐行批注】 执行当前声明或表达式：{"evidence", {event.at("text")}}, {"teachingDirection", "用等分单位解释通分的理由。"}, {"needsCla…。
                                {"evidence", {event.at("text")}}, {"teachingDirection", "用等分单位解释通分的理由。"}, {"needsClarification", false}}}}}};
                    // 【逐行批注】 结束当前代码块。
                    }
                    // 【逐行批注】 计算右侧结果并写入 decision["actions"].push_back(action); decis…，更新当前运行状态。
                    decision["actions"].push_back(action); decision["state"] = "continue"; decision["message"] = "";
                // 【逐行批注】 执行当前声明或表达式：} else if (event.value("requestType", "") == "retry_question") {。
                } else if (event.value("requestType", "") == "retry_question") {
                    // 【逐行批注】 计算右侧结果并写入 decision["message"]，更新当前运行状态。
                    decision["message"] = "下面是关联原问题的新题。请独立写出结果，并解释为什么先通分。";
                    // 【逐行批注】 执行当前声明或表达式：decision["actions"].push_back({{"id", "retry-question"}, {"tool", "append_section"},…。
                    decision["actions"].push_back({{"id", "retry-question"}, {"tool", "append_section"}, {"args", {{"lessonId", lessonId},
                        // 【逐行批注】 执行当前声明或表达式：{"section", {{"kind", "question"}, {"title", "关联原题 · 独立复练"}, {"questionKind", "pract…。
                        {"section", {{"kind", "question"}, {"title", "关联原题 · 独立复练"}, {"questionKind", "practice"},
                            // 【逐行批注】 执行当前声明或表达式：{"rePracticeOf", actual.at("questionId")}, {"question", test.at("questions").at(1)}}…。
                            {"rePracticeOf", actual.at("questionId")}, {"question", test.at("questions").at(1)}}}}}});
                // 【逐行批注】 执行当前声明或表达式：} else if (event.value("requestType", "") == "worked_example") {。
                } else if (event.value("requestType", "") == "worked_example") {
                    // 【逐行批注】 计算右侧结果并写入 decision["teaching"]["helpType"]，更新当前运行状态。
                    decision["teaching"]["helpType"] = "worked_example";
                    // 【逐行批注】 计算右侧结果并写入 decision["message"]，更新当前运行状态。
                    decision["message"] = "示范：先统一每份大小。1/2=3/6，1/3=2/6，相加得到5/6。接着换一道新题，检验能否独立完成。";
                // 【逐行批注】 执行当前声明或表达式：} else {。
                } else {
                    // 【逐行批注】 计算右侧结果并写入 decision["teaching"]["helpType"]，更新当前运行状态。
                    decision["teaching"]["helpType"] = event.value("requestType", "") == "hint" ? "hint" : "explanation";
                    // 【逐行批注】 计算右侧结果并写入 decision["message"]，更新当前运行状态。
                    decision["message"] = "先想想：两种分数的每份大小相同吗？尝试把它们换成同样大小的份。";
                // 【逐行批注】 结束当前代码块。
                }
                // 【逐行批注】 计算右侧结果并写入 auto content，更新当前运行状态。
                const auto content = decision.dump();
                // 【逐行批注】 按循环规则重复处理：for (std::size_t offset=0;offset<content.size();offset+=13) sink(content.s…。
                for (std::size_t offset=0;offset<content.size();offset+=13) sink(content.substr(offset,13));
                // 【逐行批注】 计算右侧结果并写入 gangyi::AIResult result; result.content，更新当前运行状态。
                gangyi::AIResult result; result.content = content; result.model = "页面固定演示"; result.finishReason = "stop";
                // 【逐行批注】 结束当前函数并返回结果：return result;。
                return result;
            // 【逐行批注】 结束当前代码块。
            }
            // 【逐行批注】 计算右侧结果并写入 auto start，更新当前运行状态。
            return evaluationModelResponse(db, options, sink, messages, usage, recordResponse);
        });
        // 【逐行批注】 调用 registerAgentLessonTools 完成本行所需操作：gangyi::registerAgentLessonTools(agent);。
        gangyi::registerAgentLessonTools(agent);
        // 【逐行批注】 计算右侧结果并写入 Json turns，更新当前运行状态。
        Json turns = Json::array(); int index = 0;
        // 每轮留下独立检查点；验收执行器退出也不会丢失已完成对话及实际HTTP用量。
        // 【逐行批注】 计算右侧结果并写入 auto checkpoint，更新当前运行状态。
        const auto checkpoint = [&] {
            // 【逐行批注】 计算右侧结果并写入 Json interactions，更新当前运行状态。
            Json interactions = Json::array(), httpRequests = Json::array();
            // 【逐行批注】 按循环规则重复处理：for (const auto& row : db.listInteractions()) interactions.push_back({{"id…。
            for (const auto& row : db.listInteractions()) interactions.push_back({{"id", row.id}, {"kind", row.kind}, {"payload", Json::parse(row.payload)}});
            // 【逐行批注】 按循环规则重复处理：for (const auto& row : db.myAIRecords("usage")) {。
            for (const auto& row : db.myAIRecords("usage")) {
                // 【逐行批注】 计算右侧结果并写入 request，更新当前运行状态。
                auto request = Json::parse(row.payload); request["id"] = row.id; httpRequests.push_back(std::move(request));
            // 【逐行批注】 结束当前代码块。
            }
            // 【逐行批注】 计算右侧结果并写入 Json result，更新当前运行状态。
            const Json result = {{"caseId", test.at("id")}, {"turns", turns}, {"interactions", interactions}, {"usage", usage},
                {"syntheticComponentEvidence",evaluationComponentSetup(test)},
                // 【逐行批注】 执行当前声明或表达式：{"httpRequests", httpRequests}, {"httpRequestCount", httpRequests.size()}, {"promptA…。
                {"httpRequests", httpRequests}, {"httpRequestCount", httpRequests.size()}, {"promptAudit", promptAudit},
                {"rawResponsesPath", responsePath.u8string()}, {"experimentCaseSha256", gangyi::resourceDigest(test.dump())},
                // 【逐行批注】 调用 now 完成本行所需操作：{"externalElapsedMs", std::chrono::duration_cast<std::chrono::millise…。
                {"externalElapsedMs", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-runStarted).count()},
                // 【逐行批注】 执行当前声明或表达式：{"externalTimingBoundary", "单调时钟：初始化隔离材料后至检查点前，含process与动作保存，不含人类等待；并非产品内任务指标"},。
                {"externalTimingBoundary", "单调时钟：初始化隔离材料后至检查点前，含process与动作保存，不含人类等待；并非产品内任务指标"},
                // 【逐行批注】 调用 parse 完成本行所需操作：{"resumedExisting", resumeExisting}, {"lesson", Json::parse(db.getCla…。
                {"resumedExisting", resumeExisting}, {"lesson", Json::parse(db.getClassroomActivity(lessonId)->payload)},
                // 【逐行批注】 调用 agentProfileEvidence 完成本行所需操作：{"profileEvidence", gangyi::agentProfileEvidence(db, access)}};。
                {"profileEvidence", gangyi::agentProfileEvidence(db, access)}};
            // 【逐行批注】 计算右侧结果并写入 auto outputPath，更新当前运行状态。
            const auto outputPath = std::filesystem::u8path(argv[3]); auto temporaryPath = outputPath; temporaryPath += ".tmp";
            // 【逐行批注】 调用 output 完成本行所需操作：{ std::ofstream output(temporaryPath); output << result.dump(2); }。
            { std::ofstream output(temporaryPath); output << result.dump(2); }
// 【逐行批注】 处理条件编译指令：#ifdef _WIN32。
#ifdef _WIN32
            // 【逐行批注】 判断条件 (!MoveFileExW(temporaryPath.c_str(), outputPath.c_str(), MOVEFIL…，成立时执行对应分支。
            if (!MoveFileExW(temporaryPath.c_str(), outputPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                // 【逐行批注】 检测到错误情形时抛出异常：throw std::runtime_error("验收检查点保存失败");。
                throw std::runtime_error("验收检查点保存失败");
// 【逐行批注】 处理条件编译指令：#else。
#else
            // 【逐行批注】 调用 rename 完成本行所需操作：std::filesystem::rename(temporaryPath, outputPath);。
            std::filesystem::rename(temporaryPath, outputPath);
// 【逐行批注】 处理条件编译指令：#endif。
#endif
        // 【逐行批注】 执行当前声明或表达式：};。
        };
        // 【逐行批注】 按循环规则重复处理：for (auto event : test.at("turns")) {。
        for (auto event : test.at("turns")) {
            // 【逐行批注】 计算右侧结果并写入 saved，更新当前运行状态。
            auto saved = Json::parse(db.getClassroomActivity(lessonId)->payload);
            // 【逐行批注】 判断条件 (event.value("sectionId", "") == "$latest") {，成立时执行对应分支。
            if (event.value("sectionId", "") == "$latest") {
                // 【逐行批注】 按循环规则重复处理：for (auto it = saved["sections"].rbegin(); it != saved["sections"].rend();…。
                for (auto it = saved["sections"].rbegin(); it != saved["sections"].rend(); ++it)
                    // 【逐行批注】 判断条件 (it->value("kind", "") == "question") { event["sectionId"] = it-…，成立时执行对应分支。
                    if (it->value("kind", "") == "question") { event["sectionId"] = it->at("id"); break; }
            // 【逐行批注】 结束当前代码块。
            }
            // 【逐行批注】 计算右侧结果并写入 event["courseId"]，更新当前运行状态。
            event["courseId"] = courseId; event["lessonId"] = lessonId; event["view"] = "practice";
            // 【逐行批注】 计算右侧结果并写入 event["requestId"]，更新当前运行状态。
            event["requestId"] = "eval-turn-" + std::to_string(index++);
            // 【逐行批注】 判断条件 (event.contains("sectionId")) event["sectionVersion"] = 1;，成立时执行对应分支。
            if (event.contains("sectionId")) event["sectionVersion"] = 1;
            // 【逐行批注】 执行当前声明或表达式：Json task;。
            Json task;
            // 【逐行批注】 判断条件 (resumeExisting) for (const auto& savedTask : db.listClassroomAc…，成立时执行对应分支。
            if (resumeExisting) for (const auto& savedTask : db.listClassroomActivities(courseId)) {
                // 【逐行批注】 判断条件 (savedTask.kind != "agent-task") continue;，成立时执行对应分支。
                if (savedTask.kind != "agent-task") continue;
                // 【逐行批注】 计算右侧结果并写入 auto rawTask，更新当前运行状态。
                const auto rawTask = Json::parse(savedTask.payload);
                // 【逐行批注】 判断条件 (rawTask.value("event", Json::object()).value("requestId", "") =…，成立时执行对应分支。
                if (rawTask.value("event", Json::object()).value("requestId", "") == event.at("requestId")) {
                    // 【逐行批注】 判断条件 (!task.is_null()) throw std::runtime_error("同一验收轮存在重复任务，不能自动恢复");，成立时执行对应分支。
                    if (!task.is_null()) throw std::runtime_error("同一验收轮存在重复任务，不能自动恢复");
                    // 【逐行批注】 计算右侧结果并写入 task，更新当前运行状态。
                    task = rawTask;
                    // 【逐行批注】 计算右侧结果并写入 event，更新当前运行状态。
                    event = rawTask.at("event");
                // 【逐行批注】 结束当前代码块。
                }
            // 【逐行批注】 结束当前代码块。
            }
            // 【逐行批注】 判断条件 (task.is_null()) task = gangyi::agentSubmit(db, access, event);，成立时执行对应分支。
            if (task.is_null()) task = gangyi::agentSubmit(db, access, event);
            // 【逐行批注】 计算右侧结果并写入 bool alreadyShown，更新当前运行状态。
            const bool alreadyShown = task.value("status", "") == "waiting_student" || task.value("status", "") == "completed" || task.value("status", "") == "ready";
            // 恢复失败/暂停轮必须走原生控制；process不会自行重启终态任务。
            // 【逐行批注】 判断条件 (resumeExisting && (task.value("status", "") == "failed" || task…，成立时执行对应分支。
            if (resumeExisting && (task.value("status", "") == "failed" || task.value("status", "") == "paused"))
                // 【逐行批注】 调用 agentControl 完成本行所需操作：gangyi::agentControl(db, access, {{"command", task.at("status") == "p…。
                gangyi::agentControl(db, access, {{"command", task.at("status") == "paused" ? "resume" : "retry"}, {"taskId", task.at("id")}});
            // 【逐行批注】 计算右侧结果并写入 auto processStarted，更新当前运行状态。
            const auto processStarted = std::chrono::steady_clock::now();
            // 【逐行批注】 判断条件 (!alreadyShown) agent.process(db, task.at("id"));，成立时执行对应分支。
            if (!alreadyShown) agent.process(db, task.at("id"));
            // 主控会将回调异常保存为任务失败；另用专用退出码阻止Python把旧预算当作新结算。
            // 【逐行批注】 判断条件 (EvaluationBudget::storageFailed()) throw std::runtime_error("预算…，成立时执行对应分支。
            if (EvaluationBudget::storageFailed()) throw std::runtime_error("预算保存失败，不能继续验收");
            if (responseStorageFailed) throw std::runtime_error("原始模型回复无法保存，不能继续验收");
            if (evaluationAuthorizationBlocked) throw std::runtime_error("实际HTTP发送前授权失效，已停止验收");
            // 【逐行批注】 判断条件 (evaluationSearchBlocked) throw std::runtime_error("教学对照出现未冻结的新搜…，成立时执行对应分支。
            if (evaluationSearchBlocked) throw std::runtime_error("教学对照出现未冻结的新搜索，已在发送前阻止，不能作为完整验收");
            // 【逐行批注】 计算右侧结果并写入 auto externalProcessMs，更新当前运行状态。
            const auto externalProcessMs = alreadyShown ? Json() : Json(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-processStarted).count());
            // 【逐行批注】 计算右侧结果并写入 auto row，更新当前运行状态。
            const auto row = db.getClassroomActivity(task.at("id")); const auto raw = Json::parse(row->payload);
            // 【逐行批注】 判断条件 (!alreadyShown) {，成立时执行对应分支。
            if (!alreadyShown) {
            // 【逐行批注】 调用 agentExposeTask 完成本行所需操作：gangyi::agentExposeTask(db, access, {{"taskId", task.at("id")}, {"seq…。
            gangyi::agentExposeTask(db, access, {{"taskId", task.at("id")}, {"seq", raw.at("seq")}, {"complete", true}});
            // 【逐行批注】 计算右侧结果并写入 Json exposed，更新当前运行状态。
            Json exposed = Json::array(); saved = Json::parse(db.getClassroomActivity(lessonId)->payload);
            // 【逐行批注】 按循环规则重复处理：for (const auto& section : saved.at("sections")) exposed.push_back({{"id",…。
            for (const auto& section : saved.at("sections")) exposed.push_back({{"id", section.at("id")}, {"version", section.at("version")}});
            // 【逐行批注】 计算右侧结果并写入 Json evaluations，更新当前运行状态。
            Json evaluations = Json::array();
            // 【逐行批注】 计算右侧结果并写入 auto shownLesson，更新当前运行状态。
            const auto shownLesson = gangyi::agentLessonView(db, access, lessonId);
            // 【逐行批注】 按循环规则重复处理：for (const auto& evaluation : shownLesson.at("evaluations"))。
            for (const auto& evaluation : shownLesson.at("evaluations"))
                // 【逐行批注】 判断条件 (!evaluation.value("feedback", "").empty()) evaluations.push_bac…，成立时执行对应分支。
                if (!evaluation.value("feedback", "").empty()) evaluations.push_back({{"id", evaluation.at("id")}, {"feedback", evaluation.at("feedback")}, {"complete", true}});
            // 【逐行批注】 调用 agentExposeTask 完成本行所需操作：gangyi::agentExposeTask(db, access, {{"lessonId", lessonId}, {"sectio…。
            gangyi::agentExposeTask(db, access, {{"lessonId", lessonId}, {"sections", exposed}, {"evaluations", evaluations}, {"complete", true}});
            // 【逐行批注】 结束当前代码块。
            }
            // 【逐行批注】 执行当前声明或表达式：turns.push_back({{"event", event}, {"task", raw}, {"externalProcessMs", externalProc…。
            turns.push_back({{"event", event}, {"task", raw}, {"externalProcessMs", externalProcessMs},
                // 【逐行批注】 调用 agentContext 完成本行所需操作：{"currentInputs", gangyi::agentContext(db, access, event).at("current…。
                {"currentInputs", gangyi::agentContext(db, access, event).at("currentInputs")}});
            // 【逐行批注】 调用 checkpoint 完成本行所需操作：checkpoint();。
            checkpoint();
            // 【逐行批注】 判断条件 (raw.at("status") == "failed" || raw.at("status") == "superseded…，成立时执行对应分支。
            if (raw.at("status") == "failed" || raw.at("status") == "superseded") break;
        // 【逐行批注】 结束当前代码块。
        }
        // 【逐行批注】 调用 checkpoint 完成本行所需操作：checkpoint();。
        checkpoint();
        // 【逐行批注】 执行当前声明或表达式：std::cout << test.at("id") << "：完成 " << turns.size() << " 轮，实际调用 " << usage.size() <…。
        std::cout << test.at("id") << "：完成 " << turns.size() << " 轮，实际调用 " << usage.size() << " 次\n";
        // 【逐行批注】 结束当前函数并返回结果：return 0;。
        return 0;
    // 【逐行批注】 调用 storageFailed 完成本行所需操作：} catch (const std::exception& error) { std::cerr << "验收主控错误：" << err…。
    } catch (const std::exception& error) { std::cerr << "验收主控错误：" << error.what() << '\n'; return EvaluationBudget::storageFailed() ? 73 : 1; }
// 【逐行批注】 结束当前代码块。
}
