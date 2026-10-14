#include "server.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

namespace ur {

namespace {

std::string urlDecode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(s[i + 1]) && std::isxdigit(s[i + 2])) {
            out += char(std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += s[i] == '+' ? ' ' : s[i];
        }
    }
    return out;
}

std::map<std::string, std::string> parseQuery(const std::string& q) {
    std::map<std::string, std::string> out;
    std::istringstream in(q);
    std::string pair;
    while (std::getline(in, pair, '&')) {
        size_t eq = pair.find('=');
        if (eq != std::string::npos) out[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
    }
    return out;
}

bool parseCount(const std::string& text, int& n) {
    if (text.empty() || text.size() > 1 || !std::isdigit(text[0])) return false;
    n = text[0] - '0';
    return n <= kPieces;
}

std::string num(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.12g", v);
    return buf;
}

std::string stateJson(const State& s) {
    return "{\"mine\":\"" + formatSquares(s.board[0]) + "\",\"theirs\":\"" +
           formatSquares(s.board[1]) + "\",\"mw\":" + std::to_string(s.waiting[0]) +
           ",\"tw\":" + std::to_string(s.waiting[1]) + "}";
}

// Returns false (with an error message in out) if the query isn't a valid position.
std::string jsonString(const std::string& v) {
    std::string out = "\"";
    for (char c : v) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string cardJson(const Heuristic& card, const State& s, const Move& m) {
    std::vector<ScorePart> parts;
    double score = explainMove(card, s, m, parts);
    auto pts = [](double v) { return num(std::round(v * 100) / 100); };  // drop float noise
    std::string j = "{\"score\":" + pts(score) + ",\"parts\":[";
    for (size_t i = 0; i < parts.size(); ++i)
        j += (i ? "," : "") + std::string("[") + jsonString(parts[i].label) + "," + pts(parts[i].points) + "]";
    return j + "]}";
}

bool analyze(const Solver& solver, const Heuristic* card, const std::map<std::string, std::string>& q,
             std::string& out) {
    State s;
    int mw, tw;
    auto get = [&](const char* k) {
        auto it = q.find(k);
        return it == q.end() ? std::string() : it->second;
    };
    if (!parseSquares(get("mine"), s.board[0]) || !parseSquares(get("theirs"), s.board[1]) ||
        !parseCount(get("mw"), mw) || !parseCount(get("tw"), tw)) {
        out = "{\"error\":\"malformed position\"}";
        return false;
    }
    s.waiting = {uint8_t(mw), uint8_t(tw)};
    int x = unscored(s, 0), y = unscored(s, 1);
    if (x < 1 || x > kPieces || y < 1 || y > kPieces || (s.board[0] & s.board[1] & 0x0FF0)) {
        out = "{\"error\":\"not a valid non-terminal position\"}";
        return false;
    }
    std::string j = "{\"value\":" + num(solver.value(s)) + ",\"rolls\":[";
    for (int roll = 0; roll <= kMaxRoll; ++roll) {
        if (roll) j += ",";
        j += "{\"roll\":" + std::to_string(roll) + ",\"prob\":" +
             num(double(kRollWeight[roll]) / kRollTotal) + ",\"moves\":[";
        MoveList list = legalMoves(s, roll);
        for (int i = 0; i < list.size; ++i) {
            const Move& m = list[i];
            State after = apply(s, m);
            if (!m.extraTurn) after = after.flipped();  // back to the mover's view
            if (i) j += ",";
            j += "{\"from\":" + std::to_string(m.from) + ",\"to\":" + std::to_string(m.to) +
                 ",\"capture\":" + (m.capture ? "true" : "false") +
                 ",\"extra\":" + (m.extraTurn ? "true" : "false") +
                 ",\"value\":" + num(solver.moveValue(s, m)) + ",\"after\":" + stateJson(after) +
                 (card ? ",\"card\":" + cardJson(*card, s, m) : std::string()) + "}";
        }
        j += "]}";
    }
    out = j + "]}";
    return true;
}

bool readFile(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

std::string contentType(const std::string& name) {
    auto ends = [&](const char* ext) {
        std::string e(ext);
        return name.size() >= e.size() && name.compare(name.size() - e.size(), e.size(), e) == 0;
    };
    if (ends(".html")) return "text/html; charset=utf-8";
    if (ends(".js")) return "text/javascript; charset=utf-8";
    if (ends(".css")) return "text/css; charset=utf-8";
    if (ends(".svg")) return "image/svg+xml";
    return "application/octet-stream";
}

void respond(int fd, int status, const std::string& type, const std::string& body) {
    const char* reason = status == 200 ? "OK" : status == 400 ? "Bad Request" : "Not Found";
    std::string head = "HTTP/1.1 " + std::to_string(status) + " " + reason +
                       "\r\nContent-Type: " + type +
                       "\r\nContent-Length: " + std::to_string(body.size()) +
                       "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
    std::string all = head + body;
    size_t sent = 0;
    while (sent < all.size()) {
        ssize_t n = ::write(fd, all.data() + sent, all.size() - sent);
        if (n <= 0) break;
        sent += size_t(n);
    }
}

void handle(int fd, const Solver& solver, const Heuristic* card, const std::string& webDir) {
    std::string req;
    char buf[4096];
    while (req.find("\r\n\r\n") == std::string::npos && req.size() < 16384) {
        ssize_t n = ::read(fd, buf, sizeof buf);
        if (n <= 0) break;
        req.append(buf, size_t(n));
    }
    std::istringstream line(req.substr(0, req.find("\r\n")));
    std::string method, target;
    line >> method >> target;
    if (method != "GET") return respond(fd, 400, "text/plain", "GET only\n");
    size_t qm = target.find('?');
    std::string path = target.substr(0, qm);
    std::string query = qm == std::string::npos ? "" : target.substr(qm + 1);

    if (path == "/api/analyze") {
        std::string body;
        bool ok = analyze(solver, card, parseQuery(query), body);
        return respond(fd, ok ? 200 : 400, "application/json", body);
    }
    if (path == "/") path = "/index.html";
    // Only plain file names directly inside webDir.
    std::string name = path.substr(1);
    bool safe = !name.empty() && name.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") == std::string::npos &&
        name[0] != '.';
    std::string body;
    if (safe && readFile(webDir + "/" + name, body)) return respond(fd, 200, contentType(name), body);
    respond(fd, 404, "text/plain", "not found\n");
}

}  // namespace

int serve(const Solver& solver, int port, const std::string& webDir, const Heuristic* card) {
    int sock = ::socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        std::perror("socket");
        return 1;
    }
    int one = 1;
    ::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(uint16_t(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // local only
    if (::bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0 || ::listen(sock, 16) < 0) {
        std::perror("bind/listen");
        return 1;
    }
    std::printf("Serving on http://localhost:%d\n", port);
    std::fflush(stdout);
    while (true) {
        int fd = ::accept(sock, nullptr, nullptr);
        if (fd < 0) continue;
        handle(fd, solver, card, webDir);
        ::close(fd);
    }
}

}  // namespace ur
