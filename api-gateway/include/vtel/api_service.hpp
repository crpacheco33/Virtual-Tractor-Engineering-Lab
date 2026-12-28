#pragma once

#include "vtel/pipeline_runtime.hpp"

#include <string>

namespace vtel {

struct ApiResponse {
    int status = 200;
    std::string content_type = "application/json";
    std::string body;
};

class ApiService {
public:
    explicit ApiService(PipelineRuntime& runtime);
    ApiResponse handle(const std::string& method, const std::string& path, const std::string& body);

private:
    PipelineRuntime& runtime_;
};

}  // namespace vtel
