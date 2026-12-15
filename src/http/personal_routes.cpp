#include "http/routes.hpp"
#include "application/learning_actions.hpp"
#include "independent_chat.hpp"
#include "learning_library.hpp"
#include "my_ai.hpp"

#include <stdexcept>

namespace gangyi::http {

void registerPersonalRoutes(App& app, const std::string& databasePath) {
    const auto personalPage=[](const std::string& page){
        try { crow::response response(gangyi::renderMyAIPage(page));response.set_header("Content-Type","text/html; charset=utf-8");return response; }
        catch(...) {return crow::response(404,"页面不存在");}
    };
    CROW_ROUTE(app,"/my-ai")([personalPage]{return personalPage("overview");});
    CROW_ROUTE(app,"/my-ai/<string>")([personalPage](const std::string& page){return personalPage(page);});
    CROW_ROUTE(app,"/api/my-ai/<string>").methods(crow::HTTPMethod::GET,crow::HTTPMethod::POST)([path=databasePath](const crow::request& req,const std::string& section){
        try {
            gangyi::Database connection;connection.open(path);nlohmann::json value;
            if(req.method==crow::HTTPMethod::GET){
                nlohmann::json query=nlohmann::json::object();
                for(const auto* key:{"id","search","courseId","subject","from","to","model","snapshotId","filter"})if(req.url_params.get(key))query[key]=req.url_params.get(key);
                query["archived"]=req.url_params.get("archived")&&std::string(req.url_params.get("archived"))=="true";
                if(section=="tasks") {
                    const auto access=application::localAgentAccess(connection);value={{"items",nlohmann::json::array()}};
                    const auto ids=nlohmann::json::parse(connection.profileMeta("agent-index"),nullptr,false);
                    if(ids.is_array())for(auto it=ids.rbegin();it!=ids.rend();++it)try{value["items"].push_back(gangyi::agentView(connection,access,it->get<std::string>(),true));}catch(const std::exception&){}
                }
                else connection.readSnapshot([&] {
                    if (section == "curriculum") value = gangyi::libraryCurriculumRead(connection, query.value("courseId", ""));
                    else value = section == "library" ? gangyi::libraryRead(connection, query) : gangyi::myAIRead(connection, section, query);
                });
            }else{
                if(req.body.size()>400000)return crow::response(413,"内容太大");
                const auto body=nlohmann::json::parse(req.body);
                if(section=="proposal")connection.transaction([&]{value=gangyi::myAIProposal(connection,body,body.at("requestId"));});
                else if(section=="confirm")value=gangyi::myAIConfirm(connection,body.at("id"),body);
                else if(section=="undo") {
                    connection.transaction([&]{const auto row=connection.myAIRecord(body.at("id"));if(!row||row->kind!="undo")throw std::invalid_argument("撤回记录不存在");
                        auto change=nlohmann::json::parse(row->payload);if(change["state"]=="undone"){value=change;return;}
                        auto before=change.at("before");before["version"]=change.at("afterVersion");value=gangyi::myAIWrite(connection,"preferences",before,false);
                        change["state"]="undone";if(!connection.saveMyAIRecord({row->id,row->kind,change.dump(),application::nowIso8601(),0},row->version))throw std::runtime_error("撤回状态已改变");
                    });
                }else if (section == "curriculum") value = gangyi::libraryCurriculumWrite(connection, body);
                else value=section=="library" ? gangyi::libraryWrite(connection,body) : gangyi::myAIWrite(connection,section,body);
            }
            crow::response response(value.dump());response.set_header("Content-Type","application/json; charset=utf-8");response.set_header("Cache-Control","no-store");return response;
        }catch(const std::invalid_argument& error){return crow::response(400,nlohmann::json{{"error",error.what()}}.dump());}
        catch(const std::exception& error){return crow::response(409,nlohmann::json{{"error",error.what()}}.dump());}
    });
    CROW_ROUTE(app,"/api/my-ai/library/usage")([path=databasePath]{
        gangyi::Database connection;connection.open(path);nlohmann::json value;
        connection.readSnapshot([&]{value=gangyi::libraryUsage(connection);});
        crow::response response(value.dump());response.set_header("Content-Type","application/json; charset=utf-8");response.set_header("Cache-Control","no-store");return response;
    });
    CROW_ROUTE(app,"/api/my-ai/library/research").methods(crow::HTTPMethod::POST)([path=databasePath](const crow::request& req){
        try {
            if(req.body.size()>100000)return crow::response(413,"内容太大");
            gangyi::Database connection;connection.open(path);const auto body=nlohmann::json::parse(req.body);
            auto goal=body.value("goal",""),sourceId=body.value("sourceId","");
            if(!sourceId.empty()){const auto source=gangyi::libraryRead(connection,{{"id",sourceId}});
                if(body.contains("version")&&body.at("version")!=source.at("version"))throw std::runtime_error("资料版本已变化，请刷新后更新");
                goal=source.value("title",goal);
            }
            if(goal.empty()||goal.size()>3000)throw std::invalid_argument("请填写本次学习目标或问题");
            const auto event=nlohmann::json{{"type","library_research"},{"goal",goal},{"text",body.value("text",goal)},
                {"courseId",body.value("courseId","")},{"sourceId",sourceId},{"refresh",body.value("refresh",false)},{"requestId",body.at("requestId")}};
            const auto task=gangyi::agentSubmit(connection,application::localAgentAccess(connection),event);
            crow::response response(202,task.dump());response.set_header("Content-Type","application/json; charset=utf-8");return response;
        }catch(const std::invalid_argument& error){return crow::response(400,nlohmann::json{{"error",error.what()}}.dump());}
        catch(const std::exception& error){return crow::response(409,nlohmann::json{{"error",error.what()}}.dump());}
    });
    CROW_ROUTE(app,"/api/my-ai/chat/send").methods(crow::HTTPMethod::POST)([path=databasePath](const crow::request& req){
        try {
            gangyi::Database connection;connection.open(path);const auto body=nlohmann::json::parse(req.body);const std::string chatId=body.at("id");
            const auto message=gangyi::myAIChatMessage(connection,chatId,body);const auto access=application::localAgentAccess(connection);
            nlohmann::json task;
            if(message.contains("taskId"))task=gangyi::agentView(connection,access,message.at("taskId"));
            else {
                const auto event=nlohmann::json{{"type","assistant_chat"},{"chatId",chatId},{"text",body.at("text")},{"requestId","my-ai:"+chatId+":"+body.at("requestId").get<std::string>()}};
                task=gangyi::agentSubmit(connection,access,event);gangyi::myAIChatTask(connection,chatId,body.at("requestId"),task);
            }
            return crow::response(202,task.dump());
        }catch(const std::exception& error){return crow::response(409,nlohmann::json{{"error",error.what()}}.dump());}
    });

    CROW_ROUTE(app, "/api/independent-chat")([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            const auto lessonId = req.url_params.get("lessonId") ? req.url_params.get("lessonId") : "";
            return crow::response(200, gangyi::independentChatView(
                connection, application::localAgentAccess(connection), lessonId).dump());
        } catch (const std::invalid_argument& error) {
            return crow::response(400, nlohmann::json{{"error", error.what()}}.dump());
        } catch (const std::exception& error) {
            return crow::response(409, nlohmann::json{{"error", error.what()}}.dump());
        }
    });
    CROW_ROUTE(app, "/api/independent-chat/settings").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            return crow::response(200, gangyi::independentChatSettings(
                connection, nlohmann::json::parse(req.body)).dump());
        } catch (const std::invalid_argument& error) {
            return crow::response(400, nlohmann::json{{"error", error.what()}}.dump());
        } catch (const std::exception& error) {
            return crow::response(409, nlohmann::json{{"error", error.what()}}.dump());
        }
    });
    CROW_ROUTE(app, "/api/independent-chat/send").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            return crow::response(202, gangyi::independentChatSend(
                connection, application::localAgentAccess(connection), nlohmann::json::parse(req.body)).dump());
        } catch (const std::invalid_argument& error) {
            return crow::response(400, nlohmann::json{{"error", error.what()}}.dump());
        } catch (const std::exception& error) {
            return crow::response(409, nlohmann::json{{"error", error.what()}}.dump());
        }
    });
    CROW_ROUTE(app, "/api/independent-chat/clear").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            return crow::response(200, gangyi::independentChatClear(
                connection, application::localAgentAccess(connection), nlohmann::json::parse(req.body)).dump());
        } catch (const std::invalid_argument& error) {
            return crow::response(400, nlohmann::json{{"error", error.what()}}.dump());
        } catch (const std::exception& error) {
            return crow::response(409, nlohmann::json{{"error", error.what()}}.dump());
        }
    });
}

}  // namespace gangyi::http
