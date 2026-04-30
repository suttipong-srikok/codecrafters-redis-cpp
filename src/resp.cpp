#include "resp.hpp"
#include <algorithm>
#include <cctype>
#include <mutex>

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

std::string Resp::process_cmd(const std::vector<std::string> &cmd, std::map<std::string, 
  std::pair<std::string, std::chrono::steady_clock::time_point>> &storage, 
  std::map<std::string, std::vector<std::string>> &store) {
  std::mutex kv_mutex;
  std::string cmd0 = cmd[0];
  std::transform(cmd0.begin(), cmd0.end(), cmd0.begin(), ::toupper);

  if (cmd0 == "PING") {
    return "+PONG\r\n";
  }

  if (cmd0 == "ECHO") {
    return "$" + std::to_string(cmd[1].size()) + "\r\n" + cmd[1] + "\r\n";
  }

  if (cmd0 == "SET" && cmd.size() >= 3) {
    std::string key = cmd[1];
    std::string value = cmd[2];
    std::chrono::steady_clock::time_point expiry_time = std::chrono::steady_clock::time_point::max();

    if (cmd.size() >= 5) {
      std::string cmd3 = cmd[3];
      std::transform(cmd3.begin(), cmd3.end(), cmd3.begin(), ::toupper);
      if (cmd3 == "EX") { // second 
        int expiry_s = std::stoi(cmd[4]);
        expiry_time = std::chrono::steady_clock::now() + std::chrono::seconds(expiry_s);
      } else if (cmd3 == "PX") { // millisecond
        int expiry_ms = std::stoi(cmd[4]);
        expiry_time = std::chrono::steady_clock::now() + std::chrono::milliseconds(expiry_ms);
      } else {
        std::string pnf = cmd[3] + ": parameter not found";
        return "$" + std::to_string(pnf.size()) + "\r\n" + pnf + "\r\n";
      }

      {
        std::lock_guard<std::mutex> lock(kv_mutex);
        storage[key] = {value, expiry_time};
      }

      return "+OK\r\n";
    } else {
      {
        std::lock_guard<std::mutex> lock(kv_mutex);
        expiry_time = std::chrono::steady_clock::now() +  std::chrono::seconds(9999999999999);
        storage[key] = {value, expiry_time};
      }
      return "+OK\r\n";
    }
  }  

  if (cmd0 == "GET") {
    auto it = storage.find(cmd[1]);
    if (it == storage.end()) {
      return "$-1\r\n"; // null bulk string
    }
    auto [value, expiry_time] = it->second;
    if (std::chrono::steady_clock::now() >= expiry_time) {
      storage.erase(it);
      return "$-1\r\n";
    } else {
      return "$" + std::to_string(value.size()) + "\r\n" + value + "\r\n";
    }
  }

  if (cmd0 == "RPUSH" && cmd.size() >= 3) {
    std::lock_guard<std::mutex> lock(kv_mutex);    
    //store[cmd[1]] =  cmd[2] + "\n";
    //size_t list_size = std::count(store[cmd[1]].begin(), store[cmd[1]].end(), '\n');
    for (int i = 2; i < cmd.size(); i++) {
      store[cmd[1]].push_back(cmd[i]);
    }    
    return ":" + std::to_string(store[cmd[1]].size()) + "\r\n";
  }

  if (cmd0 == "LRANGE" && cmd.size() == 4) {
    int start = 0, stop = 0;
    start = stoi(cmd[2]);
    stop = stoi(cmd[3]);

    std::vector<std::string> sv = store[cmd[1]], ev;

    if (sv.size() == 0) {
      return "*0\r\n";
    }

    if (start < 0) {
      start = sv.size() + start;
      if (start < 0) {
        start = 0;
      }
    }

    if (stop < 0) {
      stop = sv.size() + stop;
      if (stop <= start) {
        return "*0\r\n";
      }
    }

    if (stop > sv.size() - 1) {
      stop = sv.size() - 1;
    }

    for (int i = start; i <= stop; i++) {
      ev.push_back(sv[i]);
    }

    std::string output = "*" + std::to_string(ev.size()) + "\r\n";
    for (auto i : ev) {
      output += "$" + std::to_string(i.size()) + "\r\n" + i + "\r\n";
    }
    return output;
  }

  if (cmd0 == "LPUSH" && cmd.size() >= 3) {
    // cmd[2]
    int start = 0, stop = 0;
    try {
      start = std::stoi(cmd[2]);
      stop = std::stoi(cmd[3]);

      std::vector<std::string> sv =  store[cmd[1]], ev;

      if (sv.size() == 0) {
        return "*0\r\n";
      }
      if (start < 0) {
        start = sv.size() + start;
        if (start < 0) {
          start = 0;
        }
      }
      if (stop < 0) {
        stop = sv.size() + stop;
        if (stop <= start) {
          return "*0\r\n";
        }
      }
      if (stop > sv.size() - 1) {
        stop = sv.size() - 1;
      }
      for (int i = start; i <= stop; i++) {
        ev.push_back(sv[i]);
      }

      std::string output = "*" + std::to_string(ev.size()) + "\r\n";
      for (auto i : ev) {
        output += "$" + std::to_string(i.size()) + "\r\n" + i + "\r\n";
      }
      return output;
    } catch (const std::invalid_argument& e) {      
      {
        std::lock_guard<std::mutex> lock(kv_mutex);
        for (int i = 2; i < cmd.size(); i++) {
          // front insertion
          store[cmd[1]].insert(store[cmd[1]].begin(), cmd[i]);
        }
      }
      return ":" + std::to_string(store[cmd[1]].size()) + "\r\n";
    }
  }

  if (cmd0 == "LLEN" && cmd.size() == 2) {
    return ":" + std::to_string(store[cmd[1]].size()) + "\r\n";
  }

  if (cmd0 == "LPOP" && cmd.size() == 2) {
    std::vector<std::string> ev;
    if (!store[cmd[1]].empty()) {
      std::lock_guard<std::mutex> lock(kv_mutex);
      ev.push_back(*store[cmd[1]].begin());
      store[cmd[1]].erase(store[cmd[1]].begin());      
    }
    return "$" + std::to_string(ev[0].size()) + "\r\n" + ev[0] + "\r\n";
  }

  if (cmd0 == "LPOP" && cmd.size() == 3) {
    std::vector<std::string> ev;
    std::lock_guard<std::mutex> lock(kv_mutex);
    if (!store[cmd[1]].empty()) {      
      int cmdno = std::stoi(cmd[2]);      
      if (cmdno > 0) {
        for (int i = 0; i < cmdno; i++) {
          ev.push_back(*store[cmd[1]].begin());
          store[cmd[1]].erase(store[cmd[1]].begin());
        }
      }      
    }
    std::string output = "*" + std::to_string(ev.size()) + "\r\n";
    for (auto i : ev) {
      output += "$" + std::to_string(i.size()) + "\r\n" + i + "\r\n";
    }
    return output;
  }

  const std::string cnf = cmd[0] + ": command not found";
  return "$" + std::to_string(cnf.size()) + "\r\n" + cnf + "\r\n";
}
