#include <iostream>
#include <optional>
#include <vector>
#include <string>
#include <map>
#include <chrono>
#include <list>

class Resp {
public:
  std::optional<std::vector<std::string>> try_parse(std::string &input);
  std::string process_cmd(const std::vector<std::string> &cmd, std::map<std::string, 
    std::pair<std::string, std::chrono::steady_clock::time_point>> &storage, 
    std::map<std::string, std::vector<std::string>> &store);
};