//
// Created by Xoroshio on 26/06/2026.
//

#include "PacketDecoder.h"

#include <cstdlib>

PacketDecoder::PacketDecoder(void (*c)(uint32_t, char*, uint32_t)) {
    packet_callback = c;
}

PacketDecoder::~PacketDecoder() {
    if (packet != nullptr) free(packet);
}

void PacketDecoder::receive_byte(char byte) {
    if (!read_packet_size) {
        packet_size_buffer[packet_size_len++] = byte;
        if (packet_size_len == 4)read_packet_size = true;
    } else if (!read_packet_id) {
        packet_id_buffer[packet_id_len++] = byte;
        if (packet_id_len == 4)read_packet_id = true;
    } else {
        if (packet_size == 0) {
            packet_size = packet_size_buffer[0] << 24 |
                            packet_size_buffer[1] << 16 |
                            packet_size_buffer[2] << 8 |
                            packet_size_buffer[3];

            packet_id = packet_id_buffer[0] << 24 |
                            packet_id_buffer[1] << 16 |
                            packet_id_buffer[2] << 8 |
                            packet_id_buffer[3];

            packet = (char*)malloc(sizeof(char) * packet_size);
        }

        packet[current_packet_length++] = byte;
        if (current_packet_length == packet_size) {
            packet_callback(packet_id, packet, current_packet_length);
            read_packet_size = false;
            read_packet_id = false;
            packet_size_len = 0;
            packet_id_len = 0;
            packet_size = 0;
            packet_id = 0;
            current_packet_length = 0;
            free(packet);
            packet = nullptr;
        }
    }
}
