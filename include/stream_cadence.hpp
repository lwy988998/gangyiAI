#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace gangyi {

// 固定大小的进程内计数；热路径不写文件、不构造JSON、不增加锁或逐片记录。
class StreamCadence {
public:
    using Clock = std::chrono::steady_clock;
    using Time = Clock::time_point;

    void start(Time at = Clock::now()) { started_ = at; }
    void receiveBegin(std::size_t bytes, Time at = Clock::now()) {
        if (batches_ == 0) firstReceive_ = micros(at - started_);
        else addGap(micros(at - receiveEnded_), maxIdle_, idleBuckets_);
        ++batches_; receivedBytes_ += bytes; receiveStarted_ = at; consumerInBatch_ = 0; inReceive_ = true;
    }
    void receiveEnd(Time at = Clock::now()) {
        const auto work = micros(at - receiveStarted_);
        maxReceiveWork_ = std::max(maxReceiveWork_, work);
        // 扣除同一接收批次内的消费回调，用于观察SSE解析及客户端其余处理。
        maxDecodeWork_ = std::max(maxDecodeWork_, std::max<std::int64_t>(0, work - consumerInBatch_));
        receiveEnded_ = at; inReceive_ = false;
    }
    void consumerBegin(std::size_t bytes, Time at = Clock::now()) {
        if (chunks_ == 0) firstContent_ = micros(at - started_);
        else addGap(micros(at - previousContent_), maxContentGap_, contentBuckets_);
        ++chunks_; contentBytes_ += bytes; previousContent_ = at; consumerStarted_ = at;
    }
    void consumerEnd(Time at = Clock::now()) {
        const auto work = micros(at - consumerStarted_);
        maxConsumerWork_ = std::max(maxConsumerWork_, work);
        if (inReceive_) consumerInBatch_ += work;
    }
    nlohmann::json summary(Time at = Clock::now()) const {
        using Json = nlohmann::json;
        const auto optionalMs = [](bool known, std::int64_t value) -> Json {
            return known ? Json(static_cast<double>(value) / 1000.0) : Json(nullptr);
        };
        return {{"schemaVersion",1},{"gapBucketUpperMs",Json::array({50,250,1000,nullptr})},
            {"receiveBatches",batches_},{"receivedBodyBytes",receivedBytes_},
            {"contentChunks",chunks_},{"contentUtf8Bytes",contentBytes_},
            {"requestElapsedMs",static_cast<double>(micros(at-started_))/1000.0},
            {"firstReceiveMs",optionalMs(batches_>0,firstReceive_)},{"firstContentMs",optionalMs(chunks_>0,firstContent_)},
            {"maxReceiveIdleMs",optionalMs(batches_>1,maxIdle_)},{"receiveIdleBuckets",idleBuckets_},
            {"maxContentGapMs",optionalMs(chunks_>1,maxContentGap_)},{"contentGapBuckets",contentBuckets_},
            {"maxReceiveWorkMs",optionalMs(batches_>0,maxReceiveWork_)},
            {"maxDecodeWorkMs",optionalMs(batches_>0,maxDecodeWork_)},
            {"maxConsumerWorkMs",optionalMs(chunks_>0,maxConsumerWork_)},
            {"tailWaitMs",optionalMs(batches_>0,micros(at-receiveEnded_))}};
    }

private:
    static std::int64_t micros(Clock::duration value) {
        return std::max<std::int64_t>(0, std::chrono::duration_cast<std::chrono::microseconds>(value).count());
    }
    static void addGap(std::int64_t gap, std::int64_t& maximum, std::array<std::uint64_t,4>& buckets) {
        maximum = std::max(maximum,gap);
        ++buckets[gap<=50000 ? 0 : gap<=250000 ? 1 : gap<=1000000 ? 2 : 3];
    }
    Time started_{},receiveStarted_{},receiveEnded_{},consumerStarted_{},previousContent_{};
    std::uint64_t batches_=0,receivedBytes_=0,chunks_=0,contentBytes_=0;
    std::int64_t firstReceive_=0,firstContent_=0,maxIdle_=0,maxContentGap_=0;
    std::int64_t maxReceiveWork_=0,maxDecodeWork_=0,maxConsumerWork_=0,consumerInBatch_=0;
    std::array<std::uint64_t,4> idleBuckets_{},contentBuckets_{};
    bool inReceive_=false;
};

// 回调异常或取消也必须结束本次计时；构造和析构只更新本地计数。
class StreamCadenceSpan {
public:
    StreamCadenceSpan(StreamCadence& value, std::size_t bytes, bool receiving)
        : value_(value), receiving_(receiving) {
        if (receiving_) value_.receiveBegin(bytes); else value_.consumerBegin(bytes);
    }
    ~StreamCadenceSpan() { if (receiving_) value_.receiveEnd(); else value_.consumerEnd(); }
    StreamCadenceSpan(const StreamCadenceSpan&) = delete;
    StreamCadenceSpan& operator=(const StreamCadenceSpan&) = delete;
private:
    StreamCadence& value_;
    bool receiving_;
};

} // namespace gangyi
