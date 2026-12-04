#include "stream_cadence.hpp"
#include <cassert>
#include <iostream>

int main() {
    using gangyi::StreamCadence;
    using Json = nlohmann::json;
    const auto at = [](long long us) { return StreamCadence::Time{}+std::chrono::microseconds(us); };
    StreamCadence empty; empty.start(at(0));
    const auto nothing = empty.summary(at(200000));
    assert(nothing.at("receiveBatches")==0 && nothing.at("firstReceiveMs").is_null());
    assert(nothing.at("maxReceiveIdleMs").is_null() && nothing.at("tailWaitMs").is_null());
    assert(nothing.at("maxConsumerWorkMs").is_null() && nothing.at("requestElapsedMs")==200);

    // 一次消费耗时800ms，随后只等待10ms收到下批；不得把本机消费耗时计作接收空闲。
    StreamCadence slow; slow.start(at(0));
    slow.receiveBegin(100,at(10000)); slow.consumerBegin(3,at(12000));
    slow.consumerEnd(at(812000)); slow.receiveEnd(at(815000));
    slow.receiveBegin(50,at(825000)); slow.consumerBegin(4,at(826000));
    slow.consumerEnd(at(827000)); slow.receiveEnd(at(828000));
    const auto local = slow.summary(at(830000));
    assert(local.at("maxConsumerWorkMs")==800 && local.at("maxReceiveIdleMs")==10);
    assert(local.at("maxReceiveWorkMs")==805 && local.at("maxDecodeWorkMs")==5);
    assert(local.at("maxContentGapMs")==814 && local.at("tailWaitMs")==2);
    assert(local.at("receivedBodyBytes")==150 && local.at("contentUtf8Bytes")==7);
    assert(local.at("receiveIdleBuckets")==Json::array({1,0,0,0}));
    assert(local.at("contentGapBuckets")==Json::array({0,0,1,0}));

    // 接收间歇800ms而本机处理1ms；分别保留，不能自动判为提供方故障。
    StreamCadence idle; idle.start(at(0));
    idle.receiveBegin(2,at(10000)); idle.consumerBegin(1,at(10000));
    idle.consumerEnd(at(11000)); idle.receiveEnd(at(11000));
    idle.receiveBegin(2,at(811000)); idle.consumerBegin(1,at(811000));
    idle.consumerEnd(at(812000)); idle.receiveEnd(at(812000));
    const auto network = idle.summary(at(820000));
    assert(network.at("maxReceiveIdleMs")==800 && network.at("maxConsumerWorkMs")==1);
    assert(network.at("receiveIdleBuckets")==Json::array({0,0,1,0}));

    // 只有一次接收却解析出两片正文，属于两次消费而非两个网络批次。
    StreamCadence combined; combined.start(at(0)); combined.receiveBegin(20,at(1000));
    combined.consumerBegin(3,at(1000)); combined.consumerEnd(at(2000));
    combined.consumerBegin(5,at(2000)); combined.consumerEnd(at(3000)); combined.receiveEnd(at(4000));
    auto value = combined.summary(at(5000));
    assert(value.at("receiveBatches")==1 && value.at("contentChunks")==2 && value.at("maxReceiveIdleMs").is_null());
    assert(value.at("maxDecodeWorkMs")==1);
    // EOF补足未换行帧的消费不算网络接收，也不能从旧批次的处理时间中扣除。
    combined.consumerBegin(4,at(6000)); combined.consumerEnd(at(7000));
    value = combined.summary(at(8000));
    assert(value.at("receivedBodyBytes")==20 && value.at("receiveBatches")==1 && value.at("contentChunks")==3);
    assert(value.at("maxDecodeWorkMs")==1 && value.at("tailWaitMs")==4);

    // 精确边界进入约定区间，摘要体积与片数无关。
    StreamCadence buckets; buckets.start(at(0)); long long time=0;
    for (long long gap : {0LL,50000LL,50001LL,250000LL,250001LL,1000000LL,1000001LL}) {
        time += gap; buckets.receiveBegin(1,at(time)); buckets.receiveEnd(at(time));
    }
    assert(buckets.summary(at(time)).at("receiveIdleBuckets")==Json::array({1,2,2,1}));
    StreamCadence exceptional; exceptional.start();
    try { gangyi::StreamCadenceSpan batch(exceptional,5,true); gangyi::StreamCadenceSpan consume(exceptional,2,false); throw 1; }
    catch (int) {}
    value=exceptional.summary(); assert(value.at("receiveBatches")==1 && value.at("contentChunks")==1);
    assert(value.dump().size()<1400 && !value.contains("content") && !value.contains("endpoint"));
    std::cout << "分片接收空闲、本机消费、EOF及区间计时检查通过\n";
}
