#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <cstdint>
#include <cassert>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <cstring>

// Data types from server for response parsing
enum {
    TAG_NIL = 0,
    TAG_ERR = 1,
    TAG_STR = 2,
    TAG_INT = 3,
    TAG_DBL = 4,
    TAG_ARR = 5,
};

// Reads exactly `n` bytes from the socket
static int32_t read_all(int fd, char *buf, size_t n) {
    while (n > 0) {
        ssize_t rv = read(fd, buf, n);
        if (rv <= 0) {
            return -1; // error or EOF
        }
        assert((size_t)rv <= n);
        n -= (size_t)rv;
        buf += rv;
    }
    return 0;
}

// Writes exactly `n` bytes to the socket
static int32_t write_all(int fd, const char *buf, size_t n) {
    while (n > 0) {
        ssize_t rv = write(fd, buf, n);
        if (rv <= 0) {
            return -1; // error
        }
        assert((size_t)rv <= n);
        n -= (size_t)rv;
        buf += rv;
    }
    return 0;
}

// Composes and sends a request to the server
static int32_t send_req(int fd, const std::vector<std::string>& cmd) {
    uint32_t len = 4; // for number of strings
    for (const std::string& s : cmd) {
        len += 4 + s.size();
    }
    if (len > 16 * 1024 * 1024) { // 16MB max message size
        return -1;
    }

    std::vector<char> req_buf(4 + len);
    memcpy(&req_buf[0], &len, 4);

    uint32_t n_str = cmd.size();
    size_t current_pos = 4;
    memcpy(&req_buf[current_pos], &n_str, 4);
    current_pos += 4;

    for (const std::string& s : cmd) {
        uint32_t p_len = s.size();
        memcpy(&req_buf[current_pos], &p_len, 4);
        current_pos += 4;
        memcpy(&req_buf[current_pos], s.data(), s.size());
        current_pos += s.size();
    }
    return write_all(fd, req_buf.data(), 4 + len);
}

// Reads and parses a response from the server
static int32_t read_res(int fd) {
    // Read the 4-byte length header
    uint32_t len = 0;
    if (read_all(fd, (char *)&len, 4) != 0) {
        std::cerr << "Error reading response length." << std::endl;
        return -1;
    }
    if (len > 16 * 1024 * 1024) {
        std::cerr << "Response too big." << std::endl;
        return -1;
    }

    // Read the response body
    std::vector<char> res_buf(len);
    if (read_all(fd, res_buf.data(), len) != 0) {
        std::cerr << "Error reading response body." << std::endl;
        return -1;
    }

    // Parse the response
    uint8_t tag = res_buf[0];
    size_t current_pos = 1;

    switch (tag) {
        case TAG_NIL:
            std::cout << "(nil)" << std::endl;
            break;
        case TAG_ERR: {
            uint32_t code, msg_len;
            memcpy(&code, &res_buf[current_pos], 4);
            current_pos += 4;
            memcpy(&msg_len, &res_buf[current_pos], 4);
            current_pos += 4;
            std::cout << "(err) " << code << " " << std::string(&res_buf[current_pos], msg_len) << std::endl;
            break;
        }
        case TAG_STR: {
            uint32_t str_len;
            memcpy(&str_len, &res_buf[current_pos], 4);
            current_pos += 4;
            std::cout << "\"" << std::string(&res_buf[current_pos], str_len) << "\"" << std::endl;
            break;
        }
        case TAG_INT: {
            int64_t val;
            memcpy(&val, &res_buf[current_pos], 8);
            std::cout << "(int) " << val << std::endl;
            break;
        }
        case TAG_DBL: {
            double val;
            memcpy(&val, &res_buf[current_pos], 8);
            std::cout << "(dbl) " << val << std::endl;
            break;
        }
        case TAG_ARR: {
            uint32_t n_items;
            memcpy(&n_items, &res_buf[current_pos], 4);
            current_pos += 4;
            std::cout << "(arr) " << n_items << " items" << std::endl;
            // A full implementation would recursively parse each item here.
            // For simplicity, we'll just print a message.
            break;
        }
        default:
            std::cout << "(unknown tag: " << (int)tag << ")" << std::endl;
            break;
    }

    return 0;
}

int main() {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket()");
        return 1;
    }

    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = ntohs(1234);
    addr.sin_addr.s_addr = ntohl(INADDR_LOOPBACK); // 127.0.0.1

    if (connect(fd, (const struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("connect()");
        return 1;
    }

    std::cout << "Connected to server. Type 'quit' to exit." << std::endl;

    for (std::string line; std::cout << "> " && std::getline(std::cin, line);) {
        if (line == "quit" || line == "exit") {
            break;
        }

        std::stringstream ss(line);
        std::vector<std::string> cmd;
        std::string word;
        while (ss >> word) {
            cmd.push_back(word);
        }

        if (cmd.empty()) {
            continue;
        }

        if (send_req(fd, cmd) != 0) {
            std::cerr << "Failed to send request." << std::endl;
            continue;
        }
        if (read_res(fd) != 0) {
            std::cerr << "Failed to read response." << std::endl;
            break; // connection likely closed
        }
    }

    close(fd);
    return 0;
}