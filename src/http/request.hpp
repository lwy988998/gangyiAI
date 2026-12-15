#pragma once

#include <crow/http_request.h>
#include <nlohmann/json.hpp>
#include <string>

namespace gangyi::http {

std::string queryValue(const std::string& value);
std::string requestAnonymousId(const crow::request& req, const nlohmann::json* body = nullptr);
nlohmann::json questionRequestBody(const crow::request& req);

}  // namespace gangyi::http
