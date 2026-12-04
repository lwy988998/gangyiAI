#include "ai_client.hpp"
#include <nlohmann/json.hpp>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

int main(int argc,char** argv) {
    if (argc!=3) return 2;
    const std::string mode=argv[2];
    gangyi::AIClient client({argv[1],"private-fixture-key","fixture-cadence",2500,1});
    gangyi::ChatOptions options;
    options.messages={{"user","private-prompt-marker"}};
    options.activity.taskId="cadence-probe-"+mode;
    std::string received, outcome="completed"; std::size_t chunks=0;
    try {
        const auto result=client.chatStream(options,[&](const std::string& text){
            ++chunks; received+=text;
            if (mode=="slow_consumer" && chunks==1) std::this_thread::sleep_for(std::chrono::milliseconds(300));
            if (mode=="throw") throw std::runtime_error("private-consumer-error");
            return mode!="cancel";
        });
        if(result.content!=received) return 3;
    } catch(const gangyi::AIClientError& error) { outcome=error.errorType; }
      catch(const std::runtime_error&) { outcome="consumer_error"; }
    std::cout<<nlohmann::json{{"outcome",outcome},{"chunks",chunks},{"contentUtf8Bytes",received.size()}}.dump()<<'\n';
}
