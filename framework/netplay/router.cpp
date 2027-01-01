#include "netplay/router.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "dream/log.h"

#include "netplay/room_code.h"
#include "netplay/transport/sockets.h"

namespace dream::netplay {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

struct Socket {
    net::Handle fd;
    explicit Socket(net::Handle from) : fd(from) {}
    ~Socket() {
        if (fd != net::kNone)
            net::close(fd);
    }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    bool wait(bool write, Clock::time_point until) const {
        const auto left =
            std::chrono::duration_cast<std::chrono::microseconds>(until - Clock::now());
        return left.count() > 0 && net::wait_ready(fd, write, left.count()) == 1;
    }
};

std::string dotted(const in_addr& address) {
    char text[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, &address, text, sizeof text);
    return text;
}

struct Url {
    std::string host, path;
    unsigned port = 80;
    std::string text() const { return "http://" + host + ':' + std::to_string(port) + path; }
};
bool parse(const std::string& text, Url& out) {
    if (text.rfind("http://", 0) != 0)
        return false;
    const auto slash = text.find('/', 7);
    auto host = text.substr(7, slash == text.npos ? text.npos : slash - 7);
    out.path = slash == text.npos ? "/" : text.substr(slash);
    out.port = 80;
    if (const auto colon = host.find(':'); colon != host.npos) {
        out.port = static_cast<unsigned>(std::atoi(host.c_str() + colon + 1));
        host.resize(colon);
    }
    out.host = host;
    in_addr check{};
    // A router names itself by address. Anything else is not looked up.
    return inet_pton(AF_INET, host.c_str(), &check) == 1 && out.port && out.port < 65536;
}

// One request on a connection of its own. `here` gets this computer's address towards that host.
std::string http(const Url& url, const std::string& head, const std::string& body,
                 std::string* here = nullptr) {
    constexpr std::size_t kMost = 256 * 1024;
    Socket s(net::open_tcp());
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(static_cast<unsigned short>(url.port));
    inet_pton(AF_INET, url.host.c_str(), &to.sin_addr);
    const auto until = Clock::now() + 3s;
    if (s.fd == net::kNone)
        return {};
    net::connect(s.fd, to);  // goes on by itself
    if (!s.wait(true, until))
        return {};
    if (here) {
        sockaddr_in me{};
        if (net::local_address(s.fd, me))
            *here = dotted(me.sin_addr);
    }
    const std::string out =
        head + "Host: " + url.host + ':' + std::to_string(url.port) +
        "\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" +
        body;
    for (std::size_t sent = 0; sent < out.size();) {
        if (!s.wait(true, until))
            return {};
        const int n = net::send(s.fd, out.data() + sent, static_cast<int>(out.size() - sent));
        if (n <= 0)
            return {};
        sent += static_cast<std::size_t>(n);
    }
    std::string in;
    char part[4096];
    while (in.size() < kMost && s.wait(false, until)) {
        const int n = net::receive(s.fd, part, sizeof part);
        if (n <= 0)
            break;
        in.append(part, static_cast<std::size_t>(n));
    }
    return in;
}

std::string between(const std::string& text, const std::string& tag, std::size_t from = 0) {
    const auto open = text.find('<' + tag + '>', from);
    if (open == text.npos)
        return {};
    const auto start = open + tag.size() + 2, end = text.find("</" + tag + '>', start);
    return end == text.npos ? std::string{} : text.substr(start, end - start);
}

struct Control {
    Url url;
    std::string service;
};

std::string call(const Control& at, const std::string& action, const std::string& arguments,
                 std::string* here = nullptr) {
    const std::string body =
        "<?xml version=\"1.0\"?>\r\n<s:Envelope "
        "xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" +
        action + " xmlns:u=\"" + at.service + "\">" + arguments + "</u:" + action +
        "></s:Body></s:Envelope>";
    return http(at.url,
                "POST " + at.url.path +
                    " HTTP/1.1\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" +
                    at.service + '#' + action + "\"\r\n",
                body, here);
}
bool answered(const std::string& reply, const std::string& action) {
    return reply.find(action + "Response") != reply.npos;
}

// Where the routers of this network describe themselves.
std::vector<Url> find_routers() {
    std::vector<Url> found;
    if (const char* given = std::getenv("DREAM_ROUTER")) {  // for tests: a description's address
        Url url;
        if (parse(given, url))
            found.push_back(url);
        return found;
    }
    Socket s(net::open_udp());
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(1900);
    inet_pton(AF_INET, "239.255.255.250", &to.sin_addr);
    if (s.fd == net::kNone)
        return found;
    const auto until = Clock::now() + 2500ms;
    auto next = Clock::now();
    int asked = 0;
    while (Clock::now() < until && found.size() < 4) {
        if (asked < 3 && Clock::now() >= next) {
            for (const char* version : {"1", "2"}) {
                const std::string ask =
                    std::string(
                        "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n"
                        "MAN: \"ssdp:discover\"\r\nMX: 1\r\n"
                        "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:") +
                    version + "\r\n\r\n";
                net::send_to(s.fd, ask.data(), static_cast<int>(ask.size()), to);
            }
            ++asked;
            next = Clock::now() + 400ms;
        }
        if (!s.wait(false, std::min(until, Clock::now() + 200ms))) {
            if (!found.empty())
                break;
            continue;
        }
        char part[2048];
        sockaddr_in from{};
        const int n = net::receive_from(s.fd, part, sizeof part, from);
        if (n <= 0)
            continue;
        std::string text(part, static_cast<std::size_t>(n)), low = text;
        std::ranges::transform(low, low.begin(), [](char ch) {
            return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + 32) : ch;
        });
        const auto at = low.find("\nlocation:");
        if (at == low.npos)
            continue;
        const auto start = text.find_first_not_of(' ', at + 10), end = text.find('\r', start);
        Url url;
        // Only the one that answered, not another it points to.
        if (start != text.npos && parse(text.substr(start, end - start), url) &&
            url.host == dotted(from.sin_addr) &&
            std::ranges::none_of(found, [&](const Url& u) { return u.text() == url.text(); }))
            found.push_back(url);
    }
    return found;
}

std::vector<Control> controls_of(const Url& router) {
    const auto text = http(router, "GET " + router.path + " HTTP/1.1\r\n", {});
    std::vector<Control> found;
    for (std::size_t at = 0; (at = text.find("<service>", at)) != text.npos; ++at) {
        const auto type = between(text, "serviceType", at);
        if (type.find(":WANIPConnection:") == type.npos &&
            type.find(":WANPPPConnection:") == type.npos)
            continue;
        const auto path = between(text, "controlURL", at);
        Control control{router, type};
        if (path.rfind("http://", 0) == 0) {
            if (!parse(path, control.url) || control.url.host != router.host)
                continue;
        } else {
            control.url.path = path.rfind('/', 0) == 0 ? path : '/' + path;
        }
        if (type.find_first_of("<>\"\r\n") == type.npos && path.find_first_of(" \r\n") == path.npos)
            found.push_back(control);
    }
    return found;
}

}  // namespace

bool is_public(const std::string& ip) {
    unsigned a = 0, b = 0;
    if (std::sscanf(ip.c_str(), "%3u.%3u.", &a, &b) != 2)
        return false;
    return a != 0 && a != 10 && a != 127 && a < 224 && !(a == 192 && b == 168) &&
           !(a == 172 && b >= 16 && b < 32) && !(a == 169 && b == 254) &&
           !(a == 100 && b >= 64 && b < 128);
}

std::string local_ip() {
    const net::Library network;
    Socket s(net::open_udp());
    sockaddr_in to{}, me{};
    to.sin_family = AF_INET;
    to.sin_port = htons(9);
    inet_pton(AF_INET, "192.0.2.1", &to.sin_addr);  // nothing is sent: this only picks the way out
    if (s.fd == net::kNone || !net::connect(s.fd, to) || !net::local_address(s.fd, me))
        return {};
    return dotted(me.sin_addr);
}

Opening open_router(unsigned port) {
    const net::Library network;
    Opening out;
    for (const auto& router : find_routers()) {
        for (const auto& control : controls_of(router)) {
            std::string here;
            const auto reply = call(control, "GetExternalIPAddress", {}, &here);
            const auto ip = between(reply, "NewExternalIPAddress");
            in_addr check{};
            if (inet_pton(AF_INET, ip.c_str(), &check) != 1 || here.empty())
                continue;
            out.ip = ip;
            if (!is_public(ip) && !std::getenv("DREAM_ROUTER"))
                continue;  // behind a second router or the provider's: opening this one leads
                           // nowhere
            // Another computer may have the same port already. A code can say so much.
            for (unsigned outside = default_port(); outside < default_port() + kNearbyPorts;
                 ++outside) {
                for (const char* seconds : {"7200", "0"}) {  // some only know "for ever"
                    const auto done = call(
                        control, "AddPortMapping",
                        "<NewRemoteHost></NewRemoteHost><NewExternalPort>" +
                            std::to_string(outside) +
                            "</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>" +
                            std::to_string(port) + "</NewInternalPort><NewInternalClient>" + here +
                            "</NewInternalClient><NewEnabled>1</NewEnabled>"
                            "<NewPortMappingDescription>Online VS</NewPortMappingDescription>"
                            "<NewLeaseDuration>" +
                            seconds + "</NewLeaseDuration>");
                    if (answered(done, "AddPortMapping")) {
                        out.ok = true;
                        out.port = outside;
                        out.control = control.url.text();
                        out.service = control.service;
                        DREAM_LOG_INFO(Netplay, "Router opened a port");
                        return out;
                    }
                    if (done.find("<errorCode>718<") != done.npos)
                        break;  // taken: the next port
                }
            }
        }
    }
    DREAM_LOG_INFO(Netplay, "No router opened a port");
    return out;
}

void close_router(const Opening& opening) {
    Control control{{}, opening.service};
    if (!opening.ok || !parse(opening.control, control.url))
        return;
    const net::Library network;
    call(control, "DeletePortMapping",
         "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(opening.port) +
             "</NewExternalPort><NewProtocol>UDP</NewProtocol>");
}

}  // namespace dream::netplay
