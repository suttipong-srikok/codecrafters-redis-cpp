#include "resp.hpp"

std::optional<std::vector<std::string>> Resp::try_parse(std::string &input) {
  // *2\r\n$4\r\nECHO\r\n$3\r\nhey\r\n
  // *1\r\n$4\r\nPING\r\n

  if (input.empty())
    return std::nullopt;

  size_t pos = 0;

  if (input[pos] != '*')
    return std::nullopt;
  pos++;

  size_t crlf = input.find("\r\n", pos);
  if (crlf == std::string::npos)
    return std::nullopt;

  int num_elem = std::stoi(input.substr(pos, crlf - pos));
  pos = crlf + 2;

  std::vector<std::string> tokens;

  for (int i = 0; i < num_elem; i++) {
    if (pos >= input.size() || input[pos] != '$')
      return std::nullopt;

    pos++;

    crlf = input.find("\r\n", pos);
    if (crlf == std::string::npos)
      return std::nullopt;

    int len = std::stoi(input.substr(pos, crlf - pos));
    pos = crlf + 2;

    if (pos + len > input.size())
      return std::nullopt;

    std::string token = input.substr(pos, len);
    tokens.push_back(token);
    pos += len + 2;
  }

  input.erase(0, pos);

  return tokens;
}

std::string Resp::process_cmd(const std::vector<std::string> &cmd, std::map<std::string, std::string> &storage) {
  if (cmd[0] == "PING") {
    return "+PONG\r\n";
  }
  if (cmd[0] == "ECHO") {
    return "$" + std::to_string(cmd[1].size()) + "\r\n" + cmd[1] + "\r\n";
  }
  if (cmd[0] == "SET") {
    storage[cmd[1]] = cmd[2];
    return "+OK\r\n";
  }
  if (cmd[0] == "GET") {
    auto it = storage.find(cmd[1]);
    if (it == storage.end()) {
      return "$-1\r\n"; // null bulk string
    }
    std::string res = storage[cmd[1]];
    return "$" + std::to_string(res.size()) + "\r\n" + res + "\r\n";
  }

  const std::string cnf = cmd[1] + ": command not found";
  return "$" + std::to_string(cnf.size()) + "\r\n" + cnf + "\r\n";
}
