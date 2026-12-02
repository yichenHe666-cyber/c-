// 命令行接口（供 AI Agent 或脚本自动化调用）：--export / --validate / --stats / --help / --version。
#pragma once

#include <ostream>
#include <string>
#include <vector>

class CliRunner {
public:
    static bool isCliInvocation(const std::vector<std::wstring>& args);
    static int run(const std::vector<std::wstring>& args, std::ostream& out, std::ostream& err);
};
