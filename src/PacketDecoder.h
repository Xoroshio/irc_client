//
// Created by Xoroshio on 26/06/2026.
//

#ifndef IRC_CLIENT_PACKETDECODER_H
#define IRC_CLIENT_PACKETDECODER_H
#include <cstdint>


class PacketDecoder {

    public:
    PacketDecoder(void (*packet_callback_)(uint32_t, char*, uint32_t));
    ~PacketDecoder();

    void receive_byte(char byte);

    private:
    char packet_size_buffer[4] = {};
    char packet_id_buffer[4] = {};

    char* packet = nullptr;

    bool read_packet_size = false;
    bool read_packet_id = false;

    uint32_t packet_size_len = 0;
    uint32_t packet_id_len = 0;
    uint32_t packet_size = 0;
    uint32_t packet_id = 0;
    uint32_t current_packet_length = 0;

    void (*packet_callback)(uint32_t, char*, uint32_t);
};


#endif //IRC_CLIENT_PACKETDECODER_H
