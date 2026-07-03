#include <iostream>
#include <string>
#include <asio.hpp>

#include <asio/ssl/context.hpp>
#include <asio/ssl/stream.hpp>

#include <conio.h>

#include "PacketDecoder.h"

using asio::ip::tcp;

std::shared_ptr<asio::io_context> global_ctx;
std::shared_ptr<asio::ssl::stream<tcp::socket>> global_socket;

std::mutex disconnect_mutex;
bool is_disconnecting = false;

std::thread net_thread;

std::unique_ptr<PacketDecoder> packet_decoder;

void write_packet_metadata(uint32_t id, const char* data, uint32_t size, char* packet) {

    packet[0] = static_cast<char>((size >> 24) & 0xFF); // Most significant byte
    packet[1] = static_cast<char>((size >> 16) & 0xFF);
    packet[2] = static_cast<char>((size >> 8) & 0xFF);
    packet[3] = static_cast<char>(size & 0xFF);

    packet[4] = static_cast<char>((id >> 24) & 0xFF); // Most significant byte
    packet[5] = static_cast<char>((id >> 16) & 0xFF);
    packet[6] = static_cast<char>((id >> 8) & 0xFF);
    packet[7] = static_cast<char>(id & 0xFF);

    mempcpy(packet+8, data, size);
}

void send_packet(uint32_t id, const char* data, uint32_t size, asio::ssl::stream<tcp::socket>& socket) {
    char* packet = (char*)malloc(sizeof(char) * size + 8);
    write_packet_metadata(id, data, size, packet);
    asio::write(socket, asio::buffer(packet, size + 8));
    free(packet);

}

void nameSelf(const char* name, asio::ssl::stream<tcp::socket>& socket) {
    int len = strlen(name);
    char* packet = (char*)malloc(sizeof(char) * len + 8);
    write_packet_metadata(1, name, len, packet);
    asio::write(socket, asio::buffer(packet, len + 8));
    free(packet);
    std::cout << "[Network] Attempting to name self: " << name << "..." << std::endl;
}

void acquirePerms(const char* password, asio::ssl::stream<tcp::socket>& socket) {
    int len = strlen(password);
    char* packet = (char*)malloc(sizeof(char) * len + 8);
    write_packet_metadata(2, password, len, packet);
    asio::write(socket, asio::buffer(packet, len + 8));
    free(packet);
    std::cout << "[Network] Attempting to acquire permissions: " << password << std::endl;
}

void close_connection(std::shared_ptr<asio::ssl::stream<tcp::socket>> &ssl_socket, std::shared_ptr<asio::io_context> &io_context) {
    std::lock_guard<std::mutex> lock(disconnect_mutex);

    if (!ssl_socket || !io_context || is_disconnecting) return;
    is_disconnecting = true;
    std::error_code ec;

    std::cout << "[Network] Shutting down connection..." << std::endl;

    // SKIP ssl_socket->shutdown(ec) to avoid the synchronous protocol deadlock!

    // 1. Tell the OS to shut down the TCP channels.
    // This sends a FIN packet, forcing the server's async_read to wake up immediately.
    ssl_socket->lowest_layer().shutdown(tcp::socket::shutdown_both, ec);

    // 2. Clear out the hardware socket handle
    ssl_socket->lowest_layer().close(ec);

    // 3. Halt the background io_context event thread
    io_context->stop();

    std::cout << "[Network] Disconnected cleanly." << std::endl;
}

void start_receive_loop(std::shared_ptr<asio::ssl::stream<tcp::socket>> socket) {
    // Allocate a buffer on the heap for this continuous loop
    auto buffer = std::make_shared<std::array<char, 1024>>();

    // Capture the socket and buffer to keep them alive for the async operation

    auto raw_socket = socket.get();

    raw_socket->async_read_some(asio::buffer(*buffer),
        [socket, buffer](std::error_code ec, std::size_t length) {
            if (!ec) {

                for (int i = 0; i < length; i++) {
                    packet_decoder->receive_byte(buffer->at(i));
                }

                // Continue listening for more data
                start_receive_loop(socket);
            } else {
                // 1. If we initiated it, is_disconnecting will already be true
                if (is_disconnecting || ec == asio::error::operation_aborted) {
                    std::cout << "[System] You have left the server." << std::endl;
                }
                // 2. If is_disconnecting is false, the drop came entirely from the server's side
                else {
                    std::cout << "[System] Warning: Lost connection to the server!" << std::endl;

                    if (ec == asio::error::eof || ec == asio::ssl::error::stream_truncated) {
                        std::cout << "[System] Reason: You were kicked or the server went offline." << std::endl;
                    } else {
                        std::cout << "[System] Reason: Network error (" << ec.message() << ")" << std::endl;
                    }

                    // Clean up local resources since the server disconnected us unexpectedly
                    close_connection(global_socket, global_ctx);
                }
            }
        });
}

void start_connection(const char* host, const char* port) {
    // FIX: Limit the scope of the lock using an inner block
    {
        std::lock_guard<std::mutex> lock(disconnect_mutex);
        is_disconnecting = false; // Reset flag safely

        // Reset old global pointers safely under the lock before creating new ones
        global_socket = nullptr;
        global_ctx = nullptr;
    } // <--- The lock is completely RELEASED right here! Network operations are now safe.

    if (net_thread.joinable()) {
        net_thread.join();
    }

    // Allocate a fresh io_context for this new session
    global_ctx = std::make_shared<asio::io_context>();

    asio::ssl::context ssl_context(asio::ssl::context::tlsv13_client);
    ssl_context.load_verify_file("auth/ca.crt");
    ssl_context.set_verify_mode(asio::ssl::context::verify_peer);

    tcp::resolver resolver(*global_ctx);
    std::cout << "[Network] Connecting to server at " << host << ":" << port << "..." << std::endl;

    try {
        auto endpoints = resolver.resolve(host, port);
        auto ssl_socket = std::make_shared<asio::ssl::stream<tcp::socket>>(*global_ctx, ssl_context);

        asio::connect(ssl_socket->lowest_layer(), endpoints);
        std::cout << "[Network] TCP Connected. Initiating TLS Handshake..." << std::endl;

        std::error_code ec;
        ssl_socket->handshake(asio::ssl::stream_base::client, ec);

        if (!ec) {
            std::cout << "[Network] TLS Handshake secure!" << std::endl;
            global_socket = ssl_socket;

            start_receive_loop(global_socket);

            net_thread = std::thread([]() {
                global_ctx->run();
                std::cout << "[System] Network background thread finished tracking events." << std::endl;
            });

        } else {
            std::cout << "[Network] TLS Handshake failed: " << ec.message() << std::endl;
        }
    }
    catch (std::exception& e) {
        std::cout << "[Network] Connection failed: " << e.what() << std::endl;
    }
}

void watch_keyboard() {

    const std::string help = "/connect [host ip]:[host port] to connect to a server.\n/name [name] to name yourself on a server.\n/leave to leave a server.\n/perms [password] to obtain permissions\n/kick [username or user id] to kick another user from the server (requires perms)\n/quit to close the application.";

    std::string input;
    while (true) {
        std::getline(std::cin, input);
        if (!input.empty() && input.back() == '\r') {
            input.pop_back(); // Remove the carriage return
        }
        if (input[0] == '/') {
            std::string cmd;
            int i = 1;
            for (; i < input.length(); i++) {
                char ch = input[i];
                if (ch != ' ')cmd += ch;
                else break;
            }
            if (cmd == "name") {
                std::string name;
                for (i++; i < input.length(); i++) {
                    name += input[i];
                }
                nameSelf(name.c_str(), *global_socket);
            } else if (cmd == "leave") {
                close_connection(global_socket, global_ctx);
            } else if (cmd == "connect") {
                std::string host;
                std::string port;
                bool e = false;
                for (i++; i < input.length(); i++) {
                    char ch = input[i];
                    if (ch != ':') {
                        if (!e)host += ch;
                        else port += ch;
                    } else e = true;
                }
                start_connection(host.c_str(), port.c_str());
            } else if (cmd == "perms") {
                std::string password;
                for (i++; i < input.length(); i++) {
                    password += input[i];
                }
                acquirePerms(password.c_str(), *global_socket);
            } else if (cmd == "kick") {
                std::string user;
                for (i++; i < input.length(); i++) {
                    user += input[i];
                }
                send_packet(3, user.data(), user.size(), *global_socket);
            } else if (cmd == "quit") {
                close_connection(global_socket, global_ctx);
                return;
            } else if (cmd == "help") {
                std::cout << help << std::endl;
            } else {
                std::cout << "Unknown command. Type /help for help." << std::endl;
            }
        } else {
            if (global_socket != nullptr)send_packet(4, input.data(), input.size(), *global_socket);
        }
    }
}

void receive_packet(uint32_t id, char* data, uint32_t size) {
    if (id == 2) { // Self Identify Status
        std::cout << "[Server] [Name] " << std::string(data, size) << std::endl;
    }
    if (id == 3) { // Generic Message
        std::cout << "[Server] " << std::string(data, size) << std::endl;
    }
    if (id == 4) {
        std::cout << "[Server] Kicked: " << std::string(data, size) << std::endl;
    }
    if (id == 5) { // Message sent
        std::cout << std::string(data, size) << std::endl;
    }
}

int main() {
    try {

        std::cout << "IRC-Client Started! Type /help for help." << std::endl;

        packet_decoder = std::make_unique<PacketDecoder>(receive_packet);

        std::thread input_thread(watch_keyboard);

        if (input_thread.joinable()) {
            input_thread.join();
        }

        if (net_thread.joinable()) {
            net_thread.join();
        }

    }
    catch (std::exception& e) {
        std::cerr << "Exception: " << e.what() << std::endl;
    }

    return 0;
}